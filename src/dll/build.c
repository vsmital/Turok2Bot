#include "t2b.h"
#include <bcrypt.h>
#include <string.h>

/* Engine/binary.md records each build; RVAs elsewhere are for index 0. */
const t2b_build_t t2b_builds[] = {
	{"a96255abd194dd7fb077e53b595261cbb28e5a4ec60c4a5ef90fdd1d106a002a", "Steam 22373491 (3.0.1)"},
	{NULL, NULL},
};

static int sha256_file(const wchar_t *path, unsigned char out[32])
{
	BCRYPT_ALG_HANDLE alg = NULL;
	BCRYPT_HASH_HANDLE h = NULL;
	HANDLE f;
	static unsigned char buf[1 << 16];
	DWORD got;
	int ok = 0;

	f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE)
		return 0;
	if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0 &&
	    BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0) {
		while (ReadFile(f, buf, sizeof buf, &got, NULL) && got)
			BCryptHashData(h, buf, got, 0);
		ok = BCryptFinishHash(h, out, 32, 0) == 0;
	}
	if (h)
		BCryptDestroyHash(h);
	if (alg)
		BCryptCloseAlgorithmProvider(alg, 0);
	CloseHandle(f);
	return ok;
}

int t2b_build_detect(char hex[65])
{
	wchar_t exe[MAX_PATH];
	unsigned char d[32];
	int i;

	hex[0] = 0;
	if (!GetModuleFileNameW(NULL, exe, MAX_PATH) || !sha256_file(exe, d))
		return -1;
	for (i = 0; i < 32; i++)
		wsprintfA(hex + 2 * i, "%02x", d[i]);
	for (i = 0; t2b_builds[i].sha256; i++)
		if (!strcmp(hex, t2b_builds[i].sha256))
			return i;
	return -1;
}
