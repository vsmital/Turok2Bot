#include "t2b.h"
#include <stdarg.h>
#include <stdio.h>

static HANDLE g_file = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION g_lock;

void t2b_log_open(void)
{
	wchar_t path[MAX_PATH];
	DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);

	InitializeCriticalSection(&g_lock);
	if (!n || n > MAX_PATH - 32)
		return;
	wcscat_s(path, MAX_PATH, L"\\turok2bot");
	CreateDirectoryW(path, NULL);
	wcscat_s(path, MAX_PATH, L"\\turok2bot.log");
	g_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
	                     FILE_ATTRIBUTE_NORMAL, NULL);
}

void t2b_log(const char *fmt, ...)
{
	char buf[1024];
	SYSTEMTIME t;
	va_list ap;
	int n;
	DWORD w;

	GetLocalTime(&t);
	n = _snprintf_s(buf, sizeof buf, _TRUNCATE, "%02d:%02d:%02d.%03d [%5lu] ", t.wHour,
	                t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentThreadId());
	va_start(ap, fmt);
	n += _vsnprintf_s(buf + n, sizeof buf - n - 2, _TRUNCATE, fmt, ap);
	va_end(ap);
	if (n < 0 || n > (int)sizeof buf - 2)
		n = (int)strlen(buf);
	buf[n++] = '\r';
	buf[n++] = '\n';
	OutputDebugStringA(buf + 0);
	if (g_file == INVALID_HANDLE_VALUE)
		return;
	EnterCriticalSection(&g_lock);
	WriteFile(g_file, buf, n, &w, NULL);
	FlushFileBuffers(g_file);
	LeaveCriticalSection(&g_lock);
}
