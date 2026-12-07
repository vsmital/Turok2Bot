#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#define DEFAULT_GAME L"E:\\SteamLibrary\\steamapps\\common\\Turok 2 - Seeds of Evil\\Turok2.exe"
#define STEAM_APPID L"405830"

/* Terminated on failure, so a game held suspended is never left behind. */
static HANDLE g_child;

static void fail(const wchar_t *fmt, ...)
{
	wchar_t msg[1024];
	va_list ap;

	va_start(ap, fmt);
	_vsnwprintf(msg, 1023, fmt, ap);
	va_end(ap);
	msg[1023] = 0;
	fwprintf(stderr, L"[launcher] %ls\n", msg);
	fflush(stderr);
	if (g_child)
		TerminateProcess(g_child, 1);
	MessageBoxW(NULL, msg, L"turok2bot", MB_OK | MB_ICONERROR);
	exit(1);
}

static void diew(const wchar_t *what)
{
	DWORD e = GetLastError();
	wchar_t msg[256];

	msg[0] = 0;
	FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, e, 0, msg,
	               256, NULL);
	fail(L"%ls failed (%lu): %ls", what, (unsigned long)e, msg);
}

static int file_exists(const wchar_t *p)
{
	DWORD a = GetFileAttributesW(p);

	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void env_or(const wchar_t *name, const wchar_t *def, wchar_t *out, DWORD n)
{
	DWORD len = GetEnvironmentVariableW(name, out, n);

	if (!len || len >= n)
		wcsncpy_s(out, n, def, _TRUNCATE);
}

static const wchar_t *arg_tail(const wchar_t *cl)
{
	if (*cl == L'"') {
		for (cl++; *cl && *cl != L'"'; cl++)
			;
		if (*cl == L'"')
			cl++;
	} else {
		for (; *cl && *cl != L' ' && *cl != L'\t'; cl++)
			;
	}
	while (*cl == L' ' || *cl == L'\t')
		cl++;
	return cl;
}

int wmain(void)
{
	wchar_t here[MAX_PATH], def_mod[MAX_PATH], game[MAX_PATH], mod[MAX_PATH], gamedir[MAX_PATH];
	wchar_t cmdline[8192], *slash, *remote;
	STARTUPINFOW si = {sizeof si};
	PROCESS_INFORMATION pi = {0};
	LPTHREAD_START_ROUTINE loadlib;
	HANDLE thread;
	SIZE_T bytes;
	DWORD loaded = 0;

	if (!GetModuleFileNameW(NULL, here, MAX_PATH))
		diew(L"GetModuleFileName");
	slash = wcsrchr(here, L'\\');
	if (slash)
		slash[1] = 0;
	_snwprintf_s(def_mod, MAX_PATH, _TRUNCATE, L"%lsturok2bot.dll", here);

	env_or(L"T2B_GAME", DEFAULT_GAME, game, MAX_PATH);
	env_or(L"T2B_DLL", def_mod, mod, MAX_PATH);
	if (!file_exists(game))
		fail(L"Turok2.exe not found (%ls).\n\nSet T2B_GAME to its full path.", game);
	if (!file_exists(mod))
		fail(L"turok2bot.dll not found (%ls).\n\nKeep it beside the launcher, or set T2B_DLL.",
		     mod);

	wcscpy_s(gamedir, MAX_PATH, game);
	slash = wcsrchr(gamedir, L'\\');
	if (slash)
		*slash = 0;

	/* steam_api and the SteamStub take the app from here instead of relaunching through Steam. */
	SetEnvironmentVariableW(L"SteamAppId", STEAM_APPID);
	SetEnvironmentVariableW(L"SteamGameId", STEAM_APPID);

	_snwprintf_s(cmdline, 8192, _TRUNCATE, L"\"%ls\" %ls", game, arg_tail(GetCommandLineW()));
	if (!CreateProcessW(game, cmdline, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, gamedir, &si,
	                    &pi))
		diew(L"CreateProcess");
	g_child = pi.hProcess;
	wprintf(L"[launcher] started %ls (pid %lu, suspended)\n", game, (unsigned long)pi.dwProcessId);

	bytes = (wcslen(mod) + 1) * sizeof(wchar_t);
	remote = VirtualAllocEx(pi.hProcess, NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!remote)
		diew(L"VirtualAllocEx");
	if (!WriteProcessMemory(pi.hProcess, remote, mod, bytes, NULL))
		diew(L"WriteProcessMemory");
	/* kernel32 sits at the same address in every process of a boot session. */
	loadlib = (LPTHREAD_START_ROUTINE)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),
	                                                          "LoadLibraryW");
	thread = CreateRemoteThread(pi.hProcess, NULL, 0, loadlib, remote, 0, NULL);
	if (!thread)
		diew(L"CreateRemoteThread");
	WaitForSingleObject(thread, INFINITE);
	GetExitCodeThread(thread, &loaded); /* low half of the HMODULE; 0 = failed */
	CloseHandle(thread);
	VirtualFreeEx(pi.hProcess, remote, 0, MEM_RELEASE);
	if (!loaded)
		fail(L"turok2bot.dll did not load into the game; see %%LOCALAPPDATA%%\\turok2bot\\turok2bot.log.");

	wprintf(L"[launcher] injected %ls; resuming\n", mod);
	fflush(stdout);
	ResumeThread(pi.hThread);
	CloseHandle(pi.hThread);
	WaitForSingleObject(pi.hProcess, INFINITE);
	GetExitCodeProcess(pi.hProcess, &loaded);
	wprintf(L"[launcher] game exited (%lu)\n", (unsigned long)loaded);
	CloseHandle(pi.hProcess);
	return 0;
}
