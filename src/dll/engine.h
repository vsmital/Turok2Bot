#pragma once
/* Build 22373491 RVAs; each is an entry in Documentation/engine/symbols.md. */
#include "t2b.h"

#define RVA_CMD_SYSTEM_PTR 0xb96e08u /* void **: command system */
#define CMDSYS_HEAD 0x10040u
#define CMDSYS_TAIL 0x10048u
#define RVA_CMD_ARGC 0x151790u /* int (void) */
#define RVA_CMD_ARGV 0x151810u /* const char *(void *unused, int i) */
#define RVA_PLATFORM_MUTEX 0xb05fb8u /* object; vtable +0x50 create, +0x58 lock, +0x60 unlock */
#define RVA_CMD_MUTEX_HANDLE 0xc66630u
#define RVA_CMD_EXECUTE_TEXT 0x1525b0u /* void (void *, const char *text, int source, void *, void *filter) */
#define RVA_CMD_ADDLOCALPLAYER 0x35a340u /* void (void): handler of addlocalplayer */
#define RVA_PLATFORM_APP 0xb05ec0u /* object; vtable +0x160 Print(this, const char *) */
#define RVA_VT_TUROKGAME 0x89c7f8u /* kexTurokGame vtable */
#define VT_TUROKGAME_TICK 4 /* void (kexTurokGame *), once per tic in every state */
#define VT_TUROKGAME_IS_LOCAL_ID 51 /* bool (game, int id) 0x246830: some input-active localnum maps to id */
#define RVA_VT_PLAYLOOP 0x89f848u /* kexPlayLoop vtable: the current loop while a map runs */
#define GAME_CUR_LOOP 0x141d8u /* kexGameLoop * in kexTurokGame */
#define RVA_COUNT_LOCAL_USERS 0x36f460u /* int (void): signed-in local users */
#define RVA_VT_SIGNIN_STEAM 0x8902a8u /* kexSocialSignInSteam vtable */
#define RVA_VT_SIGNIN_PLAYFAB 0x891308u
#define VT_SIGNIN_USER_NAME 9 /* kexStr *(svc, kexStr *out, int localnum): "<name> (<localnum>)" past 0 */
#define RVA_STR_ASSIGN 0x29460u /* kexStr *(kexStr *, const char *) */

/* Per-local-player commands: 8 x 0x88 in .data, filled each tic inside kexTurokGame::Tick. */
#define RVA_LOCAL_CMDS 0xbc69b0u
#define LOCAL_CMD_SIZE 0x88
#define CMD_YAW 0x14 /* float delta */
#define CMD_PITCH 0x18
#define CMD_FORWARD 0x2c /* float, >0 forward */
#define CMD_SIDE 0x30 /* float, >0 right */
#define CMD_BUTTONS 0x50 /* uint16, bit = action */
#define BTN_ATTACK 0x1
#define BTN_JUMP 0x2
#define BTN_CROUCH 0x40
#define BTN_ALTATTACK 0x80
#define SITE_PRE_WORLD 0x247b5au /* call 0x272d60 after the command copy, before the world tic */
#define RVA_PRE_WORLD 0x272d60u

/* kexTurokGame g_game and its players */
#define RVA_GAME 0xba3ae0u
#define GAME_MODE 0x14138u /* kexGameMode * */
#define GAME_PLAYERS 0x14228u /* kexPlayer[16]; a player starts with its 0x88-byte command */
#define PLAYER_SIZE 0x3a8
#define MAX_PLAYERS 16
#define MAX_LOCALPLAYERS 8
#define PL_STATE 0x110 /* int: 0 absent, 1 joined, 3 in game */
#define PL_PUPPET 0x118 /* kexPuppet * */
#define PL_PRESENT 0x3a2 /* uint8 */
#define PL_TEAM 0x190 /* int: -1 none, 0 red, 1 blue */
#define PL_SCORE 0x390 /* int: frags, or Frag Tag points */
#define PL_WEAPONS 0x198 /* weapon entries, one per weaponInfo def */
#define PL_WEAPON_COUNT 0x1a4
#define PL_WEAPON 0x1b0 /* int: current weapon index */
#define PL_WEAPON_PENDING 0x1b4 /* int: -1 none */
#define WEAPON_ENTRY_SIZE 0x20
#define WENT_OWNED 0x8 /* u8 */
#define WENT_AMMO 0x10 /* ammo *: int count at +0; null for weapons without ammo */
#define AMMO_DEF 0x8 /* ammo def: +0 int max */
#define AMMODEF_RECHARGE 0x40 /* u8 bRecharge */
#define WPN_FLAGS 0x31a /* u16 */
#define WPN_ALLOW_MP 0x4
#define RVA_SELECT_WEAPON 0x3792e0u /* void (kexPlayer *, int index): sets the pending weapon */
#define ACT_ORIGIN 0x20 /* float[3] */
#define ACT_YAW 0x38
#define ACT_PITCH 0x3c
#define ACT_HEALTH 0x70 /* float */
#define ACT_WORLD 0x188 /* kexWorldComponent * */
#define ACT_VIEW_HEIGHT 0x468 /* float: posture viewHeight */
#define RVA_HITSCAN 0x329bd0u /* bool (wc, kClipInfo *, const float start[3], const float end[3], uint clip, float radius) */
#define CLIPINFO_SIZE 0x88
#define CLIP_RESULT 0x70 /* 0 clear, 1 floor, 2 ceiling, 3 wall, 4 actor (+0: its world component) */
#define CF_SIGHT 0x10400u /* POLYCOLLISION | NOBACKFACECULLING: world and actors, as AI sight */
#define RVA_VT_GAMEMODE_SP 0x8acd40u
#define GM_PLAYER_JOINED 20 /* kexGameMode vfunc (gm, id): what a remote joiner gets */
#define GM_IS_TEAM_GAME 36 /* kexGameMode vfunc bool (gm): TDM only */
#define RVA_VT_GAMEMODE_LMS 0x8ab9f0u
#define GM_LMS_ROUND 0x48 /* u8: a round is in progress */
#define RVA_VT_GAMEMODE_FRAGTAG 0x8ab558u
#define GM_FT_MONKEY 0xa8 /* int: player id of the monkey, -1 none */
#define GM_FT_TAG 0xb0 /* kexFragTagPickup *: the talisman */
#define RVA_VT_GAMEMODE_SURVIVAL 0x8ad030u /* Raptor-Fest */
#define RVA_VT_ACTOR 0x898d58u /* plain kexActor: every Raptor-Fest monster */
#define RVA_VT_ENEMY_AI 0x8a7188u /* kexEnemyAIComponent */
#define ACT_FLAGS 0x84 /* u32: 4 dead */
#define ACT_COMPONENTS 0x170 /* component **, count at +0x17c */
#define ACT_COMPONENT_COUNT 0x17c
#define WC_HEIGHT 0xe0 /* float */
#define WC_HEIGHT_OFFSET 0xe8 /* float */

/* Multiplayer lobby (Documentation/engine/players.md#split-screen-players-in-network-games) */
#define RVA_MULTI_MANAGER 0xc65b08u /* kexMultiplayerManager * */
#define MGR_STATE 0x4c /* int: 2 in game */
#define MGR_DRIVER 0x110 /* kexMultiplayerLobbyDriver * */
#define RVA_VT_LOCAL_DRIVER 0x84ebb0u
#define DRV_ENTRIES 0x20 /* kexSharedPtr<lobbyPlayer_s> **, count at +0x2c */
#define DRV_ENTRY_COUNT 0x2c
#define LP_LOCALNUM 0x40 /* int */
#define LP_IS_LOCAL 0x44 /* u8 */
#define RVA_LOBBY_LISTENERS 0xa26c0u /* map *(void): lobby-player listeners */
#define RVA_LOBBY_FIRE 0xfc530u /* void (map, int type, kexSharedPtr<lobbyPlayer_s> *): type 0 joined */
#define RVA_MSG_PLAYER_JOINED 0x26a3c0u /* msg *(kexPlayer *): message 7, host only */
#define RVA_BROADCAST 0x269250u /* void (msg *): to every remote main connection */

/* Pathfinder (Documentation/engine/ai.md) */
#define RVA_PF_CTOR 0x2d1ee0u /* void (pf) */
#define RVA_PF_DTOR 0x2d1f90u /* void (pf) */
#define RVA_PF_FIND 0x2f29b0u /* bool (pf, actor, const float goal[3], region *goal, uint clip) */
#define PF_SIZE 0x1af0
#define PF_RESULT 0x1988 /* float[3]: next point along the route */
#define PF_RESULT_REGION 0x1998
#define PF_START_LINK 0x1960 /* link {region *, link *parent toward the goal, ...} */
#define REGION_WALL 0x8
#define REGION_CLIMB 0x10
#define REGION_LADDER 0x2000000 /* region-set flag */
#define MAX_STEP 48.0f /* largest floor rise between route regions a walker takes */
#define JUMP_STEP 100.0f /* largest rise a jump takes; a full jump lifts a player 104.7 */
#define RVA_WORLD 0xb145a0u /* kexWorldLocal g_world */
#define WORLD_FIND_REGION 10 /* vtable slot: region *(world, void *, const float pos[3]) */
#define RVA_REGIONS 0xb14608u /* region *: base of the region array */
#define REGION_SIZE 0x188
#define RVA_REGION_COUNT 0xb14614u /* int */
#define ACT_MOVEMENT 0x190 /* kMovementComponent *; +0xa0 clip flags */
#define MOVE_CLIP 0xa0
#define MOVE_VELOCITY 0x84 /* float[3], units per tic */
#define CF_CHARACTER 0x2a029009u

/* Objects and lifts (Documentation/engine/ai.md, Lifts) */
#define OBJ_REMOVED 0x68 /* u8: Remove() ran; the object waits to be freed */
#define RVA_VT_WEAPON_PICKUP 0x89ebd8u
#define RVA_VT_AMMO_PICKUP 0x89e738u
#define RVA_VT_HEALTH_PICKUP 0x89e988u
#define RVA_VT_LIFEFORCE_PICKUP 0x89ed00u
#define PICKUP_ARG 0x278 /* weapon index, ammo def *, health amount (+0x27c u8 mortalwound) */
#define RVA_OBJECT_LIST 0xbb7bf0u /* head node {next, prev}; node at obj+8, node+0x10 = obj */
#define RVA_CLASS_ACTOR 0xb0b4b0u /* kexActor class info */
#define CLASS_ID 0x8
#define CLASS_PARENT 0x20
#define ACT_PLATFORM 0x1b0 /* kexPlatformComponent * */
#define ACT_MODESTATE 0x1b8
#define PUP_MODE 0x3a0 /* u16: 3 swimming at the surface, 4 underwater */
#define PUP_MODE_CLIMB 2
#define PUP_AIR 0x268 /* float: seconds underwater; drowning past 40 */
#define WC_WATER_LEVEL 0xc0 /* int: 3 under, 2 surface, 1 out, 0 no water */
#define WC_REGION 0x68 /* region *; its set pointer at +0x18 */
#define SET_SURFACE 0x20 /* float: water surface height */
#define SET_TELEPORT 0x40000 /* set +0: entering teleports */
#define SET6_LOCAL_TELEPORT 0x40 /* set +6: to the warp point with id set +0x44 */
#define SET_WARP_ID 0x44 /* s16 */
#define SET4_JUMPPAD 0x1000 /* set +4: entering throws a player to set +0x28 */
#define SET_JUMP_TARGET 0x28 /* float[3] */
#define ACT_TYPE 0x80 /* int */
#define ACT_TYPE_WARP_POINT 20001
#define ACT_TID 0x88 /* int */
#define MS_MODE 0x7c /* platform: 0 at start, 1 moving to end, 2 at end, 3 returning */
#define RVA_VT_PLATFORM 0x8a98f8u
#define PLAT_TYPE 0x6c /* collisionType: 0 moves its regions, 1 cylinder, 2 box */
#define PLAT_FLAGS 0x8c
#define PLAT_TRIGDELAY 0x90
#define PLAT_HORIZ 0x98
#define PLAT_MOVETIME 0xa8
#define PLAT_RETURNDELAY 0xac
#define PLAT_VERT 0xcc
#define PLAT_PROGRESS 0xd0 /* 0 at start, 1 at end */
#define PLAT_BASE 0xd8 /* float[3]: owner origin at init */

#define VSLOT(obj, off) (*(void **)(*(uintptr_t *)(obj) + (off)))

typedef struct t2b_cmd {
	const char *name;
	struct t2b_cmd *next;
	void (*handler)(void);
	uint8_t owned; /* 0: static, never freed by the engine */
	uint8_t pad[7];
} t2b_cmd_t;

/* engine.c */
int t2b_cmd_argc(void);
const char *t2b_cmd_argv(int i);
void t2b_print(const char *fmt, ...);
int t2b_cmd_link(t2b_cmd_t *rec);
void t2b_cmd_execute(const char *text);
void t2b_add_local_player(void);
int t2b_count_local_users(void);

/* bots.c */
void t2b_bots_tic(int in_map, int level_tic);
int t2b_bot_add(void);
int t2b_bots_init(void);
void t2b_bot_status(void);
void t2b_bots_follow(int on);
uint8_t *t2b_player(int id);

/* fight.c */
int t2b_fight(int id, uint8_t *p, uint8_t *pup, unsigned n);
void t2b_fight_reset(int id);
int t2b_teammates(int a, int b);
int t2b_fight_hunt(int id, float out[3]);
int t2b_monkey(void);
void t2b_monsters_scan(void);
int t2b_fight_recent(int id, unsigned n);
int t2b_fight_lost(int id, float out[3]);
void t2b_fight_weapon(int id, uint8_t *p, unsigned n);
void t2b_fight_stats(int id, unsigned *shots, float *damage);

/* skill.c */
typedef struct {
	float reaction; /* seconds from first sight to first shot */
	float aim_error; /* degrees, a slowly wandering offset */
	float turn; /* degrees per tic, at most */
	float fire_cone; /* degrees off target still fired at */
	float fov; /* degrees of view in which new enemies are noticed */
	int lead; /* lead moving targets */
	float strafe; /* 0..1 strength of combat strafing */
	int detours; /* turn aside for needed pickups while roaming */
	float range; /* farthest enemy fired at, 0 any */
	int burst_gap; /* tics from one burst to the next */
} t2b_skill_t;
const t2b_skill_t *t2b_skill(int id);
void t2b_skill_reload(void);
int t2b_config_int(const char *sec, const char *key, int def);

/* items.c */
int t2b_item_goal(int id, const float *skip, float out[3], float *worth);
int t2b_item_count(void);

/* nav.c */
int t2b_nav_find(uint8_t *puppet, const float goal[3], uint32_t clip, float out[3], int *from, int *to);
int t2b_nav_region(const float pos[3]);
void t2b_nav_route_cmd(void);

/* lifts.c */
int t2b_lifts_each(void (*fn)(uint8_t *actor, uint8_t *pc, void *ctx), void *ctx);
void t2b_lifts_cmd(void);
void t2b_lifts_log(void);
int t2b_nav_last_next(void);
int t2b_nav_last_blocked(void);
int t2b_nav_probe(uint8_t *puppet, uint32_t clip);
int t2b_nav_plan(int from, int landed, int to, int *path, int max);
int t2b_nav_same_set(int a, int b);
void t2b_nav_teleporter(int src, int dst, const float pos[3]);
int t2b_nav_tele_point(int idx, float out[3]);
int t2b_nav_steep(int idx);
int t2b_nav_safe(int idx);
int t2b_nav_climb_wall(int idx, float c[3], float n[2]);
void t2b_nav_deadly(int idx);
void t2b_nav_explain(int from);
void t2b_nav_dump(int idx);
int t2b_nav_jump_edge(int ia, int ib, float mid[3]);
void t2b_nav_centroid(int idx, float c[3]);
int t2b_nav_safe_step(int from, const float pos[3], float x, float y);
void t2b_nav_block(int a, int b);
int t2b_nav_contains(int idx, float x, float y);
int t2b_nav_drop(float x, float y, float z);
int t2b_nav_portal(int a, int b, const float from[3], float out[3]);
int t2b_nav_puppet_region(uint8_t *puppet);
void t2b_nav_describe(int idx, char *buf, size_t n);
