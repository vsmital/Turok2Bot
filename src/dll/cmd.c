#include "engine.h"
#include <string.h>

static void bot_cmd(void);

static t2b_cmd_t g_bot_cmd = {"bot", NULL, bot_cmd, 0, {0}};

static void bot_cmd(void)
{
	int argc = t2b_cmd_argc();
	const char *sub = argc > 1 ? t2b_cmd_argv(1) : "";

	if (!strcmp(sub, "version") || argc < 2) {
		t2b_print("turok2bot: usage: bot add | bot status | bot reload | bot route | bot lifts | bot follow | bot roam | bot args <...>");
		return;
	}
	if (!strcmp(sub, "add")) {
		t2b_print("turok2bot: adding a local player (%d bots in the match)", t2b_bot_add());
		return;
	}
	if (!strcmp(sub, "status")) {
		t2b_bot_status();
		return;
	}
	if (!strcmp(sub, "follow") || !strcmp(sub, "roam")) {
		t2b_bots_follow(!strcmp(sub, "follow"));
		t2b_print("turok2bot: bots %s", sub);
		return;
	}
	if (!strcmp(sub, "reload")) {
		t2b_skill_reload();
		t2b_print("turok2bot: skill settings re-read from the ini at each bot's next tic");
		return;
	}
	if (!strcmp(sub, "lifts")) {
		t2b_lifts_cmd();
		return;
	}
	if (!strcmp(sub, "route")) {
		t2b_nav_route_cmd();
		return;
	}
	if (!strcmp(sub, "args")) {
		for (int i = 0; i < argc; i++)
			t2b_print("  argv[%d] = \"%s\"", i, t2b_cmd_argv(i));
		return;
	}
	t2b_print("turok2bot: unknown subcommand \"%s\"", sub);
}

int t2b_cmd_init(void)
{
	return t2b_cmd_link(&g_bot_cmd);
}
