#include "engine.h"

int t2b_cmd_init(void);

/* Until the frame hook exists: wait for the engine's command system, then link ours. */
static DWORD WINAPI late_init(void *arg)
{
	int i;

	(void)arg;
	for (i = 0; i < 600; i++) {
		if (*(void **)T2B_VA(RVA_CMD_SYSTEM_PTR) && *(void **)T2B_VA(RVA_PLATFORM_APP))
			break;
		Sleep(100);
	}
	Sleep(2000);
	t2b_log("command system %p: bot command %s", *(void **)T2B_VA(RVA_CMD_SYSTEM_PTR),
	        t2b_cmd_init() ? "linked" : "NOT linked");
	if (GetEnvironmentVariableA("T2B_SELFTEST", NULL, 0)) {
		t2b_log("selftest: executing \"bot args one two\"");
		t2b_cmd_execute("bot args one two");
		t2b_log("selftest: done");
	}
	return 0;
}

static void attach(HMODULE self)
{
	char sha[65];
	wchar_t exe[MAX_PATH];
	int build;

	t2b_base = (uintptr_t)GetModuleHandleW(NULL);
	t2b_log_open();
	GetModuleFileNameW(NULL, exe, MAX_PATH);
	t2b_log("turok2bot loaded into %ls (pid %lu, base %p, dll %p)", exe, GetCurrentProcessId(),
	        (void *)t2b_base, (void *)self);
	build = t2b_build_detect(sha);
	if (build < 0) {
		t2b_log("unknown build sha256 %s: staying inert", sha);
		return;
	}
	t2b_log("build %s", t2b_builds[build].name);
	CloseHandle(CreateThread(NULL, 0, late_init, NULL, 0, NULL));
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved)
{
	(void)reserved;
	if (reason == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(self);
		attach(self);
	} else if (reason == DLL_PROCESS_DETACH) {
		t2b_log("unloading (process exit: %s)", reserved ? "yes" : "no");
	}
	return TRUE;
}
