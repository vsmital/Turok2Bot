#include "engine.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef void (*select_weapon_fn)(void *player, int index);
typedef char (*hitscan_fn)(void *wc, void *out, const float *start, const float *end, uint32_t clip, float radius);

typedef struct {
	int enemy; /* player id, MON_BASE + monster index, -1 none */
	uint8_t *enemy_actor; /* compared only, never read: identifies a monster across scans */
	unsigned seen_tic; /* tic it was last visible */
	float seen_at[3];
	unsigned fire_tics;
	int logged;
	int lost; /* enemy just went out of sight: chase where it was */
	float range; /* distance to the enemy, 0 when none */
	unsigned shots, last_shot; /* bursts fired, tic of the last */
	float damage, enemy_health; /* health the enemy lost within 1 s of a burst */
	float vel[2]; /* enemy's smoothed horizontal velocity, units/s */
	unsigned react_until; /* no shot before this tic: reaction time */
	float err[2], err_goal[2]; /* aim error (yaw, pitch rad) wandering toward err_goal */
	int strafe_dir; /* -1 left, 1 right */
	unsigned strafe_until;
} fight_t;

#define DEG 0.017453293f

static fight_t g_fight[MAX_PLAYERS];

static float view_height(const uint8_t *pup)
{
	return *(const float *)(pup + ACT_VIEW_HEIGHT);
}

static void eye(const uint8_t *pup, float out[3])
{
	memcpy(out, pup + ACT_ORIGIN, 12);
	out[2] += view_height(pup);
}

/* Raptor-Fest monsters, rescanned every tic; targets MON_BASE + i are g_mon[i]. */
#define MON_BASE MAX_PLAYERS
#define MON_MAX 128
static uint8_t *g_mon[MON_MAX];
static int g_mon_count;

static int is_monster(const uint8_t *e)
{
	return *(const uintptr_t *)e == (uintptr_t)T2B_VA(RVA_VT_ACTOR);
}

static int has_enemy_ai(uint8_t *a)
{
	uint8_t **c = *(uint8_t ***)(a + ACT_COMPONENTS);

	for (int i = 0; c && i < *(int *)(a + ACT_COMPONENT_COUNT); i++)
		if (c[i] && *(uintptr_t *)c[i] == (uintptr_t)T2B_VA(RVA_VT_ENEMY_AI))
			return 1;
	return 0;
}

/* Living monsters, as the engine's own counter (Documentation/engine/players.md#raptor-fest) sees them. */
void t2b_monsters_scan(void)
{
	uint8_t *head = T2B_VA(RVA_OBJECT_LIST), *node, *gm = *(uint8_t **)((uint8_t *)T2B_VA(RVA_GAME) + GAME_MODE);
	int n = 0;

	if (gm && *(uintptr_t *)gm == (uintptr_t)T2B_VA(RVA_VT_GAMEMODE_SURVIVAL)) {
		__try {
			for (node = *(uint8_t **)head; node && node != head && n < MON_MAX; node = *(uint8_t **)node) {
				uint8_t *a = *(uint8_t **)(node + 0x10);

				if (a && is_monster(a) && !a[OBJ_REMOVED] && !(*(uint32_t *)(a + ACT_FLAGS) & 4) &&
				    *(float *)(a + ACT_HEALTH) > 0.0f && *(void **)(a + ACT_WORLD) && has_enemy_ai(a))
					g_mon[n++] = a;
			}
		} __except (1) {
		}
	}
	g_mon_count = n;
}

/* Where to aim: a puppet's chest, a monster's middle. */
static void chest(const uint8_t *e, float out[3])
{
	memcpy(out, e + ACT_ORIGIN, 12);
	if (is_monster(e)) {
		const uint8_t *wc = *(const uint8_t *const *)(e + ACT_WORLD);

		out[2] += *(const float *)(wc + WC_HEIGHT_OFFSET) + *(const float *)(wc + WC_HEIGHT) * 0.6f;
	} else
		out[2] += view_height(e) * 0.6f;
}

/* Clear segment from our eye to target's chest, or the first thing hit is target itself. */
static int visible(uint8_t *self, uint8_t *target)
{
	uint8_t info[CLIPINFO_SIZE];
	float a[3], b[3];
	void *wc = *(void **)(self + ACT_WORLD);

	if (!wc)
		return 0;
	eye(self, a);
	chest(target, b);
	memset(info, 0, sizeof info);
	__try {
		((hitscan_fn)T2B_VA(RVA_HITSCAN))(wc, info, a, b, CF_SIGHT, 0.0f);
	} __except (1) {
		return 0;
	}
	switch (*(uint32_t *)(info + CLIP_RESULT)) {
	case 0:
		return 1;
	case 4: {
		uint8_t *hit = *(uint8_t **)info;

		return hit && *(uint8_t **)(hit + 8) == target;
	}
	default:
		return 0;
	}
}

static uint8_t *alive_puppet(int id);

/* A player id or MON_BASE + monster index; NULL when it is dead or gone. */
static uint8_t *target(int k)
{
	return k < MON_BASE ? alive_puppet(k) : k - MON_BASE < g_mon_count ? g_mon[k - MON_BASE] : NULL;
}

static uint8_t *alive_puppet(int id)
{
	uint8_t *p = t2b_player(id), *pup;

	if (!*(uint8_t *)(p + PL_PRESENT) || *(int *)(p + PL_STATE) != 3)
		return NULL;
	pup = *(uint8_t **)(p + PL_PUPPET);
	return pup && *(float *)(pup + ACT_HEALTH) > 0.0f ? pup : NULL;
}

static float dist3(const float *a, const float *b)
{
	float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];

	return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* The nearest visible enemy, -1 if none. */
/* The nearest visible enemy, -1 if none. A new one must be within the field of view; the current one is
 * kept while visible. */
static int pick_enemy(int id, uint8_t *pup, int current, float fov)
{
	int best = -1, monkey = t2b_monkey();
	float bd = 1e30f, yaw = *(float *)(pup + ACT_YAW), *o = (float *)(pup + ACT_ORIGIN);

	for (int k = 0; k < MON_BASE + g_mon_count; k++) {
		uint8_t *e = k < MON_BASE && (k == id || t2b_teammates(id, k) || (monkey >= 0 && id != monkey && k != monkey))
		                 ? NULL
		                 : target(k);
		float d, *eo, off;

		if (!e)
			continue;
		eo = (float *)(e + ACT_ORIGIN);
		d = dist3(o, eo);
		if (k != current && fov < 360.0f) {
			off = atan2f(eo[0] - o[0], eo[1] - o[1]) - yaw;
			while (off > 3.14159265f)
				off -= 6.2831853f;
			while (off < -3.14159265f)
				off += 6.2831853f;
			if (fabsf(off) > fov * 0.5f * DEG)
				continue;
		}
		if (d < bd && visible(pup, e)) {
			bd = d;
			best = k;
		}
	}
	return best;
}

/* Where the nearest living enemy is, seen or not. */
int t2b_fight_hunt(int id, float out[3])
{
	uint8_t *pup = alive_puppet(id);
	float bd = 1e30f, *o;
	int found = 0, monkey = t2b_monkey();

	if (!pup)
		return 0;
	o = (float *)(pup + ACT_ORIGIN);
	for (int k = 0; k < MON_BASE + g_mon_count; k++) {
		uint8_t *e = k < MON_BASE && (k == id || t2b_teammates(id, k) || (monkey >= 0 && k != monkey)) ? NULL : target(k);
		float d;

		if (e && (d = dist3(o, (float *)(e + ACT_ORIGIN))) < bd) {
			bd = d;
			memcpy(out, e + ACT_ORIGIN, 12);
			found = 1;
		}
	}
	return found;
}

static float frand(void)
{
	return (float)rand() / RAND_MAX * 2.0f - 1.0f;
}

static float wrap_pi(float a)
{
	while (a > 3.14159265f)
		a -= 6.2831853f;
	while (a < -3.14159265f)
		a += 6.2831853f;
	return a;
}

static float clampf(float v, float lim)
{
	return v > lim ? lim : v < -lim ? -lim : v;
}

/* Primary-fire projectile speed (units/s) and gravity (units/s^2, down) per weapon index
 * (Documentation/engine/projectiles.md); accelerating ones at a mean speed, 0 = do not lead (homing). */
static void projectile(int weapon, float *speed, float *gravity)
{
	*gravity = 0.0f;
	switch (weapon) {
	case 24: *speed = 12288.0f; break;
	case 25: *speed = 4096.0f; break;
	case 10: *speed = 25600.0f; break;
	case 11: *speed = 15000.0f; break;
	case 31: *speed = 13000.0f; break;
	case 4: case 5: case 28: *speed = 30720.0f; break;
	case 8: *speed = 40960.0f; break;
	case 9: *speed = 20480.0f; break;
	case 15: case 29: *speed = 2240.0f; *gravity = 1840.0f; break;
	case 26: *speed = 5000.0f; break;
	case 16: *speed = 4500.0f; break;
	case 2: case 3: *speed = 3072.0f; *gravity = 1632.0f; break;
	default: *speed = 0.0f;
	}
}

static int no_lead(void)
{
	static int v = -1;
	char b[4];

	if (v < 0)
		v = GetEnvironmentVariableA("T2B_NOLEAD", b, sizeof b) && b[0] == '1';
	return v;
}

/* Where to aim so the shot meets a target moving at its (smoothed) velocity. */
static void lead(fight_t *f, uint8_t *p, const float eye_pos[3], uint8_t *target, float aim[3])
{
	uint8_t *mc = is_monster(target) ? NULL : *(uint8_t **)(target + ACT_MOVEMENT);
	float speed, gravity, t = 0.0f;

	if (!mc)
		return;
	/* Per-tic velocity jitters; ~10 tics of smoothing keeps the aim point steady. */
	for (int k = 0; k < 2; k++)
		f->vel[k] += (*(float *)(mc + MOVE_VELOCITY + 4 * k) * 60.0f - f->vel[k]) * 0.1f;
	projectile(*(int *)(p + PL_WEAPON), &speed, &gravity);
	if (speed <= 0.0f)
		return;
	for (int it = 0; it < 2; it++) {
		float dx = aim[0] + f->vel[0] * t - eye_pos[0], dy = aim[1] + f->vel[1] * t - eye_pos[1], dz = aim[2] - eye_pos[2];

		t = sqrtf(dx * dx + dy * dy + dz * dz) / speed;
	}
	if (t > 1.5f)
		t = 1.5f;
	aim[0] += f->vel[0] * t;
	aim[1] += f->vel[1] * t;
	aim[2] += 0.5f * gravity * t * t;
}

/* Fighting movement: strafe across the enemy's line, close in from afar, back off when close. Close up
 * it replaces steering; at range it adds the strafe to the route. Never steps where it could fall. */
static void combat_move(int id, fight_t *f, const t2b_skill_t *sk, uint8_t *pup, float to_enemy, unsigned n,
                        float mv[2])
{
	float *pos = (float *)(pup + ACT_ORIGIN), fx = sinf(to_enemy), fy = cosf(to_enemy), rx = fy, ry = -fx;
	int cur = t2b_nav_puppet_region(pup);

	(void)id;
	if (sk->strafe <= 0.0f || cur < 0)
		return;
	if (n >= f->strafe_until || !f->strafe_dir) {
		f->strafe_dir = rand() & 1 ? 1 : -1;
		f->strafe_until = n + 25 + (unsigned)(rand() % 50);
	}
	for (int attempt = 0; attempt < 2; attempt++) {
		float s = f->strafe_dir * sk->strafe, c, v[2], len;

		c = f->range > 700.0f ? 0.0f : f->range < 250.0f ? -0.7f : 0.0f;
		v[0] = c * fx + s * rx;
		v[1] = c * fy + s * ry;
		if (f->range > 700.0f) {
			v[0] += mv[0];
			v[1] += mv[1];
		}
		len = sqrtf(v[0] * v[0] + v[1] * v[1]);
		if (len < 0.01f)
			return;
		if (t2b_nav_safe_step(cur, pos, pos[0] + v[0] / len * 64.0f, pos[1] + v[1] / len * 64.0f)) {
			mv[0] = v[0] / (len > 1.0f ? len : 1.0f);
			mv[1] = v[1] / (len > 1.0f ? len : 1.0f);
			return;
		}
		f->strafe_dir = -f->strafe_dir; /* the other side, then steering's own move */
	}
}

/* Out of sight: chase it unless it died. */
static void enemy_gone(int id, fight_t *f, int enemy)
{
	if (target(enemy)) {
		f->lost = 1;
		return;
	}
	f->seen_tic = 0;
	t2b_log("bot %d: enemy %d died while we fought it", id, enemy);
}

/* Face and shoot a visible enemy. Called after steering wrote the command: keeps its move direction,
 * re-expressed relative to the new facing. Returns 1 while fighting. */
int t2b_fight(int id, uint8_t *p, uint8_t *pup, unsigned n)
{
	fight_t *f = &g_fight[id];
	uint8_t *e;
	float a[3], b[3], yaw = *(float *)(pup + ACT_YAW), pitch = *(float *)(pup + ACT_PITCH);
	float want_yaw, want_pitch, dyaw, dpitch, fwd, side, h, turn, ny, mv[2];
	const t2b_skill_t *sk = t2b_skill(id);

	/* Monster indices change with every scan: follow the actor. */
	if (f->enemy >= MON_BASE) {
		int k = 0;

		while (k < g_mon_count && g_mon[k] != f->enemy_actor)
			k++;
		f->enemy = k < g_mon_count ? MON_BASE + k : -1;
		if (f->enemy < 0) {
			f->seen_tic = 0;
			t2b_log("bot %d: monster killed or gone", id);
		}
	}
	if (n % 6 == 0) {
		int prev = f->enemy;

		f->enemy = pick_enemy(id, pup, prev, sk->fov);
		if (f->enemy != prev) {
			f->vel[0] = f->vel[1] = 0.0f;
			f->react_until = n + (unsigned)(sk->reaction * 60.0f);
			/* A new enemy is first aimed at a full error off, which drifts in. */
			for (int k = 0; k < 2; k++)
				f->err[k] = (rand() & 1 ? 1.0f : -1.0f) * sk->aim_error * DEG * (k ? 0.6f : 1.0f);
		}
		if (f->enemy < 0 && prev >= 0)
			enemy_gone(id, f, prev);
	}
	e = f->enemy >= 0 ? target(f->enemy) : NULL;
	f->enemy_actor = e;
	if (!e) {
		if (f->enemy >= 0)
			enemy_gone(id, f, f->enemy);
		f->enemy = -1;
		f->fire_tics = 0;
		f->range = 0.0f;
		f->enemy_health = 0.0f;
		return 0;
	}
	eye(pup, a);
	chest(e, b);
	f->range = dist3(a, b);
	if (sk->lead && !no_lead())
		lead(f, p, a, e, b);
	{
		float hp = *(float *)(e + ACT_HEALTH);

		if (f->last_shot && n - f->last_shot < 60 && hp < f->enemy_health)
			f->damage += f->enemy_health - hp;
		f->enemy_health = hp;
	}
	f->seen_tic = n;
	memcpy(f->seen_at, e + ACT_ORIGIN, 12);
	h = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]));
	want_yaw = atan2f(b[0] - a[0], b[1] - a[1]);
	want_pitch = -atan2f(b[2] - a[2], h); /* positive pitch looks down */
	/* Aim error: an offset drifting toward a new random goal every half second. */
	if (n % 30 == 0) {
		f->err_goal[0] = frand() * sk->aim_error * DEG;
		f->err_goal[1] = frand() * sk->aim_error * DEG * 0.6f;
	}
	for (int k = 0; k < 2; k++)
		f->err[k] += (f->err_goal[k] - f->err[k]) * 0.08f;
	dyaw = wrap_pi(want_yaw + f->err[0] - yaw);
	dpitch = wrap_pi(want_pitch + f->err[1] - pitch);
	if (!f->logged) {
		f->logged = 1;
		t2b_log("bot %d: sees %d at %.0f: eye %.0f, yaw %.2f want %.2f, pitch %.2f want %.2f rad", id, f->enemy,
		        dist3(a, b), view_height(pup), yaw, want_yaw, pitch, want_pitch);
	}
	if (n % 60 == 0)
		t2b_log("bot %d: fighting %d at %.0f, its health %.0f, ours %.0f, weapon %d, pitch %.2f want %.2f", id, f->enemy, dist3(a, b),
		        *(float *)(e + ACT_HEALTH), *(float *)(pup + ACT_HEALTH), *(int *)(p + PL_WEAPON), pitch, want_pitch);
	turn = sk->turn * DEG;
	/* Steering's move, as a world vector: forward is (sin yaw, cos yaw), right (cos yaw, -sin yaw). */
	fwd = *(float *)(p + CMD_FORWARD);
	side = *(float *)(p + CMD_SIDE);
	mv[0] = fwd * sinf(yaw) + side * cosf(yaw);
	mv[1] = fwd * cosf(yaw) - side * sinf(yaw);
	combat_move(id, f, sk, pup, want_yaw, n, mv);
	ny = yaw + clampf(dyaw, turn);
	*(float *)(p + CMD_FORWARD) = clampf(mv[0] * sinf(ny) + mv[1] * cosf(ny), 1.0f);
	*(float *)(p + CMD_SIDE) = clampf(mv[0] * cosf(ny) - mv[1] * sinf(ny), 1.0f);
	*(float *)(p + CMD_YAW) = clampf(dyaw, turn);
	*(float *)(p + CMD_PITCH) = clampf(dpitch, turn);
	/* Fire in bursts while roughly on target: a weapon fires on a fresh press. */
	if (fabsf(dyaw) < sk->fire_cone * DEG && fabsf(dpitch) < sk->fire_cone * DEG * 1.3f && n >= f->react_until &&
	    (sk->range <= 0.0f || f->range <= sk->range))
		f->fire_tics++;
	else
		f->fire_tics = 0;
	if (f->fire_tics && f->fire_tics % sk->burst_gap < 10) {
		*(uint16_t *)(p + CMD_BUTTONS) |= BTN_ATTACK;
		if (f->fire_tics % sk->burst_gap == 1) {
			f->shots++;
			f->last_shot = n;
		}
	}
	return 1;
}

/* Once, when the enemy went out of sight: where it was last seen. */
int t2b_fight_lost(int id, float out[3])
{
	fight_t *f = &g_fight[id];

	if (!f->lost)
		return 0;
	f->lost = 0;
	memcpy(out, f->seen_at, 12);
	return f->seen_tic != 0;
}

void t2b_fight_stats(int id, unsigned *shots, float *damage)
{
	*shots = g_fight[id].shots;
	*damage = g_fight[id].damage;
}

/* Saw an enemy within the last 3 s. */
int t2b_fight_recent(int id, unsigned n)
{
	return g_fight[id].seen_tic && n - g_fight[id].seen_tic < 180;
}

void t2b_fight_reset(int id)
{
	g_fight[id].enemy = -1;
	g_fight[id].fire_tics = 0;
	g_fight[id].lost = 0;
}

/* Weapon indices (players.md, Weapons) best first; splash weapons only at range, Nuke and PFM never. */
static const int g_near[] = {9, 8, 19, 28, 10, 25, 11, 31, 5, 4, 3, 24, 6, 7, 27, 2, 20, 1, 0, 23, -1};
static const int g_far[] = {16, 26, 13, 32, 10, 25, 28, 11, 31, 3, 15, 29, 5, 9, 8, 4, 24, 6, 7, 27, 2, 20, 19, 1, 0, 23, -1};

static int usable(uint8_t *p, int i)
{
	uint8_t *entries = *(uint8_t **)(p + PL_WEAPONS), *w, *ammo, *def;

	if (!entries || i >= *(int *)(p + PL_WEAPON_COUNT))
		return 0;
	w = entries + (size_t)i * WEAPON_ENTRY_SIZE;
	if (!w[WENT_OWNED] || !*(uint8_t **)w || !(*(uint16_t *)(*(uint8_t **)w + WPN_FLAGS) & WPN_ALLOW_MP))
		return 0;
	ammo = *(uint8_t **)(w + WENT_AMMO);
	if (!ammo)
		return 1;
	def = *(uint8_t **)(ammo + AMMO_DEF);
	return (def && def[AMMODEF_RECHARGE]) || *(int *)ammo > 0;
}

/* Twice a second: switch to the best usable weapon for the enemy's range. */
void t2b_fight_weapon(int id, uint8_t *p, unsigned n)
{
	fight_t *f = &g_fight[id];
	const int *list = f->range > 0.0f && f->range < 350.0f ? g_near : g_far;
	int cur = *(int *)(p + PL_WEAPON);

	if (n % 30 || *(int *)(p + PL_WEAPON_PENDING) >= 0)
		return;
	for (; *list >= 0; list++)
		if (usable(p, *list)) {
			if (*list != cur) {
				t2b_log("bot %d: weapon %d -> %d (range %.0f)", id, cur, *list, f->range);
				((select_weapon_fn)T2B_VA(RVA_SELECT_WEAPON))(p, *list);
			}
			return;
		}
}
