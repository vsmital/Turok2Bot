#include "engine.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef void *(*vfn_create_t)(void *self);
typedef void (*vfn_lock_t)(void *self, void *h, int zero);
typedef void (*vfn_unlock_t)(void *self, void *h);
typedef void (*vfn_print_t)(void *self, const char *msg);


static void *cmd_mutex(void)
{
	void *mtx = T2B_VA(RVA_PLATFORM_MUTEX);
	void **h = (void **)T2B_VA(RVA_CMD_MUTEX_HANDLE);

	if (!*h)
		*h = ((vfn_create_t)VSLOT(mtx, 0x50))(mtx);
	return *h;
}

static void cmd_lock(void *h)
{
	void *mtx = T2B_VA(RVA_PLATFORM_MUTEX);
	((vfn_lock_t)VSLOT(mtx, 0x58))(mtx, h, 0);
}

static void cmd_unlock(void *h)
{
	void *mtx = T2B_VA(RVA_PLATFORM_MUTEX);
	((vfn_unlock_t)VSLOT(mtx, 0x60))(mtx, h);
}

int t2b_cmd_argc(void)
{
	return ((int (*)(void))T2B_VA(RVA_CMD_ARGC))();
}

const char *t2b_cmd_argv(int i)
{
	if (i < 0 || i >= t2b_cmd_argc())
		return "";
	return ((const char *(*)(void *, int))T2B_VA(RVA_CMD_ARGV))(NULL, i);
}

void t2b_print(const char *fmt, ...)
{
	char buf[1024];
	void *app = T2B_VA(RVA_PLATFORM_APP);
	va_list ap;
	size_t n;

	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof buf - 1, _TRUNCATE, fmt, ap);
	va_end(ap);
	n = strlen(buf);
	buf[n] = '\n';
	buf[n + 1] = 0;
	t2b_log("console: %.*s", (int)n, buf);
	if (*(uintptr_t *)app)
		((vfn_print_t)VSLOT(app, 0x160))(app, buf);
}

/* Append under the command mutex, as the engine's own Cmd_AddCommand does. */
int t2b_cmd_link(t2b_cmd_t *rec)
{
	uint8_t *sys = *(uint8_t **)T2B_VA(RVA_CMD_SYSTEM_PTR);
	t2b_cmd_t **head, **tail, *c;
	void *h;
	int ok = 1;

	if (!sys)
		return 0;
	head = (t2b_cmd_t **)(sys + CMDSYS_HEAD);
	tail = (t2b_cmd_t **)(sys + CMDSYS_TAIL);
	h = cmd_mutex();
	cmd_lock(h);
	for (c = *head; c; c = c->next)
		if (!_stricmp(c->name, rec->name))
			ok = 0;
	if (ok) {
		rec->next = NULL;
		if (!*head)
			*head = rec;
		if (*tail)
			(*tail)->next = rec;
		*tail = rec;
	}
	cmd_unlock(h);
	return ok;
}

void t2b_cmd_execute(const char *text)
{
	((void (*)(void *, const char *, int, void *, void *))T2B_VA(RVA_CMD_EXECUTE_TEXT))(
		NULL, text, 0, NULL, NULL);
}

void t2b_add_local_player(void)
{
	((void (*)(void))T2B_VA(RVA_CMD_ADDLOCALPLAYER))();
}

int t2b_count_local_users(void)
{
	return ((int (*)(void))T2B_VA(RVA_COUNT_LOCAL_USERS))();
}
