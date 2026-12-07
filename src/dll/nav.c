#include "engine.h"
#include <malloc.h>
#include <stdio.h>
#include <string.h>

typedef void (*pf_fn)(void *);
typedef char (*pf_find_fn)(void *, void *, const float *, void *, uint32_t);
typedef void *(*find_region_fn)(void *, void *, const float *);

static void *find_region(const float pos[3])
{
	void *world = T2B_VA(RVA_WORLD);

	return ((find_region_fn)VSLOT(world, WORLD_FIND_REGION * 8))(world, NULL, pos);
}

static int region_index(const void *r)
{
	uintptr_t base = *(uintptr_t *)T2B_VA(RVA_REGIONS);

	return r ? (int)(((uintptr_t)r - base) / REGION_SIZE) : -1;
}

int t2b_nav_region(const float pos[3])
{
	return region_index(find_region(pos));
}

static int g_last_next = -1;
static int g_climb[2] = {-1, -1}; /* last route's first floor-to-floor rise of more than a step */
static int g_blocked; /* last route crosses a step a bot gave up on */
static int g_dump, g_dumped; /* T2B_NAV_DUMP=1: log the first routes searched */

/* Steps bots gave up on, per level: {from, to} region indices. */
#define MAX_BLOCKED 64
static int g_block[MAX_BLOCKED][2], g_nblock;
static uintptr_t g_block_level; /* region array the list belongs to */

int t2b_nav_last_next(void)
{
	return g_last_next;
}

int t2b_nav_last_blocked(void)
{
	return g_blocked;
}

static uint32_t region_flags(const uint8_t *r)
{
	const uint8_t *set = *(uint8_t *const *)(r + 0x18);

	return *(const uint16_t *)(r + 0x20) | (set ? *(const uint32_t *)set : 0);
}

static float centre_z(const uint8_t *r)
{
	return ((*(float *const *)(r + 0x28))[2] + (*(float *const *)(r + 0x30))[2] + (*(float *const *)(r + 0x38))[2]) /
	       3.0f;
}

static int is_blocked(int from, int to)
{
	for (int i = 0; i < g_nblock; i++)
		if (g_block[i][0] == from && g_block[i][1] == to)
			return 1;
	return 0;
}

/* Block the step the last route rises at; returns 0 when it had none. */
int t2b_nav_block_last(void)
{
	if (g_climb[0] < 0 || g_nblock >= MAX_BLOCKED || is_blocked(g_climb[0], g_climb[1]))
		return 0;
	g_block[g_nblock][0] = g_climb[0];
	g_block[g_nblock][1] = g_climb[1];
	g_nblock++;
	t2b_log("nav: step region %d -> %d blocked (%d blocked)", g_climb[0], g_climb[1], g_nblock);
	return 1;
}

/* The search never compares floor heights, so a route can climb a wall it cannot (ai.md, Crossing
 * test), and lift shafts look the same. Walk the route start to goal: note its first rise of more
 * than a step between floor regions, and whether it crosses a step a bot gave up on. */
static void check_route(const uint8_t *pf)
{
	const uint8_t *link = *(uint8_t *const *)(pf + PF_START_LINK), *prev = NULL;
	uintptr_t level = *(uintptr_t *)T2B_VA(RVA_REGIONS);

	if (g_dump == 0) {
		char v[4];

		g_dump = GetEnvironmentVariableA("T2B_NAV_DUMP", v, sizeof v) && v[0] == '1' ? 1 : -1;
	}
	if (level != g_block_level) {
		g_block_level = level;
		g_nblock = 0;
	}
	g_climb[0] = g_climb[1] = -1;
	g_blocked = 0;
	for (int i = 0; link && i < 200; i++, link = *(uint8_t *const *)(link + 8)) {
		const uint8_t *r = *(uint8_t *const *)link;
		int a, b;

		if (g_dump > 0 && g_dumped < 6 && r)
			t2b_log("  link %d: region %d flags %08x z %.0f depth %d cost %.0f", i, region_index(r),
			        region_flags(r), centre_z(r), *(const int *)(link + 0x10), *(const float *)(link + 0x14));
		if (!r || region_flags(r) & REGION_WALL)
			continue;
		if (prev && centre_z(r) - centre_z(prev) > MAX_STEP) {
			a = region_index(prev);
			b = region_index(r);
			if (g_climb[0] < 0) {
				g_climb[0] = a;
				g_climb[1] = b;
			}
			g_blocked |= is_blocked(a, b);
		}
		prev = r;
	}
	if (g_dump > 0 && g_dumped < 6)
		t2b_log("  route %d: first rise %d -> %d, blocked %d", g_dumped++, g_climb[0], g_climb[1], g_blocked);
}

/* One region for the log: index, region flags, set flags, centroid. */
void t2b_nav_describe(int idx, char *buf, size_t n)
{
	uint8_t *regions = *(uint8_t **)T2B_VA(RVA_REGIONS), *r, *set;
	float *v[3], c[3];

	if (idx < 0 || !regions || idx >= *(int *)T2B_VA(RVA_REGION_COUNT)) {
		_snprintf_s(buf, n, _TRUNCATE, "region %d", idx);
		return;
	}
	r = regions + (size_t)idx * REGION_SIZE;
	set = *(uint8_t **)(r + 0x18);
	for (int i = 0; i < 3; i++)
		v[i] = *(float **)(r + 0x28 + 8 * i);
	for (int k = 0; k < 3; k++)
		c[k] = (v[0][k] + v[1][k] + v[2][k]) / 3.0f;
	_snprintf_s(buf, n, _TRUNCATE, "region %d flags %04x set %08x z %.0f/%.0f/%.0f centre (%.0f %.0f %.0f)",
	            idx, *(uint16_t *)(r + 0x20), set ? *(uint32_t *)set : 0, v[0][2], v[1][2], v[2][2], c[0],
	            c[1], c[2]);
}

/* One search with a pathfinder of our own; out gets the next point toward goal. */
int t2b_nav_find(uint8_t *puppet, const float goal[3], uint32_t clip, float out[3], int *from, int *to)
{
	uint8_t *pf = _aligned_malloc(PF_SIZE, 16);
	uint8_t *wc = *(uint8_t **)(puppet + 0x188);
	void *goal_region;
	int ok = 0;

	if (!pf)
		return 0;
	memset(pf, 0, PF_SIZE);
	*from = wc ? region_index(*(void **)(wc + 0x68)) : -1;
	__try {
		goal_region = find_region(goal);
		*to = region_index(goal_region);
		((pf_fn)T2B_VA(RVA_PF_CTOR))(pf);
		ok = ((pf_find_fn)T2B_VA(RVA_PF_FIND))(pf, puppet, goal, goal_region, clip) != 0;
		if (ok) {
			memcpy(out, pf + PF_RESULT, 3 * sizeof(float));
			g_last_next = region_index(*(void **)(pf + PF_RESULT_REGION));
			check_route(pf);
		}
		((pf_fn)T2B_VA(RVA_PF_DTOR))(pf);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		t2b_log("nav: fault %08lx in a path search", GetExceptionCode());
		ok = -1;
	}
	_aligned_free(pf);
	return ok;
}

/* bot route: the first bot's route to the host, with both candidate clip flags. */
void t2b_nav_route_cmd(void)
{
	uint8_t *host = *(uint8_t **)(t2b_player(0) + PL_PUPPET);

	for (int id = 1; id < MAX_PLAYERS; id++) {
		uint8_t *p = t2b_player(id), *pup = *(uint8_t **)(p + PL_PUPPET), *mc;
		uint32_t clips[2];

		if (!*(uint8_t *)(p + PL_PRESENT) || !pup || !host || *(int *)(p + PL_STATE) != 3)
			continue;
		mc = *(uint8_t **)(pup + ACT_MOVEMENT);
		clips[0] = mc ? *(uint32_t *)(mc + MOVE_CLIP) : 0;
		clips[1] = CF_CHARACTER;
		for (int i = 0; i < 2; i++) {
			float out[3] = {0};
			int from = -1, to = -1;
			int ok = t2b_nav_find(pup, (float *)(host + ACT_ORIGIN), clips[i], out, &from, &to);

			t2b_print("bot %d clip %08x: region %d -> %d: %s (%.0f %.0f %.0f)", id, clips[i], from,
			          to, ok > 0 ? "next" : ok < 0 ? "FAULT" : "no route", out[0], out[1], out[2]);
			t2b_log("route: bot %d at (%.0f %.0f %.0f) clip %08x region %d -> %d ok %d next (%.0f %.0f %.0f)",
			        id, *(float *)(pup + ACT_ORIGIN), *(float *)(pup + ACT_ORIGIN + 4),
			        *(float *)(pup + ACT_ORIGIN + 8), clips[i], from, to, ok, out[0], out[1], out[2]);
		}
		return;
	}
	t2b_print("bot route: no spawned bot");
}
