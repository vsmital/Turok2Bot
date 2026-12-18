#include "engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bot skill: levels 1-5, each value overridable in %LOCALAPPDATA%\turok2bot\turok2bot.ini:
 *
 *   [bots]
 *   count=3          ; bots to add at map start (T2B_BOTS overrides)
 *   skill=3          ; level for every bot
 *   skill2=5         ; level for the bot in player slot 2
 *   [skill3]         ; overrides for level 3 (any key below)
 *   reaction=0.45    ; seconds from first sight to first shot
 */

static const t2b_skill_t g_levels[5] = {
	/* reaction s, aim error deg, turn deg/tic, fire cone deg, fov deg, lead, strafe, detours, range, burst gap tics */
	{1.40f, 10.0f, 4.5f, 16.0f, 140.0f, 0, 0.0f, 0, 1200.0f, 60},
	{0.90f, 6.0f, 7.0f, 12.0f, 180.0f, 0, 0.4f, 1, 2000.0f, 40},
	{0.45f, 3.0f, 10.0f, 9.0f, 220.0f, 1, 0.7f, 1, 0.0f, 20},
	{0.25f, 1.7f, 14.0f, 7.0f, 300.0f, 1, 1.0f, 1, 0.0f, 20},
	{0.10f, 0.8f, 17.0f, 6.0f, 360.0f, 1, 1.0f, 1, 0.0f, 20},
};

static t2b_skill_t g_skill[MAX_PLAYERS];
static int g_level[MAX_PLAYERS];
static int g_loaded[MAX_PLAYERS];

static void ini_path(char *path, size_t n)
{
	char base[MAX_PATH];

	if (GetEnvironmentVariableA("T2B_CONFIG", path, (DWORD)n))
		return;
	if (!GetEnvironmentVariableA("LOCALAPPDATA", base, sizeof base))
		base[0] = 0;
	_snprintf_s(path, n, _TRUNCATE, "%s\\turok2bot\\turok2bot.ini", base);
}

static float ini_float(const char *path, const char *sec, const char *key, float def)
{
	char v[32];

	if (!GetPrivateProfileStringA(sec, key, "", v, sizeof v, path) || !v[0])
		return def;
	return (float)atof(v);
}

int t2b_config_int(const char *sec, const char *key, int def)
{
	char path[MAX_PATH];

	ini_path(path, sizeof path);
	return (int)GetPrivateProfileIntA(sec, key, def, path);
}

static void load(int id)
{
	char path[MAX_PATH], key[16], sec[16];
	int level;
	t2b_skill_t *s = &g_skill[id];

	ini_path(path, sizeof path);
	level = (int)GetPrivateProfileIntA("bots", "skill", 3, path);
	_snprintf_s(key, sizeof key, _TRUNCATE, "skill%d", id);
	level = (int)GetPrivateProfileIntA("bots", key, level, path);
	level = level < 1 ? 1 : level > 5 ? 5 : level;
	*s = g_levels[level - 1];
	_snprintf_s(sec, sizeof sec, _TRUNCATE, "skill%d", level);
	s->reaction = ini_float(path, sec, "reaction", s->reaction);
	s->aim_error = ini_float(path, sec, "aim_error", s->aim_error);
	s->turn = ini_float(path, sec, "turn", s->turn);
	s->fire_cone = ini_float(path, sec, "fire_cone", s->fire_cone);
	s->fov = ini_float(path, sec, "fov", s->fov);
	s->lead = (int)ini_float(path, sec, "lead", (float)s->lead);
	s->strafe = ini_float(path, sec, "strafe", s->strafe);
	s->detours = (int)ini_float(path, sec, "detours", (float)s->detours);
	s->range = ini_float(path, sec, "range", s->range);
	s->burst_gap = (int)ini_float(path, sec, "burst_gap", (float)s->burst_gap);
	if (s->burst_gap < 20)
		s->burst_gap = 20;
	g_level[id] = level;
	g_loaded[id] = 1;
	t2b_log("bot %d: skill %d (%s): reaction %.2f s, aim error %.1f deg, turn %.1f deg/tic, fire cone %.1f deg, "
	        "fov %.0f deg, lead %d, strafe %.2f, detours %d, range %.0f, burst gap %d tics",
	        id, level, path, s->reaction, s->aim_error, s->turn, s->fire_cone, s->fov, s->lead, s->strafe, s->detours,
	        s->range, s->burst_gap);
}

const t2b_skill_t *t2b_skill(int id)
{
	if (!g_loaded[id])
		load(id);
	return &g_skill[id];
}

/* Re-read the ini for every bot at its next use. */
void t2b_skill_reload(void)
{
	memset(g_loaded, 0, sizeof g_loaded);
}
