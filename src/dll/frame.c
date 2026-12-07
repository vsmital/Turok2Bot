#include "engine.h"
#include <stdlib.h>

int t2b_cmd_init(void);

typedef void (*tick_fn)(void *game);
static tick_fn g_orig_tick;
static unsigned long long g_tics;
static int g_in_map = -1;
/* Test hook: T2B_EXEC runs one console command at tic T2B_EXEC_TIC (default 300). */
static char g_exec[256];
static unsigned long long g_exec_tic = 300;

static DWORD window_thread(void)
{
	HWND w = NULL;
	DWORD pid, tid;

	while ((w = FindWindowExW(NULL, w, NULL, NULL)) != NULL) {
		tid = GetWindowThreadProcessId(w, &pid);
		if (pid == GetCurrentProcessId() && IsWindowVisible(w))
			return tid;
	}
	return 0;
}

static void first_tic(void)
{
	t2b_log("first tic on thread %lu (game window thread %lu)", GetCurrentThreadId(),
	        window_thread());
	t2b_log("bot command %s", t2b_cmd_init() ? "linked" : "NOT linked");
	if (GetEnvironmentVariableA("T2B_SELFTEST", NULL, 0)) {
		t2b_cmd_execute("bot args one two");
		t2b_log("selftest: bot dispatched");
	}
}

static void tick_hook(void *game)
{
	void *loop;
	int in_map;

	g_orig_tick(game);
	if (g_tics++ == 0)
		first_tic();
	if (g_tics == g_exec_tic && g_exec[0]) {
		t2b_log("tic %llu: T2B_EXEC \"%s\"", g_tics, g_exec);
		t2b_cmd_execute(g_exec);
	}
	loop = *(void **)((uint8_t *)game + GAME_CUR_LOOP);
	in_map = loop && *(uintptr_t *)loop == (uintptr_t)T2B_VA(RVA_VT_PLAYLOOP);
	if (in_map != g_in_map) {
		t2b_log("tic %llu: %s", g_tics, in_map ? "entered a map" : "not in a map");
		g_in_map = in_map;
	}
	t2b_bots_tic(in_map, in_map ? *(int *)((uint8_t *)loop + 8) : 0);
	if (in_map && g_tics % 600 == 0)
		t2b_log("tic %llu: level tic %d", g_tics, *(int *)((uint8_t *)loop + 8));
}

int t2b_frame_init(void)
{
	char tic[32];

	GetEnvironmentVariableA("T2B_EXEC", g_exec, sizeof g_exec);
	if (GetEnvironmentVariableA("T2B_EXEC_TIC", tic, sizeof tic))
		g_exec_tic = strtoull(tic, NULL, 10);
	return t2b_hook_vtable(RVA_VT_TUROKGAME, VT_TUROKGAME_TICK, (void *)tick_hook,
	                       (void **)&g_orig_tick);
}
