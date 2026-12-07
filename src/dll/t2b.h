#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

/* log.c: %LOCALAPPDATA%\turok2bot\turok2bot.log */
void t2b_log_open(void);
void t2b_log(const char *fmt, ...);

/* build.c: index into t2b_builds, or -1 for a build we do not know. */
typedef struct {
	const char *sha256;
	const char *name;
} t2b_build_t;
extern const t2b_build_t t2b_builds[];
int t2b_build_detect(char sha_hex[65]);

/* hook.c */
extern uintptr_t t2b_base;
#define T2B_VA(rva) ((void *)(t2b_base + (rva)))
int t2b_hook_vtable(uint32_t vtable_rva, int slot, void *fn, void **orig);
int t2b_hook_call(uint32_t site_rva, uint32_t expect_rva, void *fn, void **orig);
