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
