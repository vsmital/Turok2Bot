#include "engine.h"
#include <malloc.h>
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
		if (ok)
			memcpy(out, pf + PF_RESULT, 3 * sizeof(float));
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
