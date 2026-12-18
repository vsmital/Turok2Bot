# Symbols

Build 22373491 ([binary.md](binary.md)). RVAs; add the module base at run time. Code uses `confirmed` entries only.

## Functions

| Name | RVA | Evidence | Status |
|---|---|---|---|
| `Cmd_AddLocalPlayer` (handler of `addlocalplayer`) | `0x35a340` | Command record at `.data` `0xb16258`, handler slot | candidate |
| `Cmd_TestSplitscreen` (handler of `testsplitscreen`) | `0x240db0` | Command record at `.data` `0xb0f7b0` | candidate |
| `CountActiveLocalUsers` | `0x36f460` | Loops `i < mgr+0x44`, counts `user_svc->vfunc[0x20](i)` true; result is `addlocalplayer`'s slot | candidate |
| `AddLocalPlayer(mgr, slot)` | `0xa3ef0` | Called by `addlocalplayer`; signs slot in via `user_svc` (`+0x50`, pumps `+0x68`/`+0x18`), then `mgr+0x110` driver `vfunc[+8](slot)` | candidate |
| `GetMultiplayerManager` (lazy create of `mgr`) | `0xac280` | Called when `0xc65b08` is null before every use | candidate |
| `GetCmdSystem` | `0x1510c0` | Called by every command record's static initializer (`0x1df60`) before appending | candidate |
| `Cmd_Argc` | `0x151790` | `int(void)`; returns `[sys+0x28]` under the command mutex | confirmed (run 2026-12-07: 4 for `bot args one two`) |
| `Cmd_Argv` | `0x151810` | `const char *(void *unused, int i)`; `sys+0x2c+i*0x400`, no bounds check | confirmed (same run) |
| `Cmd_Run` | `0x151160` | Walks the list, case-insensitive match, calls `[rec+0x10]` | candidate |
| `Cmd_ExecuteText` | `0x1525b0` | `void(void *, const char *text, int source, void *, void *filter)`; `help` calls it with `listcmds`, 0, filter 0 | confirmed (our self-test ran `bot`) |
| `Cmd_AddCommand` (specialised to `listRuntimeClasses`) | `0x152ed0` | Strings `Cmd_AddCommand: {} already defined`; unusable for other names | candidate |
| `kexPlatformApp::Main` | `0x188500` | Its signature string; app vtable slot 14 (`0x887378`) | candidate |
| `kexEngineLocal::Run` (frame loop) | `0x7f3c0` | `kexEngineLocal` vtable `0x842e78` slot 3; called from Main | candidate |
| `Engine_RunTics(engine, tics)` | `0x7cc30` | Calls `0x7c850` `tics` times, then `game->vfunc[6]` | candidate |
| `Engine_Tic` | `0x7c850` | `call [vptr(0xba3ae0)+0x20]` | candidate |
| `Engine_DispatchEvents` | `0x7c1e0` | Pending events -> `game->vfunc[9]` | candidate |
| `kexTurokGame::Tick` | `0x247700` | vtable `0x89c7f8` slot 4; calls `loop->vfunc[4]` or `[7]` | confirmed (our vtable hook ran every tic on the game window thread, ~64 tics/s, 2026-12-07) |
| `kexTurokGame::Draw` | `0x2480f0` | slot 6; calls `loop->vfunc[6]` | candidate |
| `kexTurokGame::SetGameLoop` | `0x247290` | Writes `game+0x141d8`; `new`s each loop class by state | candidate |
| `kexPlayLoop::Start` | `0x280500` | `kexPlayLoop` vtable `0x89f848` slot 2; `playLoop.cpp` asserts | candidate |
| `kexPlayLoop::Stop` | `0x2809d0` | slot 3 | candidate |
| `kexPlayLoop::Tick` | `0x281710` | slot 4 | candidate |
| `kexPlayLoop::Draw` | `0x280c40` | slot 6; asserts `GS_LEVEL` | candidate |
| `kexPlayLoop::PausedTick` | `0x281b00` | slot 7 | candidate |
| `kexPlayLoop::Responder` | `0x281b10` | slot 9 | candidate |
| `GetLog` | `0x158900` | Lazily builds `kexLogImpl` at `0xc97be0` | candidate |
| `kexLogImpl::Log` | `0x1585d0` | vtable `0x883f80` slot 4; `Logging Initialized` | candidate |
| `kexPlatformApp::Print` | `0x1849d0` | vtable slot 44 (`+0x160`); takes a finished string | candidate |
| `Cmd_map` (handler of `map`) | `0x252c90` | Usage `map <filename> <difficulty (optional)>`; refuses in netgames; sets the cheats flag (`[*0xb55008+8] |= 1`, "All achievements will be disabled") | candidate |
| `LocalPlayer` accessors asserting `localnum < MAX_LOCALPLAYERS` | `0x2460b0`, `0x2461b0`, `0x2462a0`, `0x246330`, `0x246590`, `0x246680` | `xref.py` LEA hits on the assert string `0x89b920` | candidate |
| `PathFinder_ctor(pf)` | `0x2d1ee0` | Called for `kexEnemyAIComponent+0xe8` and `+0x1f78` by the AI ctor `0x2d20f0`; zeroes 0x1968 bytes, numbers the 200 links | confirmed (run 2026-12-07) |
| `PathFinder_dtor(pf)` | `0x2d1f90` | Called for the same two members by the AI dtor `0x2d23e0`; frees queue, bitmask, crossing state | confirmed (run 2026-12-07) |
| `PathFinder_FindPath(pf, actor, const kVec3 *goal, region *goalRegion, uint clipFlags)` -> bool | `0x2f29b0` | Only caller `0x2efcbf` (`rcx = ai+0xe8`, `rdx = owner`, `r8 = &goal`, `r9 = region`, `[rsp+0x20] = flags`); asserts `m_cRegionMask.IsAllocated()` in `pathFinder.cpp`; result at `pf+0x1988`/`+0x1998` | confirmed (run 2026-12-07) |
| `PathFinder_Expand(pf, 0, region)` | `0x2f20d0` | Called once by FindPath; asserts `m_pathFindStat.pNextLink < &m_pathFindStat.links[PATH_FIND_MAX_LINKS]`, `pRegion == m_pathFindStat.pTargetRegion` | candidate |
| `Region_CanCross(state, wc, region, edge, const kVec3 *from, uint clipFlags)` | `0x21da70` | Called by Expand per neighbour; wraps `0x21a7d0`, which tests `CF_*` bits against region-set flags | candidate |
| `Region_CrossEdge(state, region from, int edge, const kVec3 *pt)` -> region or 0 | `0x21a7d0` | Called by `0x21da70` and the collision code (`0x218214`, `0x21bf60`, `0x21ca19`, `0x2f2eb0`); returns 0 at `0x21b087`, the target at `0x21b153`; replaces the from region by `wc+0x68` at `0x21ac6e`; [ai.md](ai.md#crossing-test) | candidate |
| `Region_FloorZ(region, const kVec3 *p)` | `0x20e9d0` | Solves plane `+0x100` at `p.xy`; vertex z mean when `nz` = 0 | candidate |
| `Region_CeilZ(region, const kVec3 *p)` | `0x219e80` | Same on plane `+0x110` with vertex `w` | candidate |
| `Region_BridgeAt(state, region, const kVec3 *p)` | `0x21a690` | Needs `CF_CHECKLINKEDBRIDGES`; scans the `+0x144` regions at `+0x138` for a Bridge (0x20) region containing `p` with the closest floor | candidate |
| Script enum registration (`EnumClipFlags`, `EnumWorldComponentFlags`, `EnumEnemyAIGeneralFlags`, ...) | `0x294460` | `lea r8, name; mov r9d, value; lea rdx, enum; call [rax+0x100]` | candidate |
| Puppet mode registration (`MODE_ClimbTick`, `MODE_JumpTick`, ...) | `0x37e2f0` | Mode name strings passed to `0x29460` | candidate |
| `Region_ContainsXY(region, const kVec3 *)` | `0x20ea60` | Three edge-normal half-plane tests on `+0x50`, `+0x78`, `+0xa0` | candidate |
| `World_FindRegion(world, region *exclude, const kVec3 *pos)` | `0x2ba4d0` | `kexWorldLocal` vtable `0x8a4fb0` slot 10; asserts `node != nullptr` in `world.cpp`; nearest-centroid fallback | confirmed (run 2026-12-07) |
| `World_RejectVisible(world, region *a, region *b)` | `0x2ba910` | Slot 12; asserts `nSource`/`nDest < m_regions.Length()`; true without a reject table | candidate |
| Script `FindClosestRegion(const kVec3&)` | `0x2941c0` | Registered at `0x29462e`; `World_FindRegion(&g_world, 0, pos)` -> index or -1 | candidate |
| `WorldComponent_NearPositionAndRegion(wc, const kVec3 *pos, kVec3 *out, uint clip)` -> region | `0x32af10` | Wrapped by script `kWorldComponent::GetNearPositionAndRegionIndex` `0x32b030` (default clip 0x20cc067) | candidate |
| `kexEnemyAIComponent` move-to-target | `0x2ef8d0` | `enemyAITarget.cpp`; calls FindPath, writes `ai+0x1bd8` z and `ai+0x1bdc` yaw = `atan2f(dx, dy)` (`0x7c26e0`) | candidate |
| `kexEnemyAIComponent` steering | `0x2f0ab0` | Reads `ai+0x1a70` (result point) or `ai+0x1bdc`; turns through `0x2db180` (writes owner `+0x38`) | candidate |
| `kexEnemyAIComponent` ctor / dtor | `0x2d20f0` / `0x2d23e0` | Store vtable `0x8a7188` | candidate |
| `kexGameObject` ctor | `0x25aaa0` | Stores vtable `0x89cfa8`; links `obj+8` at the tail of the list at `0xbb7bf0`, `obj+0x18` = obj, `+0x64` = id from counter `0xc68338` | candidate |
| `kexActor::GetComponent(actor, classInfo)` (vtable `+0xc8`) | `0x2220b0` | Scans `+0x170`[`+0x17c`], walks each class info's `+0x20` chain comparing `+8` | candidate |
| `kexActor::AddComponent(actor, classInfo)` (vtable `+0xd8`) | `0x222690` | Its error strings; attaches through `0x2224b0`, which fills the typed slots `+0x188`..`+0x1c8` by class id | candidate |
| `kexPlatformComponent` factory / ctor | `0x30f370` / `0x30dae0` | Allocates 0x140 with `platformComponent.cpp`; ctor stores vtable `0x8a98f8` | candidate |
| `kexPlatformComponent` tick (slot 6) | `0x30fdd0` | Calls sink state `0x310000` and move `0x3104f0`; clears flag 0x2 when no riders | candidate |
| `Platform_Move` | `0x3104f0` | `m_pOwner->WorldComponent()` assert; base `+0xd8` + progress·(horiz, `vertDist`); type 0 → `0x30f1e0`/`0x30f2e0`; moves riders | candidate |
| `Platform_SetRegionHeight(region, z, set)` | `0x30f1e0` | Writes vertex `z` of same-set regions, recursing over `+0xb8`/`+0xc0`/`+0xc8` | candidate |
| `Platform_RecalcPlanes(region)` | `0x30f2e0` | Floods flag-0x2000 regions (mark 0x400) calling `Region_CalcFloorPlane` | candidate |
| `Region_CalcFloorPlane(region)` | `0x2b23e0` | Cross product of the 3 vertices into `+0x100..+0x10c`; also called by the region loader | candidate |
| `Platform_Init` (slot 8) | `0x311640` | `+0xd0` = `startOffset`, `+0xd8` = owner origin, `+0xfc` = owner yaw | candidate |
| `Platform_BeginPlay` (slot 14) | `0x311710` | Registers `MODE_*` delegates and `OnTrigger`/`OnPostBeginLevel` on the owner; sets mode 0 | candidate |
| `Platform_OnTrigger` | `0x311280` | Switch on owner `+0x8c` (1..8); `ModeStateComponent()` assert | candidate |
| `Platform_DropRiders` (slot 10) | `0x30fb30` | `pActor->WorldComponent()` assert; clears riders' `WCF_ON_PLATFORM` and `wc+0xc8` | candidate |
| `Platform_LocalBox` / `Platform_WorldBox` / `Platform_TopZ` | `0x312500` / `0x312880` / `0x312bd0` | `collisionType` switch; yaw + π rotation; `pRegion != nullptr` asserts | candidate |
| Platform mode delegates | `0x312180`, `0x3121a0`, `0x312220`, `0x312260`, `0x3122f0`, `0x312310`, `0x312390`, `0x3123d0` | Named `MODE_SetupTrigDelay`, `TrigDelayTick`, `SetupTrigger`, `TriggerTick`, `SetupReturnDelay`, `ReturnDelayTick`, `SetupReturn`, `ReturnTick` in `0x311710` | candidate |
| `ModeState_SetMode(ms, mode, force)` | `0x308530` | `ms+0x7c` = mode, `+0x80` = previous, `+0x90` = 0 | candidate |
| `ModeState_Tick` (slot 6) | `0x307bb0` | `ms+0x90` += 0.25, then the mode's tick delegate | candidate |
| `WorldComponent_PostMove(wc, result, move, clip)` | `0x32a7b0` | `worldComponent.cpp`; only store of `WCF_ON_PLATFORM` (`0x32ac0e`); links riders into platform `+0x110` | candidate |
| `WorldComponent_ClearPlatform(wc)` | `0x32a000` | Clears bit 4, releases `wc+0xc8`, unlinks `wc+0x88` | candidate |
| `WorldComponent_Link(wc)` | `0x32a2a0` | Links `wc+0xa0` into `g_world+8`'s tree by the actor's box | candidate |
| Script `kWorldComponent::HitScan(wc, kClipInfo *out, const kVec3 *start, const kVec3 *end, uint clip, float radius)` | `0x329bd0` | Registered at `0x298c9c` with decl `void HitScan(kClipInfo&out, ...)`; clears `out`, calls `Clip_Trace(wc+0x120, out, wc+0x68, start, end, clip, wc+8, radius)`; `al` = its result. [ai.md](ai.md#line-of-sight-hitscan) | confirmed (run 2026-12-07: bots see each other eye to chest with clip 0x10400, result 0 or 4, and walls hide them) |
| `Clip_Trace(state, kClipInfo *out, region *start, const kVec3 *a, const kVec3 *b, uint clip, kexActor *ignore, float radius)` -> bool (`out+0x70 != 0`) | `0x220290` | Profiled as `HitScan Time` (`0x21dcc0`); 17 callers, e.g. AI sight `0x2f001c` (`ai+0x1cc8`, owner region, 0x10400, owner), player-visible tests `0x2da3ac`/`0x2da6c8` (0x10400), `0x385098` (region 0, 0x10040), `0x3b0de8` (region 0, 0x10060) | candidate |
| `ClipState_ctor` / `ClipState_dtor` (0x118-byte trace state) | `0x210c50` / `0x210b40` | ctor called for `wc+0x120` by `kexWorldComponent` ctor `0x3271f0`, for `ai+0x1cc8`, `+0x1e28` by `0x2d20f0`; dtor frees its arrays (`0x2da140` builds one on the stack and calls it) | candidate |
| `Clip_StaticMeshes(state)` / `Clip_ActorJoints(state)` / `Clip_ActorBoxes(state)` | `0x21eac0` / `0x21eeb0` / `0x216750` | `cmodel_trace.cpp`; static meshes from `g_world+0x80` (triangles `0x21dfb0`); joints need `CF_COLLIDEJOINTS` without `CF_NOCLIPACTORS` (`ACTOR_NODES_COUNT`); boxes skip on `0x400040` | candidate |
| `Clip_Regions(state, region)` / `Clip_Edges(state)` | `0x21c8e0` / `0x21b970` | non-`CF_POLYCOLLISION` path of `0x220290`; result 1/2 (`CF_COLLIDECEILING` test) and 3 (needs `CF_CLIPEDGES`) | candidate |
| `kexEnemyAIComponent` can-see-target(ai, kexActor *target) -> bool | `0x2efda0` | `enemyAITarget.cpp`; eye-to-eye `Clip_Trace` 0x10400; true iff result 4 and `out->collider+8 == target` | candidate |
| `kexPickup` factory / ctor | `0x278bb0` / `0x278c90` | Allocates 0x278 with `pickup.cpp`; ctor stores `kexPickup` vtable, asserts `m_pWorldComponent` | candidate |
| Pickup def parsers (vtable slot 11): base / weapon / ammo / health / lifeforce / inventory | `0x2792e0` / `0x2799c0` / `0x279e50` / `0x27a1b0` / `0x279690` / `0x27ab90` | Each looks up its `pickup.*` keys and stores them ([items.md](items.md#what-it-gives)) | candidate |
| Pickup `OnTouch(pickup, toucher)` (vtable slot 16): base / weapon / ammo / health | `0x278f20` / `0x279920` / `0x279d20` / `0x27a110` | Check toucher is-a `kexPuppet` (id `0xb1ba98`), call the give function, then `0x278f40` | candidate |
| `Pickup_Consume(pickup, toucher)` | `0x278f40` | Net message 0x15, `OnPickupInRegion`, `OnTouch` events, then vtable slot 9 | candidate |
| `kexActor::Remove` (vtable slot 9) | `0x221300` | Sets `obj+0x68` = 1 when `0x269730` allows | candidate |
| `Player_GiveWeapon(kexPlayer *, int index, int ammo)` / `Player_GiveHealth(kexPlayer *, int amount, bool mortalwound)` | `0x379890` / `0x379a30` | Called by the weapon / health `OnTouch`; set entry `+8` / puppet `+0x70` | candidate |
| `AmmoDef_Find(?, const char *name)` | `0x27b290` | Hash table `.data` `0xbc6e70` (2048 buckets), name at node `+0x50`, returns node `+8` | candidate |
| Pickup tick (vtable slot 6) | `0x278e60` | Sets `wc+0xd4` = 81.92 if 0, `wc+0xdc` = `wc+0xd4`; spins yaw | candidate |
| `Clip_ActorBoxes` touch call | `0x216aed` | `call [rax+0x80]` on an overlapping actor with the mover (`state+0xa8`) as argument | candidate |
| `kexGeneratorComponent` tick / spawn / modes | `0x3020f0` / `0x302c40` / `0x302ff0`, `0x3030b0`, `0x303370` | Prunes removed objects; spawns `singleObjectType` at the owner origin; `MODE_Setup`, `MODE_WaitTick`, `MODE_Produce` registered in `0x3026d0` ([items.md](items.md#respawning)) | candidate |
| Particle def parser | `0x2033f0` | Key strings `gravity` (def `+0x15c`), `velocity` (`+0x164`), `bRetainVelocity` (`+4`), `minmaxVelocity`; [projectiles.md](projectiles.md#units) | candidate |
| `kexParticle` spawn init | `0x200c00` | Speed = def `+0x164` + rand * `+0x168`, velocity `+0x1b0` = speed * dir `+0xb8`; gravity `+0x1f0` | candidate |
| `kexParticle` move | `0x20ee10` | `pos += vel * ts * 0.25 / 15` per tic; gravity, acceleration, friction | candidate |
| `kexParticle::Tick` (vtable slot 6) | `0x213170` | Calls the move `0x20ee10` | candidate |
| `kexParticleManager` spawn | `0x209f20` | String `kexParticleManager::SpawnNetParticle`; sets particle `+0xa0` def, `+0xfc` source velocity | candidate |
| `kexMovementComponent::Tick` (vtable `0x8a92c8` slot 6) | `0x30b8b0` | Assert in `movementComponent.cpp`; `vel.z -= +0x6c`, passes `+0x84` to `0x32a7b0` | candidate |
| `WorldComponent_Move(wc, trace, const kVec3 *delta, uint clip)` | `0x32a7b0` | Calls `0x219a40`, target = origin + delta (no time scaling) | candidate |
| `kexTurokGame` time scale getter (vtable `+0x230`) | `0x240d20` | Returns `game+0x1fe4c` (1.0 normally) | candidate |

Names in this table are ours unless a string in the binary gives them.

## Vtables

From `vendor/<build>/analysis/rtti.tsv`; see [classes.md](classes.md).

| Class | Vtable RVA | Virtuals | Status |
|---|---|---|---|
| `kexTurokGame` | `0x89c7f8` | 74 | confirmed (RTTI) |
| `kexPuppet` | `0x8b38f0` | 36 | confirmed (RTTI) |
| `kexEnemyAIComponent` | `0x8a7188` | 20 | confirmed (RTTI) |
| `kexPathComponent` | `0x8a9560` | 21 | confirmed (RTTI) |
| `kexPlatformComponent` | `0x8a98f8` | 20 | confirmed (RTTI) |
| `kexActor` | `0x898d58` | 36 | confirmed (RTTI) |
| `kexModeStateComponent` | `0x8a8fd8` | 21 | confirmed (RTTI) |
| `kexGameModeDM` | `0x8ab210` | 40 | confirmed (RTTI) |
| `kexPickup` | `0x89eab0` | 36 | confirmed (RTTI) |
| `kexWeaponPickup` / `kexAmmoPickup` / `kexHealthPickup` / `kexLifeForcePickup` / `kexInventoryPickup` / `kexFlashLightPickup` / `kexFragTagPickup` | `0x89ebd8` / `0x89e738` / `0x89e988` / `0x89ed00` / `0x89e860` / `0x89e4e8` / `0x89e610` | 36 | confirmed (RTTI) |
| `kexGeneratorComponent` | `0x8a89a0` | 20 | confirmed (RTTI) |

## Data

| Name | RVA | Evidence | Status |
|---|---|---|---|
| `mgr` (multiplayer/lobby manager pointer) | `0xc65b08` | Lazy singleton read by `0x35a340`, `0x36f460`, `0xa3ef0`; `+0x44` local slot count, `+0x48` flags, `+0x4c` state, `+0x110` lobby driver | candidate |
| `g_cmdSystem` | `0xb96e08` | `void *` to the command system (`0xc87a70`); head `+0x10040`, tail `+0x10048`, argc `+0x28`, argv `+0x2c` | confirmed (run: pointer = base+`0xc87a70`; `bot` linked at the tail and dispatched) |
| Platform mutex object / command mutex handle | `0xb05fb8` / `0xc66630` | vtable `+0x50` create, `+0x58` lock(obj, h, 0), `+0x60` unlock(obj, h); same sequence in `Cmd_Argc` | confirmed (our link took and released it, no deadlock) |
| Platform app object (`kexPlatformAppSDLWindows`) | `0xb05ec0` | vtable `+0x160` `Print(this, const char *)`, `+0x168` `PrintColor`, `+0x170` `Warning`; `help` calls `+0x160` | confirmed (`bot` output shown in the console, 2026-12-07) |
| `g_engine` (`kexEngineLocal`) | `.data` `0xb96470` | ctor `0x7b9a0` stores vtable `0x842e78` | candidate |
| `g_game` (`kexTurokGame`) | `.data` `0xba3ae0` | ctor `0x240eb0` stores vtable `0x89c7f8` | candidate |
| `g_game.curLoop` | `.data` `0xbb7cb8` (`game+0x141d8`) | `SetGameLoop` writes, Tick reads | confirmed (read each tic by our hook) |
| `g_game.paused` | `.data` `0xbb7c08` (`game+0x14128`) | Set when the in-game menu opens; selects slot 7 | candidate |
| `g_app` (`kexPlatformAppSDLWindows`) | `.data` `0xb05ec0` | atexit dtor `0x80acd0` restores `kexPlatformApp` vtable | candidate |
| `kexPlayLoop` vtable slot 4 | `.rdata` `0x89f868` | holds `0x281710` | candidate |
| `kexTurokGame` vtable slot 4 | `.rdata` `0x89c818` | holds `0x247700` | confirmed (hooked) |
| `user_svc` (local user/sign-in service pointer) | `0xb55000` | Vtable calls `+0x18` busy(slot), `+0x20` signed-in(slot), `+0x50` sign-in(slot), `+0x68` pump; set at run time | candidate |
| `g_world` (`kexWorldLocal`, static) | `.data` `0xb145a0` | Holds vtable `0x8a4fb0` in the file; regions `+0x68` (`0xb14608`), count `+0x74` (`0xb14614`), region sets `+0x50`, vertices `+0x38`, node tree `+0xd0` | candidate |
| Game object list head | `.data` `0xbb7bf0` | `{next, prev}`; node at `obj+8`, `node[2]` = obj; walked by `0x245920`, `0x30fdd0`, `0x20e400` ([ai.md](ai.md#finding-them)) | candidate |
| Class info `kexActor` / `kexPlatformComponent` | `.data` `0xb0b4b0` / `0xb14a40` | `{factory, id (run time), name, 0, parent}`; returned by vtable slot 0 (`0x220b60`, `0x30f360`) | candidate |
| Class info `kexPickup` / `kexWeaponPickup` / `kexAmmoPickup` / `kexHealthPickup` / `kexLifeForcePickup` / `kexInventoryPickup` / `kexPuppet` | `.data` `0xb10090` / `0xb10060` / `0xb0ff70` / `0xb0ffa0` / `0xb0ff40` / `0xb0ffd0` / `0xb1ba90` | Name pointer at `+0x10`; subclasses' parent `+0x20` = `0xb10090`, its parent `kexActor` `0xb0b4b0` | candidate |
| `SelectWeapon(kexPlayer *, int index)` | `0x3792e0` | Called by `weapon` `0x259210`, `weapnext` `0x2595a0`, fire handler `0x37a930`; checks count, MP/land/water flags; writes `+0x1b4` = index, `+0x1bc` = 10 | candidate |
| `Player_CreateWeapons(kexPlayer *)` | `0x285290` | `pWeapon.cpp` asserts; entry `i` from weapon def `i`; parses `allowUnderwater`/`allowLand`/`allowMultiplayer` into weapon `+0x31a`, `slot` into `+0x334` | candidate |
| Weapon slot lists | `.data` `0xb550e0` | 12 pointers to `int` lists ending in -1; read by `weaponslot` `0x259c2e` | candidate |
| Multiplayer flag | `.data` `0xbb7c09` | u8; gates `allowMultiplayer` (0x4) in `0x3792e0`, `0x37a930`, `0x2595a0` | candidate |
| Posture def parser | `0x2827c0` | `frontspeed` +0, `backspeed` +4, `sidespeed` +8, `bobspeed` +0xc, `viewHeight` +0x10 (44), `minPitch` +0x14 (-90), `maxPitch` +0x18 (90), `turnFactor` +0x1c (1); copied to puppet `+0x458` (Look reads `+0x46c..+0x474`, movement `+0x458`/`+0x45c`/`+0x464`) | candidate |
| Region flag names (editor table) | `.data` `0x9f3fb0` | 32-byte records `{u32 category, char *name, u32 bit, u32 word}`; word 1 = set `+0`, word 6 = set `+4` (category 0x1xx) / `+6` (0x2xx); [ai.md](ai.md#region-and-set-flags) | candidate |

## Structures

Record a layout as a table of offset, size, type, meaning and evidence per field.

| Struct | Size | Layout | Evidence | Status |
|---|---|---|---|---|
| Pathfinder (`m_pathFindStat` owner) | 0x1af0 | [ai.md](ai.md#route-search) | AI fields resume at `+0x1bd8` = `0xe8 + 0x1af0`; crossing state `+0x19d8` spans 0x118 (`0x210c50`) | candidate |
| Region | 0x188 | [ai.md](ai.md#regions) | Region loader `0x2b3250`; index = `(r - *0xb14608) / 0x188` everywhere | candidate |
| Path link | 0x20 | region, parent link, depth, cost, index | Expand `0x2f20d0` writes `+0`, `+8`, `+0x10`, `+0x14` | candidate |
| `kexPlatformComponent` | 0x140 | [ai.md](ai.md#kexplatformcomponent) | Property registrations `0x30db70`..`0x30edf0`; save/load `0x30f450`/`0x30f690` | candidate |
| `kexActor` component slots | | `+0x170` array, `+0x17c` count; `+0x188` world .. `+0x1b0` platform, `+0x1b8` mode state ([ai.md](ai.md#finding-them)) | `0x2224b0` | candidate |
| `CF_*` clip flags | u32 | [ai.md](ai.md#route-search) | Script enum `EnumClipFlags` values (`r9d` at each registration, `0x29d3f7`...) | candidate |
| `kClipInfo` (trace result) | 0x88 | [ai.md](ai.md#line-of-sight-hitscan) | Script type `kClipInfo` (size `r8d` 0x88 at `0x2949de`), properties at `0x294b35`, `0x296da1`..`0x296f2d`; init in `0x329bd0` | confirmed (run 2026-12-07: bots see each other eye to chest with clip 0x10400, result 0 or 4, and walls hide them) |
| `kexPickup` and subclasses | 0x278 (base) | [items.md](items.md#what-it-gives): `+0x220` sound, `+0x248` message, `+0x270` callout, subclass fields from `+0x278` | Def parsers above; save/load slots 4/5 (`0x279380`/`0x2793f0`) | candidate |
| `kexGeneratorComponent` | | [items.md](items.md#respawning) | Property registrations `0x2ff2a0`..`0x2ff7b0` | candidate |
