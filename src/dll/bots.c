#include "engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_auto = -1; /* T2B_BOTS: local players to add after a map starts */
static int g_is_bot[MAX_PLAYERS];
static unsigned g_tics[MAX_PLAYERS];

typedef void (*pass4_fn)(void *, void *, void *, void *);
static pass4_fn g_orig_pre_world;
static char (*g_orig_is_local_id)(void *, int);
static void *(*g_orig_user_name[2])(void *, void *, int, void *);
static unsigned g_bot_slots; /* local slots `bot add` signed in */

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

/* Frag Tag: the player who scores by touching the talisman, and the only one worth killing; -1 in other modes. */
int t2b_monkey(void)
{
	void *gm = game_mode();

	return gm && *(uintptr_t *)gm == (uintptr_t)T2B_VA(RVA_VT_GAMEMODE_FRAGTAG) ? *(int *)((uint8_t *)gm + GM_FT_MONKEY)
	                                                                            : -1;
}

/* Where to head with no pickup in mind: the monkey goes for the talisman, everyone else for the nearest enemy
 * (only the monkey in Frag Tag). */
static int hunt_goal(int id, float out[3])
{
	uint8_t *tag;

	if (t2b_monkey() != id)
		return t2b_fight_hunt(id, out);
	tag = *(uint8_t **)((uint8_t *)game_mode() + GM_FT_TAG);
	if (!tag || tag[OBJ_REMOVED])
		return 0;
	memcpy(out, tag + ACT_ORIGIN, 12);
	return 1;
}

/* Same team in a team game; the engine then blocks damage between them. */
int t2b_teammates(int a, int b)
{
	void *gm = game_mode();
	int ta = *(int *)(t2b_player(a) + PL_TEAM);

	return gm && ((char (*)(void *))VSLOT(gm, GM_IS_TEAM_GAME * 8))(gm) && ta >= 0 &&
	       ta == *(int *)(t2b_player(b) + PL_TEAM);
}

#define PATH_MAX 2048

typedef struct {
	float goal[3]; /* roam goal: a region centroid */
	int have_goal;
	unsigned goal_tic; /* tic the goal was picked */
	unsigned prog_goal_tic, prog_tic; /* goal the progress check tracks, tic of its last gain */
	int best_left; /* fewest route regions left to that goal */
	float tic_pos[3]; /* position a tic ago */
	unsigned ledge_goal_tic, ledge_hold; /* the ledge guard held the bot on this goal, and until this tic */
	int ledge_step; /* at this route step */
	float last_pos[3]; /* for the stuck check */
	unsigned stuck; /* seconds without progress */
	unsigned reached, dropped, stuck_secs, refused, deaths, chases, items, detours; /* stats; refused: goals with no route */
	int item_goal; /* the goal is a pickup */
	int hunt; /* the goal is where the nearest living enemy was */
	float skip[3]; /* a pickup with no route, avoided for 10 s */
	unsigned skip_tic;
	float travelled;
	int path[PATH_MAX]; /* regions from where the route was planned to the goal */
	int path_len, path_pos;
	unsigned off_path; /* tics outside the next few path regions */
	unsigned jump_tics; /* tics left to hold jump */
	unsigned wall_tic; /* first tic at the foot of a climb wall, 0 when not there */
	unsigned item_refusals, item_pause; /* unreachable pickups in a row; no pickup goals before item_pause */
	float hist[3][3]; /* origin each of the last 3 seconds */
	float prev_pos[3]; /* last tic's origin and region, to spot teleports */
	int landed; /* the region a teleport put the bot in, until it leaves it */
	int prev_region;
} bot_nav_t;

static bot_nav_t g_nav[MAX_PLAYERS];

/* Bots in the current match; a new match clears every player but the host, so forget those that left. */
static int bots_present(void)
{
	int n = 0;

	for (int id = 0; id < MAX_PLAYERS; id++)
		if (g_is_bot[id] && !(g_is_bot[id] = *(uint8_t *)(t2b_player(id) + PL_PRESENT) != 0))
			g_nav[id] = (bot_nav_t){.prev_region = -1};
		else
			n += g_is_bot[id];
	return n;
}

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
		return 0; /* nobody stands on a wall */
	for (int k = 0; k < 3; k++) {
		float *v0 = *(float **)(r + 0x28), *v1 = *(float **)(r + 0x30), *v2 = *(float **)(r + 0x38);

		if (!v0 || !v1 || !v2)
			return 0;
		out[k] = (v0[k] + v1[k] + v2[k]) / 3.0f;
	}
	return 1;
}

/* T2B_TRACE=1: log each route and the bot's progress along it twice a second. */
static int trace(void)
{
	static int t;

	if (!t) {
		char v[4];

		t = GetEnvironmentVariableA("T2B_TRACE", v, sizeof v) && v[0] == '1' ? 1 : -1;
	}
	return t > 0;
}

/* T2B_TRACE_AT="r1 r2 ...": log every tic spent in these regions. */
static int trace_tic(int region)
{
	static int list[16], count = -1;

	if (count < 0) {
		char v[128], *q = v, *e;

		count = 0;
		if (GetEnvironmentVariableA("T2B_TRACE_AT", v, sizeof v))
			for (long r; count < 16 && (r = strtol(q, &e, 10), e != q); q = e)
				list[count++] = (int)r;
	}
	for (int i = 0; i < count; i++)
		if (list[i] == region)
			return 1;
	return 0;
}

static void trace_route(int id, const bot_nav_t *nv)
{
	char line[512];
	int len = 0;

	for (int k = 0; k < nv->path_len && len < (int)sizeof line - 16; k++)
		len += sprintf_s(line + len, sizeof line - len, " %d", nv->path[k]);
	t2b_log("bot %d: route%s", id, line);
	for (int k = 0; k < nv->path_len && k < 12; k++)
		t2b_nav_dump(nv->path[k]);
}

/* T2B_GOAL="x y z": always this goal, to reproduce a route. */
/* T2B_GOAL="x y z[;x y z...]": the points in turn, one per goal. */
static int fixed_goal(unsigned k, float out[3])
{
	char v[256], *p = v;
	int count = 1;

	if (!GetEnvironmentVariableA("T2B_GOAL", v, sizeof v))
		return 0;
	for (char *q = v; *q; q++)
		count += *q == ';';
	for (k %= (unsigned)count; k; k--)
		p = strchr(p, ';') + 1;
	return sscanf_s(p, "%f %f %f", &out[0], &out[1], &out[2]) == 3;
}

static void drop_goal(int id, bot_nav_t *nv, const char *why)
{
	if (nv->item_goal) {
		memcpy(nv->skip, nv->goal, sizeof nv->skip);
		nv->skip_tic = g_tics[id];
	}
	/* Given up where the ledge guard held the bot: that crossing is blocked by something unmapped. */
	if (nv->ledge_goal_tic == nv->goal_tic && nv->ledge_hold && nv->ledge_step == nv->path_pos && nv->path_pos + 1 < nv->path_len) {
		t2b_log("bot %d: blocked crossing region %d to %d", id, nv->path[nv->path_pos], nv->path[nv->path_pos + 1]);
		t2b_nav_block(nv->path[nv->path_pos], nv->path[nv->path_pos + 1]);
	}
	nv->ledge_hold = 0;
	nv->dropped++;
	nv->have_goal = 0;
	nv->stuck = 0;
	t2b_log("bot %d: goal (%.0f %.0f %.0f) dropped: %s, at path step %d of %d", id, nv->goal[0], nv->goal[1], nv->goal[2], why,
	        nv->path_pos, nv->path_len);
	for (int k = nv->path_pos; k < nv->path_len && k < nv->path_pos + 3; k++) {
		char d[200];

		t2b_nav_describe(nv->path[k], d, sizeof d);
		t2b_log("  step %d: %s", k, d);
	}
}

static int replan(bot_nav_t *nv, int cur)
{
	nv->path_len = t2b_nav_plan(cur, cur == nv->landed, t2b_nav_region(nv->goal), nv->path, PATH_MAX);
	nv->path_pos = 0;
	nv->off_path = 0;
	return nv->path_len;
}

/* In water forward follows pitch: look at the next point. Jump rises underwater; at the surface a fresh
 * jump press leaves the water, so the hold in jump_tics lapses one tic before each new press. */
static void swim(int id, bot_nav_t *nv, uint8_t *p, uint8_t *pup, const float target[3], unsigned n)
{
	unsigned mode = *(uint16_t *)(pup + PUP_MODE);
	float *pos = (float *)(pup + ACT_ORIGIN), pitch = *(float *)(pup + ACT_PITCH), want = 0.0f;
	float h = dist2d(pos, target), dz = target[2] - pos[2], air = *(float *)(pup + PUP_AIR);

	if (mode != 3 && mode != 4) {
		*(float *)(p + CMD_PITCH) = clampf(-pitch, 0.05f);
		return;
	}
	if (mode == 4) {
		if (air > 30.0f)
			dz = 1000.0f; /* surface before drowning */
		want = -atan2f(dz, h > 1.0f ? h : 1.0f);
		if (dz > 32.0f)
			*(uint16_t *)(p + CMD_BUTTONS) |= BTN_JUMP;
	} else if (dz < -64.0f) {
		want = -atan2f(dz, h > 1.0f ? h : 1.0f);
	} else if (dz > 16.0f && h < 192.0f && !nv->jump_tics) {
		nv->jump_tics = 16;
	}
	want = clampf(want, 1.2f);
	*(float *)(p + CMD_PITCH) = clampf(want - pitch, 0.1f);
	if (n % 60 == 0) {
		uint8_t *wc = *(uint8_t **)(pup + ACT_WORLD), *mc = *(uint8_t **)(pup + ACT_MOVEMENT), *r = wc ? *(uint8_t **)(wc + WC_REGION) : NULL, *set = r ? *(uint8_t **)(r + 0x18) : NULL;
		float *v = mc ? (float *)(mc + MOVE_VELOCITY) : NULL;

		t2b_log("bot %d: swim mode %u level %d z %.0f surface %.0f vel (%.2f %.2f %.2f) air %.1f; target dz %.0f h %.0f pitch %.2f want %.2f",
		        id, mode, wc ? *(int *)(wc + WC_WATER_LEVEL) : -1, pos[2], set ? *(float *)(set + SET_SURFACE) : 0.0f,
		        v ? v[0] : 0.0f, v ? v[1] : 0.0f, v ? v[2] : 0.0f, air, dz, h, pitch, want);
	}
}

/* A climb wall next on the route: the engine steps onto it only facing within 40 degrees of straight in,
 * and climbs from in front of its plane. Walk to a point before the wall, square up, hold forward; a jump
 * against it also starts the climb. Climbing, keep facing it and never jump. */
static void climb(int id, bot_nav_t *nv, uint8_t *p, uint8_t *pup, unsigned n)
{
	float *pos = (float *)(pup + ACT_ORIGIN), yaw = *(float *)(pup + ACT_YAW), c[3], wn[2], off, side, w, turn;
	unsigned mode = *(uint16_t *)(pup + PUP_MODE);
	int k = nv->path_pos, found = 0;

	for (; k < nv->path_len && k <= nv->path_pos + 2 && !found; k++)
		found = t2b_nav_climb_wall(nv->path[k], c, wn);
	if (!found || (mode != PUP_MODE_CLIMB && c[2] < pos[2] - 32.0f)) {
		nv->wall_tic = 0;
		return;
	}
	off = (pos[0] - c[0]) * wn[0] + (pos[1] - c[1]) * wn[1];
	if (off < 0.0f)
		wn[0] = -wn[0], wn[1] = -wn[1], off = -off;
	w = atan2f(-wn[0], -wn[1]);
	if (mode != PUP_MODE_CLIMB && off > 96.0f) {
		nv->wall_tic = 0;
		return; /* steering heads for the wall */
	}
	turn = wrap_pi(w - yaw);
	/* Along the wall toward its centre: the right vector of yaw w is (cos w, -sin w). */
	side = (c[0] - pos[0]) * cosf(w) - (c[1] - pos[1]) * sinf(w);
	*(float *)(p + CMD_YAW) = clampf(turn, 0.15f);
	*(float *)(p + CMD_FORWARD) = 1.0f;
	*(float *)(p + CMD_SIDE) = clampf(side / 48.0f, 1.0f);
	if (mode == PUP_MODE_CLIMB) {
		nv->jump_tics = 0;
		*(uint16_t *)(p + CMD_BUTTONS) &= (uint16_t)~BTN_JUMP;
		if (!nv->wall_tic || n - nv->wall_tic < 2 * 60) {
			t2b_log("bot %d: climbing at z %.0f, wall top %.0f", id, pos[2], c[2]);
			nv->wall_tic = n - 2 * 60; /* log once */
		}
		return;
	}
	if (!nv->wall_tic)
		nv->wall_tic = n;
	if (fabsf(turn) < 0.3f && n - nv->wall_tic > 20 && !nv->jump_tics && (n - nv->wall_tic) % 40 == 0)
		nv->jump_tics = 10;
	if ((n - nv->wall_tic) % 120 == 60)
		t2b_log("bot %d: at climb wall %d: off %.0f side %.0f yaw off %.2f, mode %u", id, nv->path[k - 1], off, side, turn, mode);
}

/* Something unmapped (a prop) can push a walker sideways off a ledge: stop short of a drop that is not on the
 * route, and hold still a moment so pushing on does not edge the bot over. */
static void ledge_guard(bot_nav_t *nv, uint8_t *p, uint8_t *pup, int cur, unsigned n)
{
	float *pos = (float *)(pup + ACT_ORIGIN), mx = pos[0] - nv->tic_pos[0], my = pos[1] - nv->tic_pos[1];
	float sp = sqrtf(mx * mx + my * my), yaw = *(float *)(pup + ACT_YAW), ax, ay;
	int on_route = 0, hold = n < nv->ledge_hold;

	memcpy(nv->tic_pos, pos, sizeof nv->tic_pos);
	if (sp > 50.0f || *(uint16_t *)(pup + PUP_MODE) != 0 || t2b_nav_steep(cur))
		return;
	if (sp >= 0.2f) {
		ax = pos[0] + mx / sp * 24.0f, ay = pos[1] + my / sp * 24.0f;
		for (int k = nv->path_pos; k < nv->path_len && k <= nv->path_pos + 2; k++)
			on_route |= t2b_nav_contains(nv->path[k], ax, ay);
		if (!on_route && t2b_nav_drop(ax, ay, pos[2])) {
			hold = 1;
			nv->ledge_hold = n + 30;
			nv->ledge_goal_tic = nv->goal_tic;
			nv->ledge_step = nv->path_pos;
		}
	}
	if (!hold)
		return;
	/* Brake against the motion. Forward is (sin yaw, cos yaw), right (cos yaw, -sin yaw). */
	*(float *)(p + CMD_FORWARD) = sp >= 0.2f ? -(mx * sinf(yaw) + my * cosf(yaw)) / sp : 0.0f;
	*(float *)(p + CMD_SIDE) = sp >= 0.2f ? -(mx * cosf(yaw) - my * sinf(yaw)) / sp : 0.0f;
}

/* Roam region centroids (or chase the host) along a planned region path: turn toward the edge into the
 * next region, walk through it; when stuck jump, then strafe, then give the goal up. */
static void steer(int id, uint8_t *p, uint8_t *pup, unsigned n)
{
	bot_nav_t *nv = &g_nav[id];
	uint8_t *host = *(uint8_t **)(t2b_player(0) + PL_PUPPET);
	float *pos = (float *)(pup + ACT_ORIGIN), target[3], chase[3], dist, turn;
	uint8_t *mc = *(uint8_t **)(pup + ACT_MOVEMENT);
	uint32_t clip = mc ? *(uint32_t *)(mc + MOVE_CLIP) : CF_CHARACTER;
	int cur = t2b_nav_puppet_region(pup);
	char v[8];

	if (g_follow < 0)
		g_follow = GetEnvironmentVariableA("T2B_FOLLOW", v, sizeof v) && v[0] == '1';
	if (cur < 0)
		return;
	/* Put down by a spawn or a teleport rather than walking in: a teleporter region does not send it on. */
	if (nv->prev_region < 0 || dist2d(pos, nv->prev_pos) > 400.0f)
		nv->landed = cur;
	else if (cur != nv->landed)
		nv->landed = nv->landed >= 0 && t2b_nav_same_set(nv->landed, cur) ? cur : -1;
	if (nv->prev_region >= 0 && dist2d(pos, nv->prev_pos) > 400.0f) {
		t2b_nav_teleporter(nv->prev_region, cur, nv->prev_pos);
		t2b_log("bot %d: teleported from region %d (%.0f %.0f %.0f) to (%.0f %.0f %.0f)", id, nv->prev_region,
		        nv->prev_pos[0], nv->prev_pos[1], nv->prev_pos[2], pos[0], pos[1], pos[2]);
		if (nv->have_goal && !replan(nv, cur))
			drop_goal(id, nv, "no route");
	}
	if (nv->prev_region >= 0 && cur != nv->prev_region && t2b_nav_safe(nv->prev_region) && !t2b_nav_safe(cur)) {
		char a[200], b[200];

		t2b_nav_describe(nv->prev_region, a, sizeof a);
		t2b_nav_describe(cur, b, sizeof b);
		t2b_log("bot %d: left the main area at (%.0f %.0f %.0f) %s -> (%.0f %.0f %.0f) %s; path step %d of %d (next %d), %s", id,
		        nv->prev_pos[0], nv->prev_pos[1], nv->prev_pos[2], a, pos[0], pos[1], pos[2], b, nv->path_pos, nv->path_len,
		        nv->have_goal && nv->path_pos + 1 < nv->path_len ? nv->path[nv->path_pos + 1] : -1,
		        t2b_fight_recent(id, n) ? "fighting" : "not fighting");
	}
	memcpy(nv->prev_pos, pos, sizeof nv->prev_pos);
	nv->prev_region = cur;
	/* Chase an enemy that went out of sight to where it was last seen. */
	if (!g_follow && t2b_fight_lost(id, chase) && t2b_monkey() != id) {
		memcpy(nv->goal, chase, sizeof nv->goal);
		if (replan(nv, cur)) {
			nv->have_goal = 1;
			nv->goal_tic = n;
			nv->stuck = 0;
			nv->item_goal = 0;
			nv->hunt = 0;
			nv->chases++;
		}
	}
	if (g_follow) {
		if (!host)
			return;
		memcpy(nv->goal, host + ACT_ORIGIN, sizeof nv->goal);
		if (!nv->have_goal || n % 30 == 0)
			nv->have_goal = replan(nv, cur) > 0;
		if (!nv->have_goal)
			return;
	} else if (t2b_nav_probe(pup, clip)) {
		return;
	} else if (!nv->have_goal) {
		float worth = 0.0f;
		int item = 0, hunt = 0, monkey = t2b_monkey();

		if (!fixed_goal(nv->reached + nv->dropped, nv->goal)) {
			/* Frag Tag scores only at the talisman and on the monkey: hunt before pickups. */
			hunt = monkey >= 0 && hunt_goal(id, nv->goal);
			if (!hunt && monkey != id && n >= nv->item_pause)
				item = t2b_item_goal(id, nv->skip_tic && n - nv->skip_tic < 600 ? nv->skip : NULL, nv->goal, &worth);
			/* No pickups lie in the level (Last Turok Standing): go after the nearest living enemy. */
			if (!hunt && !item)
				hunt = !t2b_item_count() && hunt_goal(id, nv->goal);
			if (!item && !hunt && !random_goal(nv->goal))
				return; /* try another next tic */
		}
		if (!replan(nv, cur)) {
			nv->refused++;
			if (item) {
				memcpy(nv->skip, nv->goal, sizeof nv->skip);
				nv->skip_tic = n;
				if (++nv->item_refusals >= 8) {
					nv->item_refusals = 0;
					nv->item_pause = n + 300;
				}
			}
			return;
		}
		if (item)
			nv->item_refusals = 0;
		nv->item_goal = item;
		nv->hunt = hunt;
		if (item)
			t2b_log("bot %d: item worth %.0f at (%.0f %.0f %.0f)", id, worth, nv->goal[0], nv->goal[1], nv->goal[2]);
		nv->have_goal = 1;
		nv->goal_tic = n;
		nv->stuck = 0;
		t2b_log("bot %d: tic %u at (%.0f %.0f %.0f) region %d: goal (%.0f %.0f %.0f) region %d, %.0f away, %d regions",
		        id, n, pos[0], pos[1], pos[2], cur, nv->goal[0], nv->goal[1], nv->goal[2],
		        nv->path[nv->path_len - 1], dist2d(pos, nv->goal), nv->path_len);
		if (trace())
			trace_route(id, nv);
	}
	/* A roaming bot turns aside for a pickup it now needs badly (hurt: health). */
	if (!g_follow && nv->have_goal && !nv->item_goal && n % 120 == 60 && t2b_skill(id)->detours &&
	    t2b_monkey() != id) {
		float item[3], old[3], worth = 0.0f;

		if (t2b_item_goal(id, nv->skip_tic && n - nv->skip_tic < 600 ? nv->skip : NULL, item, &worth) &&
		    worth >= 100.0f) {
			memcpy(old, nv->goal, sizeof old);
			memcpy(nv->goal, item, sizeof item);
			if (replan(nv, cur)) {
				nv->item_goal = 1;
				nv->hunt = 0;
				nv->goal_tic = n;
				nv->detours++;
				t2b_log("bot %d: detour to item worth %.0f at (%.0f %.0f %.0f), health %.0f", id, worth, item[0],
				        item[1], item[2], *(float *)(pup + ACT_HEALTH));
			} else {
				memcpy(nv->skip, item, sizeof nv->skip);
				nv->skip_tic = n;
				memcpy(nv->goal, old, sizeof old);
				replan(nv, cur);
			}
		}
	}
	if (!g_follow && nv->have_goal && nv->hunt && n % 60 == 0) {
		float to[3], old[3];

		if (hunt_goal(id, to) && dist2d(to, nv->goal) > 256.0f) {
			memcpy(old, nv->goal, sizeof old);
			memcpy(nv->goal, to, sizeof to);
			if (replan(nv, cur))
				nv->goal_tic = n;
			else {
				memcpy(nv->goal, old, sizeof old);
				replan(nv, cur);
			}
		}
	}
	if (dist2d(pos, nv->goal) < (g_follow ? 128.0f : 64.0f) && fabsf(pos[2] - nv->goal[2]) < 96.0f) {
		if (!g_follow) {
			nv->reached++;
			nv->items += nv->item_goal;
			if (nv->item_goal) {
				/* Taken or refused: either way not the next goal. */
				memcpy(nv->skip, nv->goal, sizeof nv->skip);
				nv->skip_tic = n;
			}
			nv->have_goal = 0;
			t2b_log("bot %d: goal reached in %.1f s", id, (n - nv->goal_tic) / 60.0f);
		}
		return;
	}
	for (int k = nv->path_pos; k < nv->path_len && k < nv->path_pos + 32; k++)
		if (nv->path[k] == cur) {
			nv->path_pos = k;
			nv->off_path = 0;
			break;
		}
	/* Drop a goal once the route stops shrinking for 15 s, or after 3 minutes. */
	if (nv->prog_goal_tic != nv->goal_tic) {
		nv->prog_goal_tic = nv->goal_tic;
		nv->prog_tic = n;
		nv->best_left = nv->path_len - nv->path_pos;
	} else if (nv->path[nv->path_pos] == cur && nv->path_len - nv->path_pos < nv->best_left) {
		nv->best_left = nv->path_len - nv->path_pos;
		nv->prog_tic = n;
	}
	if (!g_follow && (n - nv->prog_tic > 15 * 60 || n - nv->goal_tic > 180 * 60)) {
		drop_goal(id, nv, n - nv->prog_tic > 15 * 60 ? "no progress for 15 s" : "180 s");
		return;
	}
	if (nv->path[nv->path_pos] != cur && ++nv->off_path > 30 && !replan(nv, cur)) {
		drop_goal(id, nv, "no route");
		return;
	}
	if (cur != nv->landed && t2b_nav_tele_point(nv->path[nv->path_pos], target)) {
		/* In a teleporter's region: walk to where it fired, not on toward where it sends us. */
	} else if (nv->path_pos + 1 < nv->path_len) {
		/* Aim past wall regions at the next one a player stands on, or at a wall to climb. */
		int k = nv->path_pos + 1;
		float c[3], wn[2];

		/* Never past a wall back to the region the bot stands in: off a pad and back on sets it off. */
		while (k + 1 < nv->path_len && k < nv->path_pos + 6 && t2b_nav_steep(nv->path[k]) && !t2b_nav_climb_wall(nv->path[k], c, wn) &&
		       nv->path[k + 1] != cur)
			k++;
		/* Into a floor neighbour: aim at the edge between, since a thin region's centroid can lie off the way in. */
		if (!t2b_nav_tele_point(nv->path[k], target) &&
		    (k != nv->path_pos + 1 || t2b_nav_steep(nv->path[k]) || !t2b_nav_portal(nv->path[k - 1], nv->path[k], pos, target)))
			t2b_nav_centroid(nv->path[k], target);
		/* Close to that point without having crossed: aim one step on along a level route, never orbit it. */
		if (dist2d(pos, target) < 48.0f && k + 1 < nv->path_len && !t2b_nav_steep(nv->path[k]) &&
		       !t2b_nav_steep(nv->path[k + 1]) && !t2b_nav_tele_point(nv->path[k + 1], c) &&
		       t2b_nav_portal(nv->path[k], nv->path[k + 1], pos, c) && fabsf(c[2] - pos[2]) <= MAX_STEP)
			memcpy(target, c, sizeof target);
	} else {
		memcpy(target, nv->goal, sizeof target);
	}
	if (nv->path_pos + 1 < nv->path_len) {
		float edge[3];

		/* A full jump needs the button held about 15 tics; a tap barely leaves the floor. */
		if (!nv->jump_tics && t2b_nav_jump_edge(nv->path[nv->path_pos], nv->path[nv->path_pos + 1], edge) &&
		    dist2d(pos, edge) < 48.0f)
			nv->jump_tics = 16;
	}
	if (trace() && n % 30 == 0) {
		t2b_log("bot %d: trace (%.0f %.0f %.0f) region %d step %d of %d next %d target (%.0f %.0f %.0f)", id, pos[0], pos[1], pos[2],
		        cur, nv->path_pos, nv->path_len, nv->path_pos + 1 < nv->path_len ? nv->path[nv->path_pos + 1] : -1, target[0],
		        target[1], target[2]);
		t2b_nav_dump(cur);
	}
	swim(id, nv, p, pup, target, n);
	if (nv->jump_tics && --nv->jump_tics)
		*(uint16_t *)(p + CMD_BUTTONS) |= BTN_JUMP;
	if (nv->stuck >= 2 && n % 60 == 0) {
		char a[160], b[160];

		t2b_nav_describe(cur, a, sizeof a);
		t2b_nav_describe(nv->path_pos + 1 < nv->path_len ? nv->path[nv->path_pos + 1] : -1, b, sizeof b);
		t2b_log("bot %d: stuck in %s; next (%.0f %.0f %.0f) in %s", id, a, target[0], target[1], target[2], b);
	}
	dist = dist2d(pos, target);
	/* Region changes only once we are inside the next region: walk through the point. */
	turn = dist < 48.0f ? 0.0f : wrap_pi(atan2f(target[0] - pos[0], target[1] - pos[1]) - *(float *)(pup + ACT_YAW));
	*(float *)(p + CMD_YAW) = clampf(turn, 0.15f);
	*(float *)(p + CMD_FORWARD) = fabsf(turn) < 0.8f ? 1.0f : 0.2f;
	climb(id, nv, p, pup, n);
	if (n % 60 == 0) {
		float h = dist2d(pos, nv->last_pos), dz = pos[2] - nv->last_pos[2];
		float moved = sqrtf(h * h + dz * dz); /* lifts move only in z */

		nv->travelled += moved < 2000.0f ? moved : 0.0f; /* not across a respawn */
		if (dz > 60.0f && dz < 2000.0f) {
			uint8_t *wc = *(uint8_t **)(pup + 0x188);
			char a[200];

			t2b_nav_describe(cur, a, sizeof a);
			t2b_log("bot %d: rose %.0f to (%.0f %.0f %.0f), wc flags %08x, in %s", id, dz, pos[0], pos[1], pos[2],
			        wc ? *(uint32_t *)(wc + 0xd0) : 0, a);
		}
		/* Stuck: under 64 net in 3 s, so rocking in place counts too. */
		{
			float *old = nv->hist[(n / 60) % 3], ox = pos[0] - old[0], oy = pos[1] - old[1], oz = pos[2] - old[2];

			/* A fight holds its ground on purpose. */
			nv->stuck = n >= 180 && sqrtf(ox * ox + oy * oy + oz * oz) < 64.0f && !t2b_fight_recent(id, n) ? nv->stuck + 1 : 0;
			memcpy(old, pos, sizeof nv->hist[0]);
		}
		nv->stuck_secs += nv->stuck ? 1 : 0;
		memcpy(nv->last_pos, pos, sizeof nv->last_pos);
		if (nv->stuck)
			t2b_log("bot %d: stuck at (%.0f %.0f %.0f) for %u s", id, pos[0], pos[1], pos[2], nv->stuck);
		if (!g_follow && nv->stuck >= 6) {
			drop_goal(id, nv, "stuck");
			return;
		}
	}
	if (*(uint16_t *)(pup + PUP_MODE) == PUP_MODE_CLIMB)
		return; /* a jump pushes off the wall; side does nothing */
	if (nv->stuck >= 2 && n % 60 < 4)
		*(uint16_t *)(p + CMD_BUTTONS) |= BTN_JUMP;
	if (nv->stuck >= 4)
		*(float *)(p + CMD_SIDE) = (n / 60) & 1 ? 1.0f : -1.0f;
	ledge_guard(nv, p, pup, cur, n);
	if (trace_tic(cur))
		t2b_log("bot %d: tic %u (%.1f %.1f %.1f) region %d yaw %.3f cmd yaw %.3f fwd %.2f side %.2f buttons %x mode %u", id, n, pos[0], pos[1],
		        pos[2], cur, *(float *)(pup + ACT_YAW), *(float *)(p + CMD_YAW), *(float *)(p + CMD_FORWARD), *(float *)(p + CMD_SIDE),
		        *(uint16_t *)(p + CMD_BUTTONS), *(uint16_t *)(pup + PUP_MODE));
}

static void log_stats(int id, unsigned n)
{
	bot_nav_t *nv = &g_nav[id];

	uint8_t *pup = *(uint8_t **)(t2b_player(id) + PL_PUPPET);
	int cur = pup ? t2b_nav_puppet_region(pup) : -1, reach = cur >= 0 ? t2b_nav_plan(cur, 0, -1, NULL, 0) : 0;

	t2b_log("bot %d: %u s: goals reached %u (items %u of %d, detours %u) dropped %u refused %u, chases %u, stuck %u s, died %u, travelled %.0f; "
	        "region %d reaches %d of %d", id, n / 60, nv->reached, nv->items, t2b_item_count(), nv->detours, nv->dropped, nv->refused, nv->chases, nv->stuck_secs, nv->deaths,
	        nv->travelled, cur, reach, *(int *)T2B_VA(RVA_REGION_COUNT));
	char v[16];
	unsigned shots;
	float damage;

	t2b_fight_stats(id, &shots, &damage);
	t2b_log("bot %d: %u s: %u bursts, %.0f damage within 1 s of one; score %d", id, n / 60, shots, damage,
	        *(int *)(t2b_player(id) + PL_SCORE));
	if (cur >= 0 && reach < 200)
		t2b_nav_explain(cur);
	if (n == 0 && GetEnvironmentVariableA("T2B_EXPLAIN", v, sizeof v))
		t2b_nav_explain(atoi(v));
}

static int on_route(const bot_nav_t *nv, int region)
{
	for (int k = nv->path_pos > 0 ? nv->path_pos - 1 : 0; k < nv->path_len && k <= nv->path_pos + 2; k++)
		if (nv->path[k] == region)
			return 1;
	return 0;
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
		if (g_nav[id].prev_region >= 0) {
			char a[200];
			float *o = (float *)(pup + ACT_ORIGIN);

			bot_nav_t *nv = &g_nav[id];

			nv->deaths++;
			/* Falls and traps carry no flag: avoid where this route went wrong. Dying on the route
			 * itself, or in a fight, is no fall. */
			if (nv->have_goal && nv->path_len && !t2b_fight_recent(id, n) && !on_route(nv, t2b_nav_puppet_region(pup))) {
				t2b_nav_deadly(nv->path[nv->path_pos]);
				if (nv->path_pos + 1 < nv->path_len)
					t2b_nav_deadly(nv->path[nv->path_pos + 1]);
			}
			t2b_nav_describe(t2b_nav_puppet_region(pup), a, sizeof a);
			t2b_log("bot %d: died at (%.0f %.0f %.0f) in %s, last on route region %d%s", id, o[0], o[1], o[2], a,
			        g_nav[id].path_len ? g_nav[id].path[g_nav[id].path_pos] : -1,
			        t2b_fight_recent(id, n) ? ", in a fight" : "");
		}
		/* Respawn takes a fresh press. */
		*(uint16_t *)(p + CMD_BUTTONS) = (n % 20) < 5 ? BTN_ATTACK : 0;
		g_nav[id].have_goal = 0;
		g_nav[id].prev_region = -1;
		t2b_fight_reset(id);
		return;
	}
	steer(id, p, pup, n);
	t2b_fight(id, p, pup, n);
	t2b_fight_weapon(id, p, n);
}

/* Runs after the engine copied the local commands into the players, before the world tic. */
static void pre_world_hook(void *a, void *b, void *c, void *d)
{
	g_orig_pre_world(a, b, c, d);
	t2b_monsters_scan();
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

/* The lobby, the chat line and the scoreboard take a local slot's name from here. */
static void *user_name(int k, void *svc, void *out, int slot, void *x)
{
	void *r = g_orig_user_name[k](svc, out, slot, x);
	char n[16];

	if (slot > 0 && slot < MAX_LOCALPLAYERS && (g_bot_slots >> slot & 1)) {
		_snprintf_s(n, sizeof n, _TRUNCATE, "bot-%d", slot);
		((void *(*)(void *, const char *))T2B_VA(RVA_STR_ASSIGN))(r, n);
	}
	return r;
}

static void *user_name_steam(void *svc, void *out, int slot, void *x)
{
	return user_name(0, svc, out, slot, x);
}

static void *user_name_playfab(void *svc, void *out, int slot, void *x)
{
	return user_name(1, svc, out, slot, x);
}

int t2b_bots_init(void)
{
	srand(GetTickCount());
	return t2b_hook_call(SITE_PRE_WORLD, RVA_PRE_WORLD, (void *)pre_world_hook,
	                     (void **)&g_orig_pre_world) &&
	       t2b_hook_vtable(RVA_VT_TUROKGAME, VT_TUROKGAME_IS_LOCAL_ID, (void *)is_local_id_hook,
	                       (void **)&g_orig_is_local_id) &&
	       t2b_hook_vtable(RVA_VT_SIGNIN_STEAM, VT_SIGNIN_USER_NAME, (void *)user_name_steam,
	                       (void **)&g_orig_user_name[0]) &&
	       t2b_hook_vtable(RVA_VT_SIGNIN_PLAYFAB, VT_SIGNIN_USER_NAME, (void *)user_name_playfab,
	                       (void **)&g_orig_user_name[1]);
}

/* Network hosts: the LAN driver fires no join for a mid-match local player, so do what the local driver does.
 * The join takes player id = localnum; it is pointed at a free id instead, since remote joiners take the first free one. */
static void join_local(int slot, int id)
{
	uint8_t *mgr = *(uint8_t **)T2B_VA(RVA_MULTI_MANAGER), *drv, *lp;
	void **sp;
	int n;

	if (!mgr || !(drv = *(uint8_t **)(mgr + MGR_DRIVER)) || *(int *)(mgr + MGR_STATE) != 2 ||
	    *(uintptr_t *)drv == (uintptr_t)T2B_VA(RVA_VT_LOCAL_DRIVER) || (n = *(int *)(drv + DRV_ENTRY_COUNT)) < 1)
		return;
	sp = (*(void ***)(drv + DRV_ENTRIES))[n - 1];
	lp = sp ? *(uint8_t **)sp : NULL;
	if (!lp || !lp[LP_IS_LOCAL] || *(int *)(lp + LP_LOCALNUM) != slot) {
		t2b_log("bot add: no lobby entry for slot %d", slot);
		return;
	}
	*(int *)(lp + LP_LOCALNUM) = id;
	((void (*)(void *, int, void *))T2B_VA(RVA_LOBBY_FIRE))(((void *(*)(void))T2B_VA(RVA_LOBBY_LISTENERS))(), 0, sp);
	*(int *)(lp + LP_LOCALNUM) = slot;
	t2b_log("bot add: fired lobby join for slot %d as player %d", slot, id);
}

/* Tell remote clients about a host-local player, as the host does for a remote joiner. */
static void announce(uint8_t *p, int id)
{
	uint8_t *mgr = *(uint8_t **)T2B_VA(RVA_MULTI_MANAGER), *drv;

	if (!mgr || !(drv = *(uint8_t **)(mgr + MGR_DRIVER)) ||
	    *(uintptr_t *)drv == (uintptr_t)T2B_VA(RVA_VT_LOCAL_DRIVER))
		return;
	((void (*)(void *))T2B_VA(RVA_BROADCAST))(((void *(*)(void *))T2B_VA(RVA_MSG_PLAYER_JOINED))(p));
	t2b_log("bot add: announced player %d to clients", id);
}

int t2b_bot_add(void)
{
	int slot = t2b_count_local_users(), id, first = 1;
	uint8_t *p;
	void *gm;
	char v[8];

	gm = game_mode();
	if (!gm || *(uintptr_t *)gm == (uintptr_t)T2B_VA(RVA_VT_GAMEMODE_SP)) {
		t2b_log("bot add: not in a multiplayer game");
		g_auto = 0;
		return bots_present();
	}
	if (slot < 1 || slot >= MAX_LOCALPLAYERS) {
		t2b_log("bot add: no free local slot (%d in use)", slot);
		return bots_present();
	}
	/* T2B_BOT_FIRST_ID (test hook) starts the free-id search higher, as if remote players held the lower ids. */
	if (GetEnvironmentVariableA("T2B_BOT_FIRST_ID", v, sizeof v))
		first = atoi(v);
	for (id = first < 1 ? 1 : first; id < MAX_PLAYERS && *(uint8_t *)(t2b_player(id) + PL_PRESENT); id++)
		;
	if (id >= MAX_PLAYERS) {
		t2b_log("bot add: no free player id; no more adds");
		g_auto = 0;
		return bots_present();
	}
	p = t2b_player(id);
	g_bot_slots |= 1u << slot;
	t2b_add_local_player();
	if (!*(uint8_t *)(p + PL_PRESENT))
		join_local(slot, id);
	t2b_log("bot add: slot %d player %d present %d state %d puppet %p", slot, id, *(uint8_t *)(p + PL_PRESENT),
	        *(int *)(p + PL_STATE), *(void **)(p + PL_PUPPET));
	if (!*(uint8_t *)(p + PL_PRESENT)) {
		/* PlayFab adds need a PlayFab user per slot; the local driver joins id = slot (Documentation/engine/players.md). */
		t2b_log("bot add: player %d did not join; no more adds", id);
		g_auto = 0;
		return bots_present();
	}
	g_is_bot[id] = 1;
	g_nav[id].prev_region = -1;
	/* Level start gives every id a puppet; only the game mode's join spawns it (state 3). */
	if (*(int *)(p + PL_STATE) != 3) {
		((void (*)(void *, int))VSLOT(gm, GM_PLAYER_JOINED * 8))(gm, id);
		t2b_log("bot add: game mode %p joined %d: state %d puppet %p team %d", gm, id,
		        *(int *)(p + PL_STATE), *(void **)(p + PL_PUPPET), *(int *)(p + PL_TEAM));
	}
	announce(p, id);
	return bots_present();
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
		g_auto = GetEnvironmentVariableA("T2B_BOTS", v, sizeof v) ? atoi(v) : t2b_config_int("bots", "count", 0);
	static int round = -1, monkey = -2;
	void *gm;

	if (in_map && level_tic >= 240 && level_tic <= 1800 && level_tic % 300 == 240)
		t2b_lifts_log();
	if (in_map && (gm = game_mode()) && *(uintptr_t *)gm == (uintptr_t)T2B_VA(RVA_VT_GAMEMODE_LMS) &&
	    *((uint8_t *)gm + GM_LMS_ROUND) != round) {
		round = *((uint8_t *)gm + GM_LMS_ROUND);
		/* A new round moves every living player to a spawn point: no teleporter, no old goal. */
		for (int id = 0; id < MAX_PLAYERS; id++) {
			g_nav[id].prev_region = -1;
			g_nav[id].have_goal = 0;
		}
		t2b_log("last turok standing: round %s at level tic %d", round ? "started" : "over", level_tic);
	}
	if (in_map && t2b_monkey() != monkey) {
		monkey = t2b_monkey();
		/* Becoming or ceasing to be the monkey respawns that player elsewhere. */
		for (int id = 0; id < MAX_PLAYERS; id++) {
			g_nav[id].prev_region = -1;
			g_nav[id].have_goal = 0;
		}
		if (monkey >= 0)
			t2b_log("frag tag: player %d is the monkey at level tic %d", monkey, level_tic);
	}
	if (!in_map || level_tic < 300 || level_tic % 60 || bots_present() >= g_auto)
		return;
	t2b_bot_add();
}
