#include "engine.h"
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

/* Current weapon's state byte and primary ammo, from the fire handler 0x37a930; -1 if none. */
static void weapon_state(uint8_t *p, int *state, int *ammo)
{
	int cur = *(int *)(p + 0x1b0), n = *(int *)(p + 0x1a4);
	uint8_t *arr = *(uint8_t **)(p + 0x198), *w;
	int *a;

	*state = *ammo = -1;
	if (!arr || cur < 0 || cur >= n)
		return;
	w = *(uint8_t **)(arr + (size_t)cur * 0x20);
	a = *(int **)(arr + (size_t)cur * 0x20 + 0x10);
	if (w)
		*state = w[0x270];
	if (a)
		*ammo = *a;
}

static void log_weapon(int id)
{
	static int last[MAX_PLAYERS][3], logged;
	int st, am, cur = *(int *)(t2b_player(id) + 0x1b0);

	weapon_state(t2b_player(id), &st, &am);
	if (logged < 80 && (st != last[id][0] || am != last[id][1] || cur != last[id][2])) {
		logged++;
		t2b_log("player %d: tic %u weapon %d state %d ammo %d buttons %04x", id, g_tics[1], cur, st,
		        am, *(uint16_t *)(t2b_player(id) + CMD_BUTTONS));
	}
	last[id][0] = st;
	last[id][1] = am;
	last[id][2] = cur;
}

/* The world tic reads each player's command from its first 0x88 bytes. */
static void write_cmd(int id)
{
	uint8_t *p = t2b_player(id);
	unsigned n = g_tics[id]++;

	memset(p, 0, LOCAL_CMD_SIZE);
	*(float *)(p + CMD_FORWARD) = 1.0f;
	*(float *)(p + CMD_YAW) = 0.01f;
	*(uint16_t *)(p + CMD_BUTTONS) = (n % 120) < 10 ? BTN_ATTACK : 0;
	if (n % 600 == 0) {
		uint8_t *pup = *(uint8_t **)(p + PL_PUPPET);
		if (pup) {
			uint8_t *host = *(uint8_t **)(t2b_player(0) + PL_PUPPET);

			t2b_log("bot %d: tic %u at (%.0f %.0f %.0f) yaw %.2f health %.0f", id, n,
			        *(float *)(pup + ACT_ORIGIN), *(float *)(pup + ACT_ORIGIN + 4),
			        *(float *)(pup + ACT_ORIGIN + 8), *(float *)(pup + ACT_YAW),
			        *(float *)(pup + ACT_HEALTH));
			t2b_log("  bot owner %p (player %p) flags %08x move %u; host owner %p flags %08x move %u",
			        *(void **)(pup + 0x228), p, *(uint32_t *)(pup + 0x230),
			        *(uint16_t *)(pup + 0x3a0), host ? *(void **)(host + 0x228) : NULL,
			        host ? *(uint32_t *)(host + 0x230) : 0, host ? *(uint16_t *)(host + 0x3a0) : 0);
		} else
			t2b_log("bot %d: tic %u, no puppet (state %d)", id, n, *(int *)(p + PL_STATE));
	}
}

/* Runs after the engine copied the local commands into the players, before the world tic. */
static void pre_world_hook(void *a, void *b, void *c, void *d)
{
	g_orig_pre_world(a, b, c, d);
	for (int id = 0; id < MAX_PLAYERS; id++)
		if (g_is_bot[id] && *(uint8_t *)(t2b_player(id) + PL_PRESENT)) {
			log_weapon(0);
			log_weapon(id);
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
