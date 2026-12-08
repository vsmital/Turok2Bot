#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define GAME_DIR L"Turok 2 - Seeds of Evil"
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

/* The whole file, NUL-terminated, or NULL. */
static char *read_text(const wchar_t *path)
{
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	LARGE_INTEGER size;
	DWORD got = 0;
	char *buf = NULL;

	if (f == INVALID_HANDLE_VALUE)
		return NULL;
	if (GetFileSizeEx(f, &size) && size.QuadPart < (1 << 20) && (buf = malloc((size_t)size.QuadPart + 1))) {
		if (!ReadFile(f, buf, (DWORD)size.QuadPart, &got, NULL))
			got = 0;
		buf[got] = 0;
	}
	CloseHandle(f);
	return buf;
}

/* The value of the next "key" "value" pair of a Steam .vdf/.acf text from *p on, unescaped. */
static int vdf_next(const char **p, const char *key, wchar_t *out, int n)
{
	char want[64], val[MAX_PATH * 3];
	const char *q = *p;
	size_t klen;
	int len = 0;

	_snprintf_s(want, sizeof want, _TRUNCATE, "\"%s\"", key);
	klen = strlen(want);
	for (;;) {
		if (!(q = strstr(q, want)))
			return 0;
		for (q += klen; *q == ' ' || *q == '\t'; q++)
			;
		if (*q == '"')
			break;
	}
	for (q++; *q && *q != '"' && len < (int)sizeof val - 1; q++) {
		if (*q == '\\' && q[1])
			q++;
		val[len++] = *q;
	}
	val[len] = 0;
	*p = q;
	return MultiByteToWideChar(CP_UTF8, 0, val, -1, out, n) > 0;
}

/* Turok2.exe in the Steam library that holds the app. */
static int steam_game(wchar_t *out, DWORD n)
{
	wchar_t root[MAX_PATH], lib[MAX_PATH], path[MAX_PATH], dir[MAX_PATH];
	DWORD size = sizeof root;
	const char *p, *a;
	char *vdf, *acf;
	int found = 0;

	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, NULL, root, &size)) {
		size = sizeof root;
		if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath", RRF_RT_REG_SZ,
		                 NULL, root, &size))
			return 0;
	}
	for (wchar_t *c = root; *c; c++)
		if (*c == L'/')
			*c = L'\\';
	_snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%ls\\steamapps\\libraryfolders.vdf", root);
	if (!(vdf = read_text(path)))
		return 0;
	for (p = vdf; !found && vdf_next(&p, "path", lib, MAX_PATH);) {
		_snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%ls\\steamapps\\appmanifest_" STEAM_APPID L".acf", lib);
		if (!(acf = read_text(path)))
			continue;
		a = acf;
		if (!vdf_next(&a, "installdir", dir, MAX_PATH))
			wcscpy_s(dir, MAX_PATH, GAME_DIR);
		free(acf);
		_snwprintf_s(out, n, _TRUNCATE, L"%ls\\steamapps\\common\\%ls\\Turok2.exe", lib, dir);
		found = file_exists(out);
	}
	free(vdf);
	return found;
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

	env_or(L"T2B_DLL", def_mod, mod, MAX_PATH);
	if (GetEnvironmentVariableW(L"T2B_GAME", game, MAX_PATH) - 1 >= MAX_PATH - 1) {
		if (!steam_game(game, MAX_PATH))
			fail(L"Turok2.exe not found in any Steam library.\n\nSet T2B_GAME to its full path.");
	} else if (!file_exists(game))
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
