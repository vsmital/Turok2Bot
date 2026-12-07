#pragma once
/* Build 22373491 RVAs; each is an entry in Documentation/engine/symbols.md. */
#include "t2b.h"

#define RVA_CMD_SYSTEM_PTR 0xb96e08u /* void **: command system */
#define CMDSYS_HEAD 0x10040u
#define CMDSYS_TAIL 0x10048u
#define RVA_CMD_ARGC 0x151790u /* int (void) */
#define RVA_CMD_ARGV 0x151810u /* const char *(void *unused, int i) */
#define RVA_PLATFORM_MUTEX 0xb05fb8u /* object; vtable +0x50 create, +0x58 lock, +0x60 unlock */
#define RVA_CMD_MUTEX_HANDLE 0xc66630u
#define RVA_CMD_EXECUTE_TEXT 0x1525b0u /* void (void *, const char *text, int source, void *, void *filter) */
#define RVA_PLATFORM_APP 0xb05ec0u /* object; vtable +0x160 Print(this, const char *) */

typedef struct t2b_cmd {
	const char *name;
	struct t2b_cmd *next;
	void (*handler)(void);
	uint8_t owned; /* 0: static, never freed by the engine */
	uint8_t pad[7];
} t2b_cmd_t;

/* engine.c */
int t2b_cmd_argc(void);
const char *t2b_cmd_argv(int i);
void t2b_print(const char *fmt, ...);
int t2b_cmd_link(t2b_cmd_t *rec);
void t2b_cmd_execute(const char *text);
