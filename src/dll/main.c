#include "engine.h"

int t2b_frame_init(void);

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
	t2b_log("frame hook %s", t2b_frame_init() ? "installed" : "FAILED");
	t2b_log("input hook %s", t2b_bots_init() ? "installed" : "FAILED");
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
