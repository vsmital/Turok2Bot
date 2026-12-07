#include "t2b.h"

uintptr_t t2b_base;

/* Swap one slot of a vtable in .rdata; every object of the class then calls fn. */
int t2b_hook_vtable(uint32_t vtable_rva, int slot, void *fn, void **orig)
{
	void **p = (void **)T2B_VA(vtable_rva) + slot;
	DWORD old;

	if (!VirtualProtect(p, sizeof *p, PAGE_READWRITE, &old))
		return 0;
	*orig = *p;
	InterlockedExchangePointer(p, fn);
	VirtualProtect(p, sizeof *p, old, &old);
	return 1;
}

/* A 14-byte absolute jump to fn, placed within rel32 reach of the image. */
static void *near_stub(void *fn)
{
	static uint8_t *page, *next;
	uint8_t *p;
	uintptr_t a;

	if (!page) {
		for (a = (t2b_base & ~(uintptr_t)0xffff) - 0x10000; a > t2b_base - 0x70000000; a -= 0x10000) {
			page = VirtualAlloc((void *)a, 0x1000, MEM_RESERVE | MEM_COMMIT,
			                    PAGE_EXECUTE_READWRITE);
			if (page)
				break;
		}
		if (!page)
			return NULL;
		next = page;
	}
	if (next + 16 > page + 0x1000)
		return NULL;
	p = next;
	next += 16;
	p[0] = 0xff; /* jmp [rip+0] */
	p[1] = 0x25;
	*(uint32_t *)(p + 2) = 0;
	*(void **)(p + 6) = fn;
	return p;
}

/* Redirect one `call rel32` site to fn; *orig gets the original target. */
int t2b_hook_call(uint32_t site_rva, uint32_t expect_rva, void *fn, void **orig)
{
	uint8_t *site = T2B_VA(site_rva);
	uint8_t *target, *stub;
	DWORD old;

	if (site[0] != 0xe8)
		return 0;
	target = site + 5 + *(int32_t *)(site + 1);
	if (target != T2B_VA(expect_rva))
		return 0;
	stub = near_stub(fn);
	if (!stub)
		return 0;
	*orig = target;
	if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old))
		return 0;
	InterlockedExchange((volatile LONG *)(site + 1), (LONG)(stub - (site + 5)));
	VirtualProtect(site, 5, old, &old);
	FlushInstructionCache(GetCurrentProcess(), site, 5);
	return 1;
}
