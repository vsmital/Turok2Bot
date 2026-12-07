#include "engine.h"
#include <math.h>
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
	float target[3]; /* next route point */
	int have_target;
	float last_pos[3]; /* for the stuck check */
	unsigned stuck_since;
} bot_nav_t;

static bot_nav_t g_nav[MAX_PLAYERS];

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

/* Follow the host: re-route every 15 tics, turn toward the next point, walk, jump when stuck. */
static void steer(int id, uint8_t *p, uint8_t *pup, unsigned n)
{
	bot_nav_t *nv = &g_nav[id];
	uint8_t *host = *(uint8_t **)(t2b_player(0) + PL_PUPPET);
	float *pos = (float *)(pup + ACT_ORIGIN), dx, dy, dist, turn;
	uint8_t *mc = *(uint8_t **)(pup + ACT_MOVEMENT);

	if (!host)
		return;
	if (n % 15 == 0) {
		int from, to;
		float next[3];
		uint32_t clip = mc ? *(uint32_t *)(mc + MOVE_CLIP) : CF_CHARACTER;

		nv->have_target = t2b_nav_find(pup, (float *)(host + ACT_ORIGIN), clip, next, &from, &to) > 0;
		if (nv->have_target)
			memcpy(nv->target, next, sizeof next);
		if (n % 300 == 0)
			t2b_log("bot %d: tic %u at (%.0f %.0f %.0f) region %d -> %d %s (%.0f %.0f %.0f)", id, n,
			        pos[0], pos[1], pos[2], from, to, nv->have_target ? "next" : "no route", next[0],
			        next[1], next[2]);
	}
	if (!nv->have_target)
		return;
	dx = ((float *)(host + ACT_ORIGIN))[0] - pos[0];
	dy = ((float *)(host + ACT_ORIGIN))[1] - pos[1];
	if (dx * dx + dy * dy < 128.0f * 128.0f)
		return;
	dx = nv->target[0] - pos[0];
	dy = nv->target[1] - pos[1];
	dist = sqrtf(dx * dx + dy * dy);
	/* The search moves on only once we are in the next region: walk through the point. */
	turn = dist < 48.0f ? 0.0f : wrap_pi(atan2f(dx, dy) - *(float *)(pup + ACT_YAW));
	*(float *)(p + CMD_YAW) = clampf(turn, 0.15f);
	*(float *)(p + CMD_FORWARD) = fabsf(turn) < 0.8f ? 1.0f : 0.2f;
	if (n % 60 == 0) {
		float mx = pos[0] - nv->last_pos[0], my = pos[1] - nv->last_pos[1];

		nv->stuck_since = mx * mx + my * my < 32.0f * 32.0f ? nv->stuck_since + 1 : 0;
		memcpy(nv->last_pos, pos, sizeof nv->last_pos);
		if (nv->stuck_since)
			t2b_log("bot %d: stuck at (%.0f %.0f %.0f) for %u s", id, pos[0], pos[1], pos[2],
			        nv->stuck_since);
	}
	if (nv->stuck_since && n % 60 < 4)
		*(uint16_t *)(p + CMD_BUTTONS) |= BTN_JUMP;
}

/* The world tic reads each player's command from its first 0x88 bytes. */
static void write_cmd(int id)
{
	uint8_t *p = t2b_player(id), *pup = *(uint8_t **)(p + PL_PUPPET);
	unsigned n = g_tics[id]++;

	memset(p, 0, LOCAL_CMD_SIZE);
	if (pup && *(int *)(p + PL_STATE) == 3)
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
	if (!in_map || g_added >= g_auto || level_tic < 300 || level_tic % 60)
		return;
	t2b_bot_add();
}
