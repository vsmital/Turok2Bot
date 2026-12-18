#include "engine.h"
#include <stdio.h>

/* Lifts: actors whose platform slot holds a kexPlatformComponent (Documentation/engine/ai.md, Lifts). */

typedef uint8_t *(*class_info_fn)(void *);

static int is_actor(uint8_t *obj)
{
	uint32_t actor_id = *(uint32_t *)T2B_VA(RVA_CLASS_ACTOR + CLASS_ID);
	uint8_t *ci = ((class_info_fn)VSLOT(obj, 0))(obj);

	for (int i = 0; ci && i < 16; i++, ci = *(uint8_t **)(ci + CLASS_PARENT))
		if (*(uint32_t *)(ci + CLASS_ID) == actor_id)
			return 1;
	return 0;
}

static uint8_t *platform_of(uint8_t *obj)
{
	uint8_t *pc;

	if (!is_actor(obj))
		return NULL;
	pc = *(uint8_t **)(obj + ACT_PLATFORM);
	return pc && *(uintptr_t *)pc == (uintptr_t)T2B_VA(RVA_VT_PLATFORM) ? pc : NULL;
}

static int region_of(uint8_t *actor)
{
	uint8_t *wc = *(uint8_t **)(actor + 0x188), *r;
	uintptr_t base = *(uintptr_t *)T2B_VA(RVA_REGIONS);

	if (!wc || !(r = *(uint8_t **)(wc + 0x68)))
		return -1;
	return (int)(((uintptr_t)r - base) / REGION_SIZE);
}

static void describe(uint8_t *actor, uint8_t *pc, char *buf, size_t n)
{
	uint8_t *ms = *(uint8_t **)(actor + ACT_MODESTATE);
	float *o = (float *)(actor + ACT_ORIGIN), *base = (float *)(pc + PLAT_BASE);

	_snprintf_s(buf, n, _TRUNCATE,
	            "lift id %d at (%.0f %.0f %.0f) region %d type %d vert %.0f horiz %.0f flags %04x move %.1f "
	            "delays %.1f/%.1f mode %d progress %.2f base z %.0f",
	            *(int *)(actor + 0x64), o[0], o[1], o[2], region_of(actor), *(int *)(pc + PLAT_TYPE),
	            *(float *)(pc + PLAT_VERT), *(float *)(pc + PLAT_HORIZ), *(uint32_t *)(pc + PLAT_FLAGS),
	            *(float *)(pc + PLAT_MOVETIME), *(float *)(pc + PLAT_TRIGDELAY),
	            *(float *)(pc + PLAT_RETURNDELAY), ms ? *(int *)(ms + MS_MODE) : -1,
	            *(float *)(pc + PLAT_PROGRESS), base[2]);
}

/* Calls fn for every lift; returns how many there are. */
int t2b_lifts_each(void (*fn)(uint8_t *actor, uint8_t *pc, void *ctx), void *ctx)
{
	uint8_t *head = T2B_VA(RVA_OBJECT_LIST), *node;
	int count = 0, objects = 0, actors = 0, slots = 0;

	__try {
		for (node = *(uint8_t **)head; node && node != head; node = *(uint8_t **)node) {
			uint8_t *obj = *(uint8_t **)(node + 0x10), *pc;

			objects++;
			if (obj && is_actor(obj)) {
				actors++;
				if (*(uint8_t **)(obj + ACT_PLATFORM)) {
					slots++;
					if (slots <= 3)
						t2b_log("lifts: actor id %d platform slot vtable %p (expected %p)", *(int *)(obj + 0x64),
						        (void *)**(uintptr_t **)(obj + ACT_PLATFORM), T2B_VA(RVA_VT_PLATFORM));
				}
			}
			if (obj && (pc = platform_of(obj)) != NULL) {
				count++;
				if (fn)
					fn(obj, pc, ctx);
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		t2b_log("lifts: fault %08lx walking the object list", GetExceptionCode());
	}
	t2b_log("lifts: %d objects, %d actors, %d with a platform slot", objects, actors, slots);
	return count;
}

static void print_one(uint8_t *actor, uint8_t *pc, void *ctx)
{
	char buf[256];

	describe(actor, pc, buf, sizeof buf);
	if (ctx)
		t2b_print("%s", buf);
	t2b_log("%s", buf);
}

void t2b_lifts_cmd(void)
{
	t2b_print("%d lifts", t2b_lifts_each(print_one, (void *)1));
}

void t2b_lifts_log(void)
{
	t2b_log("%d lifts", t2b_lifts_each(print_one, NULL));
}
