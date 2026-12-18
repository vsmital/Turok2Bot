#include "engine.h"
#include <math.h>
#include <string.h>

/* Pickups lying in the level (Documentation/engine/items.md), rescanned twice a second. */

enum { ITEM_WEAPON, ITEM_AMMO, ITEM_HEALTH, ITEM_LIFEFORCE };

typedef struct {
	float pos[3];
	int kind;
	intptr_t what; /* weapon index, ammo def, health amount */
	int mortal; /* health capped at 100 */
} item_t;

#define ITEMS_MAX 256
static item_t g_items[ITEMS_MAX];
static int g_item_count;
static ULONGLONG g_scan_ms;

static int kind_of(uint8_t *obj)
{
	uintptr_t vt = *(uintptr_t *)obj;

	if (vt == (uintptr_t)T2B_VA(RVA_VT_WEAPON_PICKUP))
		return ITEM_WEAPON;
	if (vt == (uintptr_t)T2B_VA(RVA_VT_AMMO_PICKUP))
		return ITEM_AMMO;
	if (vt == (uintptr_t)T2B_VA(RVA_VT_HEALTH_PICKUP))
		return ITEM_HEALTH;
	if (vt == (uintptr_t)T2B_VA(RVA_VT_LIFEFORCE_PICKUP))
		return ITEM_LIFEFORCE;
	return -1;
}

static void scan(void)
{
	uint8_t *head = T2B_VA(RVA_OBJECT_LIST), *node;
	int n = 0;

	__try {
		for (node = *(uint8_t **)head; node && node != head && n < ITEMS_MAX; node = *(uint8_t **)node) {
			uint8_t *obj = *(uint8_t **)(node + 0x10);
			int kind;

			if (!obj || obj[OBJ_REMOVED] || (kind = kind_of(obj)) < 0)
				continue;
			memcpy(g_items[n].pos, obj + ACT_ORIGIN, 12);
			g_items[n].kind = kind;
			g_items[n].what = kind == ITEM_AMMO ? *(intptr_t *)(obj + PICKUP_ARG) : *(int *)(obj + PICKUP_ARG);
			g_items[n].mortal = kind == ITEM_HEALTH && (obj[PICKUP_ARG + 4] || !g_items[n].what);
			n++;
		}
	} __except (1) {
	}
	g_item_count = n;
}

static int weapon_rank(int idx)
{
	static const int best[] = {16, 26, 10, 25, 28, 13, 32, 9, 8, 11, 31, 19, 15, 29, 5, 3, 4, 6, 7, 27, 2, 20, -1};

	for (int k = 0; best[k] >= 0; k++)
		if (best[k] == idx)
			return k;
	return -1;
}

static uint8_t *weapon_entry(uint8_t *p, int i)
{
	uint8_t *entries = *(uint8_t **)(p + PL_WEAPONS);

	return entries && i >= 0 && i < *(int *)(p + PL_WEAPON_COUNT) ? entries + (size_t)i * WEAPON_ENTRY_SIZE : NULL;
}

/* What a pickup is worth to this player now; 0 when the engine would refuse it or it is useless. */
static float value(uint8_t *p, uint8_t *pup, const item_t *it)
{
	float health = *(float *)(pup + ACT_HEALTH);

	switch (it->kind) {
	case ITEM_HEALTH: {
		float cap = it->mortal ? 100.0f : 250.0f;

		return health < cap ? (health < 50.0f ? 150.0f : 0.0f) + (cap - health) * 0.8f : 0.0f;
	}
	case ITEM_WEAPON: {
		uint8_t *w = weapon_entry(p, (int)it->what);
		int rank = weapon_rank((int)it->what);

		if (!w || rank < 0)
			return 0.0f;
		return w[WENT_OWNED] ? 0.0f : 120.0f - 4.0f * rank;
	}
	case ITEM_AMMO: {
		/* Only ammo for a weapon it owns. */
		for (int i = 0; i < *(int *)(p + PL_WEAPON_COUNT); i++) {
			uint8_t *w = weapon_entry(p, i), *a = w ? *(uint8_t **)(w + WENT_AMMO) : NULL, *def;

			if (!a || !w[WENT_OWNED] || (intptr_t)(def = *(uint8_t **)(a + AMMO_DEF)) != it->what || !def)
				continue;
			return *(int *)a < *(int *)def ? (*(int *)a * 2 < *(int *)def ? 40.0f : 10.0f) : 0.0f;
		}
		return 0.0f;
	}
	default:
		return 5.0f;
	}
}

/* The pickup worth most per distance, skipping one near `skip`; 0 when nothing is worth taking. */
int t2b_item_goal(int id, const float *skip, float out[3], float *worth)
{
	uint8_t *p = t2b_player(id), *pup = *(uint8_t **)(p + PL_PUPPET);
	float *pos, best = 0.0f;
	int found = 0;

	if (!pup)
		return 0;
	if (GetTickCount64() - g_scan_ms >= 500) {
		scan();
		g_scan_ms = GetTickCount64();
	}
	pos = (float *)(pup + ACT_ORIGIN);
	for (int k = 0; k < g_item_count; k++) {
		const item_t *it = &g_items[k];
		float dx = it->pos[0] - pos[0], dy = it->pos[1] - pos[1], dz = it->pos[2] - pos[2];
		float v = value(p, pup, it), score;

		if (v <= 0.0f)
			continue;
		if (skip && fabsf(it->pos[0] - skip[0]) < 32.0f && fabsf(it->pos[1] - skip[1]) < 32.0f)
			continue;
		score = v / (1.0f + sqrtf(dx * dx + dy * dy + dz * dz) / 500.0f);
		if (score > best) {
			best = score;
			memcpy(out, it->pos, 12);
			*worth = v;
			found = 1;
		}
	}
	return found;
}

int t2b_item_count(void)
{
	return g_item_count;
}
