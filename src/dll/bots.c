#include "engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_added;
static int g_auto = -1; /* T2B_BOTS: local players to add after a map starts */
static int g_is_bot[MAX_PLAYERS];
static unsigned g_tics[MAX_PLAYERS];

typedef void (*pass4_fn)(void *, void *, void *, void *);
static pass4_fn g_orig_pre_world;
static char (*g_orig_is_local_id)(void *, int);

static uint8_t *game(void)
{
	return T2B_VA(RVA_GAME);
}

uint8_t *t2b_player(int id)
{
	return game() + GAME_PLAYERS + (size_t)id * PLAYER_SIZE;
}

static void *game_mode(void)
{
	return *(void **)(game() + GAME_MODE);
}

typedef struct {
	float goal[3]; /* roam goal: a region centroid */
	int have_goal;
	unsigned goal_tic; /* tic the goal was picked */
	float target[3]; /* next route point */
	int have_target;
	float last_pos[3]; /* for the stuck check */
	unsigned stuck; /* seconds without progress */
	unsigned no_route; /* searches in a row that found none */
	unsigned reached, dropped, stuck_secs, refused; /* stats; refused: goals whose route climbs a wall */
	float travelled;
} bot_nav_t;

static bot_nav_t g_nav[MAX_PLAYERS];
static int g_follow = -1; /* T2B_FOLLOW=1 or `bot follow`: chase the host instead of roaming */

void t2b_bots_follow(int on)
{
	g_follow = on;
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

static float dist2d(const float *a, const float *b)
{
	float dx = a[0] - b[0], dy = a[1] - b[1];

	return sqrtf(dx * dx + dy * dy);
}

/* A random region's centroid. */
static int random_goal(float out[3])
{
	uint8_t *regions = *(uint8_t **)T2B_VA(RVA_REGIONS);
	int count = *(int *)T2B_VA(RVA_REGION_COUNT);
	uint8_t *r;

	if (!regions || count <= 0)
		return 0;
	r = regions + (size_t)(((unsigned)rand() << 15 | (unsigned)rand()) % (unsigned)count) * REGION_SIZE;
	if (*(uint16_t *)(r + 0x20) & REGION_WALL)
		return 0; /* the route check compares floors only */
	for (int k = 0; k < 3; k++) {
		float *v0 = *(float **)(r + 0x28), *v1 = *(float **)(r + 0x30), *v2 = *(float **)(r + 0x38);

		if (!v0 || !v1 || !v2)
			return 0;
		out[k] = (v0[k] + v1[k] + v2[k]) / 3.0f;
	}
	return 1;
}

/* T2B_GOAL="x y z": always this goal, to reproduce a route. */
static int fixed_goal(float out[3])
{
	char v[64];

	return GetEnvironmentVariableA("T2B_GOAL", v, sizeof v) &&
	       sscanf_s(v, "%f %f %f", &out[0], &out[1], &out[2]) == 3;
}

static void drop_goal(int id, bot_nav_t *nv, const char *why)
{
	nv->dropped++;
	nv->have_goal = 0;
	nv->stuck = 0;
	t2b_log("bot %d: goal (%.0f %.0f %.0f) dropped: %s", id, nv->goal[0], nv->goal[1], nv->goal[2], why);
}

/* Roam region centroids (or chase the host): re-route every 15 tics, turn toward the next
 * point, walk through it; when stuck jump, then strafe, then give the goal up. */
static void steer(int id, uint8_t *p, uint8_t *pup, unsigned n)
{
	bot_nav_t *nv = &g_nav[id];
	uint8_t *host = *(uint8_t **)(t2b_player(0) + PL_PUPPET);
	float *pos = (float *)(pup + ACT_ORIGIN), dist, turn;
	uint8_t *mc = *(uint8_t **)(pup + ACT_MOVEMENT);
	uint32_t clip = mc ? *(uint32_t *)(mc + MOVE_CLIP) : CF_CHARACTER;
	char v[8];

	if (g_follow < 0)
		g_follow = GetEnvironmentVariableA("T2B_FOLLOW", v, sizeof v) && v[0] == '1';
	if (g_follow) {
		if (!host)
			return;
		memcpy(nv->goal, host + ACT_ORIGIN, sizeof nv->goal);
		nv->have_goal = 1;
	} else if (!nv->have_goal) {
		float next[3];
		int from, to;

		if (!(fixed_goal(nv->goal) || random_goal(nv->goal)) ||
		    t2b_nav_find(pup, nv->goal, clip, next, &from, &to) <= 0)
			return; /* try another next tic */
		if (t2b_nav_last_blocked()) {
			nv->refused++;
			return;
		}
		nv->have_goal = 1;
		nv->goal_tic = n;
		nv->stuck = 0;
		nv->have_target = 1; /* a second search in the same tic finds no route */
		nv->no_route = 0;
		memcpy(nv->target, next, sizeof next);
		t2b_log("bot %d: tic %u at (%.0f %.0f %.0f) region %d: goal (%.0f %.0f %.0f) region %d, %.0f away",
		        id, n, pos[0], pos[1], pos[2], from, nv->goal[0], nv->goal[1], nv->goal[2], to,
		        dist2d(pos, nv->goal));
	}
	if (dist2d(pos, nv->goal) < (g_follow ? 128.0f : 64.0f) && fabsf(pos[2] - nv->goal[2]) < 96.0f) {
		if (!g_follow) {
			nv->reached++;
			nv->have_goal = 0;
			t2b_log("bot %d: goal reached in %.1f s", id, (n - nv->goal_tic) / 60.0f);
		}
		return;
	}
	if (!g_follow && n - nv->goal_tic > 30 * 60) {
		drop_goal(id, nv, "30 s");
		return;
	}
	if (n % 15 == 0 && n != nv->goal_tic) {
		int from, to;
		float next[3];

		nv->have_target = t2b_nav_find(pup, nv->goal, clip, next, &from, &to) > 0;
		if (nv->have_target)
			memcpy(nv->target, next, sizeof next);
		if (nv->stuck >= 2 && n % 60 == 0) {
			char a[160], b[160];

			t2b_nav_describe(from, a, sizeof a);
			t2b_nav_describe(nv->have_target ? t2b_nav_last_next() : -1, b, sizeof b);
			t2b_log("bot %d: stuck in %s; next (%.0f %.0f %.0f) in %s", id, a, next[0], next[1], next[2], b);
		}
		if (nv->have_target && !g_follow && t2b_nav_last_blocked()) {
			drop_goal(id, nv, "route climbs a wall");
			return;
		}
		if (!nv->have_target && !g_follow && ++nv->no_route >= 2) {
			drop_goal(id, nv, "no route");
			return;
		}
		if (nv->have_target)
			nv->no_route = 0;
	}
	if (!nv->have_target)
		return;
	dist = dist2d(pos, nv->target);
	/* The search moves on only once we are in the next region: walk through the point. */
	turn = dist < 48.0f ? 0.0f : wrap_pi(atan2f(nv->target[0] - pos[0], nv->target[1] - pos[1]) -
	                                     *(float *)(pup + ACT_YAW));
	*(float *)(p + CMD_YAW) = clampf(turn, 0.15f);
	*(float *)(p + CMD_FORWARD) = fabsf(turn) < 0.8f ? 1.0f : 0.2f;
	if (n % 60 == 0) {
		float h = dist2d(pos, nv->last_pos), dz = pos[2] - nv->last_pos[2];
		float moved = sqrtf(h * h + dz * dz); /* lifts move only in z */

		nv->travelled += moved < 2000.0f ? moved : 0.0f; /* not across a respawn */
		if (dz > 60.0f && dz < 2000.0f) {
			uint8_t *wc = *(uint8_t **)(pup + 0x188);
			char a[200];

			t2b_nav_describe(wc ? (int)((*(uintptr_t *)(wc + 0x68) - *(uintptr_t *)T2B_VA(RVA_REGIONS)) / REGION_SIZE) : -1,
			                 a, sizeof a);
			t2b_log("bot %d: rose %.0f to (%.0f %.0f %.0f), wc flags %08x, in %s", id, dz, pos[0], pos[1], pos[2],
			        wc ? *(uint32_t *)(wc + 0xd0) : 0, a);
		}
		nv->stuck = moved < 32.0f ? nv->stuck + 1 : 0;
		nv->stuck_secs += nv->stuck ? 1 : 0;
		memcpy(nv->last_pos, pos, sizeof nv->last_pos);
		if (nv->stuck)
			t2b_log("bot %d: stuck at (%.0f %.0f %.0f) for %u s", id, pos[0], pos[1], pos[2], nv->stuck);
		if (!g_follow && nv->stuck >= 6) {
				drop_goal(id, nv, "stuck");
			return;
		}
	}
	if (nv->stuck >= 2 && n % 60 < 4)
		*(uint16_t *)(p + CMD_BUTTONS) |= BTN_JUMP;
	if (nv->stuck >= 4)
		*(float *)(p + CMD_SIDE) = (n / 60) & 1 ? 1.0f : -1.0f;
}

static void log_stats(int id, unsigned n)
{
	bot_nav_t *nv = &g_nav[id];

	t2b_log("bot %d: %u s: goals reached %u dropped %u refused %u, stuck %u s, travelled %.0f", id,
	        n / 60, nv->reached, nv->dropped, nv->refused, nv->stuck_secs, nv->travelled);
}

/* The world tic reads each player's command from its first 0x88 bytes. */
static void write_cmd(int id)
{
	uint8_t *p = t2b_player(id), *pup = *(uint8_t **)(p + PL_PUPPET);
	unsigned n = g_tics[id]++;

	memset(p, 0, LOCAL_CMD_SIZE);
	if (n % 3600 == 0)
		log_stats(id, n);
	if (!pup || *(int *)(p + PL_STATE) != 3)
		return;
	if (*(float *)(pup + ACT_HEALTH) <= 0.0f) {
		/* Respawn takes a fresh press. */
		*(uint16_t *)(p + CMD_BUTTONS) = (n % 20) < 5 ? BTN_ATTACK : 0;
		g_nav[id].have_goal = g_nav[id].have_target = 0;
		return;
	}
	steer(id, p, pup, n);
}

/* Runs after the engine copied the local commands into the players, before the world tic. */
static void pre_world_hook(void *a, void *b, void *c, void *d)
{
	g_orig_pre_world(a, b, c, d);
	for (int id = 0; id < MAX_PLAYERS; id++)
		if (g_is_bot[id] && *(uint8_t *)(t2b_player(id) + PL_PRESENT)) {
			write_cmd(id);
		}
}

/* A host ticks a non-local player only per queued network command; bots tick as local ones. */
static char is_local_id_hook(void *game, int id)
{
	if (id >= 0 && id < MAX_PLAYERS && g_is_bot[id])
		return 1;
	return g_orig_is_local_id(game, id);
}

int t2b_bots_init(void)
{
	srand(GetTickCount());
	return t2b_hook_call(SITE_PRE_WORLD, RVA_PRE_WORLD, (void *)pre_world_hook,
	                     (void **)&g_orig_pre_world) &&
	       t2b_hook_vtable(RVA_VT_TUROKGAME, VT_TUROKGAME_IS_LOCAL_ID, (void *)is_local_id_hook,
	                       (void **)&g_orig_is_local_id);
}

int t2b_bot_add(void)
{
	int slot = t2b_count_local_users();
	uint8_t *p;
	void *gm;

	gm = game_mode();
	if (!gm || *(uintptr_t *)gm == (uintptr_t)T2B_VA(RVA_VT_GAMEMODE_SP)) {
		t2b_log("bot add: not in a multiplayer game");
		g_auto = 0;
		return g_added;
	}
	if (slot < 1 || slot >= MAX_LOCALPLAYERS) {
		t2b_log("bot add: no free local slot (%d in use)", slot);
		return g_added;
	}
	t2b_add_local_player();
	p = t2b_player(slot);
	t2b_log("bot add: slot %d present %d state %d puppet %p", slot, *(uint8_t *)(p + PL_PRESENT),
	        *(int *)(p + PL_STATE), *(void **)(p + PL_PUPPET));
	if (!*(uint8_t *)(p + PL_PRESENT))
		return g_added;
	g_is_bot[slot] = 1;
	/* Level start gives every id a puppet; only the game mode's join spawns it (state 3). */
	if (*(int *)(p + PL_STATE) != 3) {
		((void (*)(void *, int))VSLOT(gm, GM_PLAYER_JOINED * 8))(gm, slot);
		t2b_log("bot add: game mode %p joined %d: state %d puppet %p", gm, slot,
		        *(int *)(p + PL_STATE), *(void **)(p + PL_PUPPET));
	}
	return ++g_added;
}

void t2b_bot_status(void)
{
	for (int id = 0; id < MAX_PLAYERS; id++) {
		uint8_t *p = t2b_player(id), *pup;

		if (!*(uint8_t *)(p + PL_PRESENT))
			continue;
		pup = *(uint8_t **)(p + PL_PUPPET);
		t2b_print("%2d %-4s state %d %s", id, g_is_bot[id] ? "bot" : "", *(int *)(p + PL_STATE),
		          pup ? "puppet" : "no puppet");
		if (pup)
			t2b_print("   at (%.0f %.0f %.0f) health %.0f", *(float *)(pup + ACT_ORIGIN),
			          *(float *)(pup + ACT_ORIGIN + 4), *(float *)(pup + ACT_ORIGIN + 8),
			          *(float *)(pup + ACT_HEALTH));
	}
}

/* One add per second from level tic 300, so each settles before the next. */
void t2b_bots_tic(int in_map, int level_tic)
{
	char v[16];

	if (g_auto < 0)
		g_auto = GetEnvironmentVariableA("T2B_BOTS", v, sizeof v) ? atoi(v) : 0;
	if (in_map && level_tic >= 240 && level_tic <= 1800 && level_tic % 300 == 240)
		t2b_lifts_log();
	if (!in_map || g_added >= g_auto || level_tic < 300 || level_tic % 60)
		return;
	t2b_bot_add();
}
