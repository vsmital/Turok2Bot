# AI navigation

Build 22373491. How `kexEnemyAIComponent` finds and follows a route through the level's regions, and what a DLL needs to do the same for a player puppet. Entries are `candidate` (Ghidra and capstone reads) except where a run is cited. RVAs and evidence are in [symbols.md](symbols.md).

## Regions

A level's walkable space is a mesh of **triangles** (regions), held by the static world object `g_world` (`kexWorldLocal`, `.data` `0xb145a0`): regions at `world+0x68` (stride 0x188), count `world+0x74`, region sets at `world+0x50` (stride 0x60), vertices at `world+0x38` (stride 0x10). Built by the region loader `0x2b3250` from the map file's 18-byte records (set index, flags, 3 vertex indices, 3 neighbour indices; [formats](formats.md#levels)).

| Region off | Type | Meaning |
|---|---|---|
| `+0x18` | ptr | region set (`world+0x50` + set·0x60); set `+0` u32 flags, `+4` u16 area flags, `+6` u16 more flags, `+0x10` float ([flags](#region-and-set-flags)) |
| `+0x20` | u16 | region flags (from the file record `+2`; bit meanings as set `+0` low 16 bits, [flags](#region-and-set-flags)) |
| `+0x28`, `+0x30`, `+0x38` | `float *` | the 3 vertices (`x, y` position, `z` floor height, `w` ceiling height); centroid = mean of `x, y, z` |
| `+0x40` + i·0x28 | edge | edge i: 2D endpoints, direction, inward normal at `+0x10/+0x14` |
| `+0xb8` + i·8 | `region *` | neighbour across the edge from vertex (i+2)%3 to vertex i; null = wall (or a sector bridge). Edge order confirmed by run 2026-12-08 (City-4 regions 44->125, 26->2: shared vertices) |
| `+0xd0` + i·0x10 | plane | edge plane i |
| `+0x100` | plane | floor plane `nx, ny, nz, d` (from `x, y, z`); `Region_FloorZ` `0x20e9d0` |
| `+0x110` | plane | ceiling plane (from `x, y, w`); `Region_CeilZ` `0x219e80` |
| `+0x120` / `+0x12c` | `kVec3` | bounding box min / max |
| `+0x144` | int | non-zero when sector bridges are linked here (crossing test calls `0x21a690`) |

Neighbours are the only links the route search follows; sector bridges (`LinkSectorBridges`) are seen only by the crossing test.

## Finding a region

- `World_FindRegion(world, region *exclude, const kVec3 *pos)` = `g_world` vtable slot 10 (`+0x50`, `0x2ba4d0`): walks the world's node tree (`world+0xd0`) to the regions under `pos` (2D point-in-triangle, `0x20ea60`), picks the one whose floor is closest below `pos.z`; if none and `exclude` is null, falls back to the region with the nearest centroid. Only null when the level has no regions.
- Script `FindClosestRegion(const kVec3&)` is `0x2941c0`: `World_FindRegion(&g_world, 0, pos)`, returns the index or -1.
- Script `kWorldComponent::GetNearPositionAndRegionIndex(pos, out, clip = CF_NEARREGIONTEST)` is `0x32b030` -> `0x32af10(wc, pos, out, clipFlags)`, which returns a `region *` reachable from the component's current region and the nearest valid point.
- An actor's current region is its world component's `+0x68` (`puppet+0x188`).

None of these lock anything; they run on the game thread inside the world tick, as our `Tick` hook does.

## Route search

The pathfinder is a 0x1af0-byte object embedded in `kexEnemyAIComponent` at `+0xe8` (a second one at `+0x1f78`). No vtable, no global state other than `g_world`.

| Pathfinder off | Type | Meaning |
|---|---|---|
| `+0x00` | `kexActor *` | actor, held (refcount `+0x60`) only during a search |
| `+0x08` | `region *` | start region (actor's) |
| `+0x10` | `kVec3` | actor origin |
| `+0x20` | `region *` | `m_pathFindStat.pTargetRegion` |
| `+0x28` | `kVec3` | goal position |
| `+0x34` / `+0x40` | `kVec3` | search box min / max: origin ±5120, grown to the target region's box |
| `+0x50` | link[200] | `m_pathFindStat.links[PATH_FIND_MAX_LINKS]`, 0x20 each: `+0` region, `+8` parent link, `+0x10` int depth, `+0x14` float cost, `+0x18` u8 index |
| `+0x1950` | `link *` | `pNextLink` |
| `+0x1958` | int | links used |
| `+0x1960` | `link *` | best link reaching the start region |
| `+0x1968..+0x1980` | bitmask | visited regions (sized to the region count) |
| `+0x1988` | `kVec3` | **result point** |
| `+0x1998` | `region *` | **result region** |
| `+0x19a0` | uint | clip flags of the search |
| `+0x19a8..+0x19b8` | | path-node (`kexPathComponent`) following state, not used by the region search |
| `+0x19c0` | array | open queue of `{link *parent, region *}` |
| `+0x19d8` | 0x118 bytes | crossing-test state (ctor `0x210c50`) |

- Constructor `PathFinder_ctor(pf)` `0x2d1ee0`; destructor `0x2d1f90` releases the held actors and frees the queue and bitmask (engine heap).
- `bool PathFinder_FindPath(pf, kexActor *actor, const kVec3 *goal, region *goalRegion, uint clipFlags)` `0x2f29b0` (`__fastcall`, fifth argument on the stack):
  - returns 0 if the actor has no world component or no start region can be found;
  - copies `goal`/`goalRegion` into the result; returns 1 at once if the actor's world component has `WCF_ON_PLATFORM` (`wc+0xd0 & 4`) or its region is `goalRegion`;
  - otherwise searches backwards from `goalRegion` to the start region (`PathFinder_Expand` `0x2f20d0`: FIFO over neighbours, cost = summed centroid distances, pruned by the box, the visited mask and the best cost so far, at most 200 links); each step must pass the crossing test `0x21da70` (`0x21a7d0`) with `clipFlags`;
  - no route: returns 0. Route found: returns 1; when the route is longer than two regions the result becomes the **centroid of the next region** after the start, else it stays the goal.
- So one call yields one waypoint, not a full path. The AI repeats it every think.

`clipFlags` are `CF_*` values (script enum `EnumClipFlags`); the region-set flags they gate:

| CF bit | Blocks a crossing when |
|---|---|
| `CF_NOENTERWATER` 0x8 / `CF_NOEXITWATER` 0x10 | entering / leaving a water region (region flag 0x1 without set flag 0x20000000 Shallow Water) |
| `CF_IGNOREBLOCKERS` 0x2 clear | target region flags `& 6 == 2` |
| `CF_ALLOWRESTRICTEDAREAS` 0x4000 clear / `CF_NOEXITRESTRICTEDAREAS` 0x1000000 | entering / leaving set flag 0x1000 |
| `CF_ALLOWPLAYERRESTRICTED` 0x2000000 clear / `CF_NOEXITPLAYERRESTRICTED` 0x4000000 | entering / leaving set `+6` flag 0x2 (Block Players) |
| `CF_NOENTERLAVA` 0x8000000 / `CF_NOEXITLAVA` 0x10000000 | entering / leaving set flag 0x400000 |
| `CF_NOENTERSWAMP` 0x20000000 / `CF_NOEXITSWAMP` 0x40000000 | entering / leaving set `+4` flag 0x80 (Swamp) |
| `CF_CHECKLINKEDBRIDGES` 0x8000 | needed to cross into a bridge region (flag 0x20) |

Height is judged only through wall regions and ceilings; see [Crossing test](#crossing-test). The search tests each crossing in the reverse of the walking direction, so one-way conditions (drop-offs, exit-only flags) are judged backwards.

`CF_CHARACTER` = 0x2a029009, `CF_NEARREGIONTEST` = 0x20cc067. The AI passes its `+0x1de4` (its anim track component's `MovementClipFlags`, `+0x1a8` -> `+0xec`), plus `CF_WALKWALLS` 0x40000 when `+0x1c68` is 1. A puppet's own clip flags are `kMovementComponent::ClipFlags` (`puppet+0x190` -> `+0xa0`).

## Region and set flags

Names from the editor's flag table (`.data` `0x9f3fb0`, 32-byte records `{category, name, bit, word}`); each bit the crossing test reads agrees with its name. Set `+0` is the full u32; region `+0x20` uses the same bits in its u16.

| Bit (region `+0x20` / set `+0`) | Name | Read by the crossing test as |
|---|---|---|
| 0x1 | Water | water region (`CF_NOENTERWATER`/`CF_NOEXITWATER`) |
| 0x2 / 0x4 | Block / Door (Opened) | blocker unless opened (`& 6 == 2`, `CF_IGNOREBLOCKERS`) |
| 0x8 | Wall | wall (cliff) region, unless 0x2000 |
| 0x10 | Climb | climbable wall (`CF_ALLOWCLIMB`, `WCF_AT_CLIMBING_SURFACE`) |
| 0x20 | Bridge | sector bridge (loader links regions whose region and set both carry it) |
| 0x40 | Ceiling | ceiling test (`CF_COLLIDECEILING`) |
| 0x80 / 0x100 | Crawl / Enter Crawl | need `CF_ALLOWCRAWL` 0x100 |
| 0x200, 0x800 | Hidden, Leap Of Faith | not read |
| 0x1000 | Restricted | set `+0` only, restricted-area flags |
| 0x2000 | Slope Test | wall iff floor normal z <= 0.5, instead of bit 0x8 |
| 0x4000, 0x8000 | Death Pit, Mapped (loader sets it from the save's map mask) | not read |
| 0x10000..0x80000 | Tremor, Whispers, Teleport, Damage | not read |
| 0x100000, 0x200000 | Draw Sky, Teleport Air | not read |
| 0x400000 | Lava | lava (`CF_NOENTERLAVA`/`CF_NOEXITLAVA`) |
| 0x800000, 0x1000000, 0x2000000 | Whispers Collected, Anti-Gravity, Ladder | not read |
| 0x20000000 | Shallow Water | cancels Water for the water test |
| 0x40000000 | Draw Sun | not read |

Set `+4` (u16): 0x1 Poison Water, 0x2 River of Souls, 0x4 Cave, 0x8 Cavern, 0x10 Falling, 0x20 Spikes, 0x40 Quicksand, 0x80 Swamp (read), 0x100..0x400 Current (CW/CCW), 0x800 Camera Apply Air, 0x1000 Jumppad, 0x2000 Orient Camera, 0x4000 Allow Player Control, 0x8000 Stay In Current. Set `+6` (u16): 0x1 Quick Warp, 0x2 Block Players (read), 0x4 No Damage AI, 0x8 Dismount Area, 0x10 Jumppad Whispers, 0x20 Secret, 0x40 Local Teleport, 0x80 Mission Teleport, 0x100 One-Way Bridge. No bit marks a lift or a jump link.

`CF_*` values (registration `0x294460`): 0x1 CLIPEDGES, 0x2 IGNOREBLOCKERS, 0x4 DROPOFF, 0x8 NOENTERWATER, 0x10 NOEXITWATER, 0x20 NOCLIPSTATICS, 0x40 NOCLIPACTORS, 0x80 ALLOWCLIMB, 0x100 ALLOWCRAWL, 0x200 COLLIDECORPSES, 0x400 NOBACKFACECULLING, 0x800 COLLIDEWATER, 0x1000 USEWALLRADIUS, 0x2000 GREASESLIDEOBJECTS, 0x4000 ALLOWRESTRICTEDAREAS, 0x8000 CHECKLINKEDBRIDGES, 0x10000 POLYCOLLISION, 0x20000 TRACKGROUND, 0x40000 WALKWALLS, 0x80000 TESTONLY, 0x100000 COLLIDECEILING, 0x200000 COLLIDEFLOOR, 0x400000 COLLIDEJOINTS, 0x800000 CANLANDONOBJECTS, then the 0x1000000..0x40000000 exit/enter flags above, 0x80000000 EXPANDJOINTNODES. `CF_SIMPLE_OBJECT` = 0x28308045 (the puppet's value) has DROPOFF and COLLIDECEILING; `CF_CHARACTER` has neither. `WCF_*`: 0x1 NONSOLID, 0x4 ON_PLATFORM, 0x8 NO_CLAMP_TO_FLOOR, 0x10 ON_WATER, 0x20 UNDER_WATER, 0x40 ABOVE_WATER, 0x80 IN_SHALLOW_WATER, 0x100 IN_ANTIGRAVITY, 0x200 AT_CLIMBING_SURFACE, 0x400 ON_CROUCH_ENTEREXIT, 0x800 ON_CROUCH, 0x1000 JUST_ENTERED_DEATH_REGION, 0x2000 TRACK_GROUND. `EAIGF_*` (AI general flags): 0x1 CLIMBUP, 0x2 DROPOFF, 0x4 ENTERWATER, 0x8 EXITWATER, 0x10 ENTERLAVA, 0x20 EXITLAVA, 0x200 ENTERRESTRICTED, 0x400 EXITRESTRICTED, 0x800 ENTERSWAMP, 0x1000 EXITSWAMP, 0x2000 ENTERCROUCH, 0x4000 EXITCROUCH.

## Crossing test

`PathFinder_Expand` dequeues region R, and for each neighbour N of R that is not visited and lists R back as a neighbour, calls `Region_CanCross(state, actorWC, R, i, &pf+0x10 (actor origin), clip)` with i the edge of R towards N. `0x21da70` stores the actor origin, `pt` = centroid of R, `dir` = `pt` − origin, `wc+0xe0` (height; player def 92.16) and `wc+8` (owner), then `Region_CrossEdge(state, R, i, &pt)` `0x21a7d0` judges the step **R → N**, i.e. against the walking direction N → R. Its tests, in order (T = N, or a region from a linked bridge):

1. Restricted, Block Players, Swamp, Lava enter/exit pairs; Block without Door; Water enter/exit (Shallow Water excluded).
2. Ceiling: T has 0x40 and `CF_COLLIDECEILING`: blocked when `CeilZ(T, pt) − pt.z − height < 0` and `FloorZ(R) <= CeilZ`.
3. Crawl: T has 0x80 or 0x100 and no `CF_ALLOWCRAWL`: blocked.
4. Wall logic, where "wall" = flag 0x8, or floor nz <= 0.5 with 0x2000. The "from" side is the **actor's current region** (`wc+0x68`), not R:
   - T not a wall: **allowed, whatever the floor heights**. There is no step-height or drop-height test between floor regions.
   - from and T both walls: allowed (with `CF_ALLOWCLIMB`, Climb → non-Climb is blocked while the actor is below `FloorZ + 1.024`).
   - from floor, T wall: blocked only if T is steeper than the actor's floor, T's highest vertex z >= `pt.z + 0.05` and `dir`·T's floor normal (2D) < 0 (walking into the face); then, without `CF_DROPOFF`, blocked if that dot >= 0 (stepping off the face). `CF_WALKWALLS`, or `CF_ALLOWCLIMB` on a Climb wall within 40° (0.698 rad) of the owner's yaw, waive the first block.
5. Constants: 1.024 (`0x93b6ac`), 0.05 (`0x93b50c`), slope 0.5 (`0x93b5d8`), 40° (`0x93b610`).

Consequences for a walker:

- Going **up** a wall: the search sees U → W with `pt` = centroid of the upper region U, whose z normally equals the wall top, so the "rises above" block does not fire; with `CF_DROPOFF` the step is then allowed, without it the dot is < 0 (the walker is below, `dir` points into the face) and it is allowed too. So routes climb walls a walker cannot.
- Going **down** a wall is blocked only without `CF_DROPOFF` (the puppet's 0x28308045 has it).
- Regions linked as neighbours across a height step without a wall region between pass with no test at all.
- Results depend on the actor's origin and current region (`dir`, "from" wall-ness), so two positions a few units apart can get different routes.

## Line of sight (hitscan)

`candidate` (capstone and Ghidra reads) unless a run is named. Runs (2026-12-08): the enumeration below finds 4 teleporter regions on Lair of Oblivion and 6 on City-4, each with its warp point, and 4 jump pad regions on Escheria and 2 on City-4; on Escheria a bot rode jump pad region 287 from z -307 to the floor at 1 (jump pad flag, landing point: `confirmed`). Script `kWorldComponent::HitScan` `0x329bd0` is the engine's segment trace, the same core (`Clip_Trace` `0x220290`) the AI's can-see-target `0x2efda0` uses.

- `void HitScan(kexWorldComponent *wc, kClipInfo *out, const kVec3 *start, const kVec3 *end, uint clip, float radius)`: `rcx`, `rdx`, `r8`, `r9`, `[rsp+0x28]`, `[rsp+0x30]` (float in the stack slot); `al` = hit. It fills `out` itself, then traces with `wc+0x120` as state, `wc+0x68` as start region and `wc+8` (owner) as the actor to ignore. Use the bot puppet's `+0x188`.
- `Clip_Trace` directly needs a constructed 0x118-byte state (`0x210c50`, freed by `0x210b40`); the start region may be 0 with `CF_POLYCOLLISION` (`0x385098`, `0x3b0de8` pass 0). Returns `out->clipResult != 0`.
- With `CF_POLYCOLLISION` (0x10000) it tests static-mesh triangles (`g_world+0x80`), actor joints (`CF_COLLIDEJOINTS`) and actor boxes; without it, region walls, ceilings (`CF_COLLIDECEILING`), edges (`CF_CLIPEDGES`) and actor boxes. `CF_COLLIDEFLOOR` 0x200000 adds the end-region floor in both.
- Engine flags: AI sight and the two player-visible tests `0x2da140`/`0x2da410` 0x10400 (`POLYCOLLISION|NOBACKFACECULLING`, actors included); world only: 0x10040 (`|NOCLIPACTORS`, `0x385098`) or 0x10060 (`0x3b0de8`, clear when it returns 0). `CF_NOBACKFACECULLING` makes triangles two-sided (`0x21dfb0` tests 0x400).
- AI eye: owner origin z + `wc+0xe8`, at least `wc+0xf8`, + `wc+0xe0` x const `0x93b634`; target the same with its own world component. Visible iff result 4 and `out+0 -> +8` is the target.

Run 2026-12-07 (bots, `src/dll/fight.c`): `HitScan(bot wc, &info, eye, chest, 0x10400, 0)` with eye = origin z + puppet `+0x468` (100 standing) and the target's chest at 0.6 of its view height; seen when the result is 0 or 4 with the hit actor the target. Bots spotted each other within 2 s of joining and lost each other behind walls (they then chased the last-seen point).

| `kClipInfo` off | Type | Meaning |
|---|---|---|
| `+0x00` | `kexWorldComponent *` | `pContactCollider` (hit actor's; actor = `+8`) |
| `+0x10` | `region *` | start region |
| `+0x20` | ptr | static mesh instance hit |
| `+0x30` | int | `contactRegion` (-1) |
| `+0x38` | ptr | edge hit (result 3 from `Clip_Edges`) |
| `+0x48` | `kVec3` | `vInterceptVector`: hit point, `end` when clear |
| `+0x54` | `kVec3` | water entry point (with `bHitWater`) |
| `+0x60` | `kVec3` | `vContactNormal` |
| `+0x6c` | float | `fraction`, 1.0 when clear |
| `+0x70` | uint | `clipResult`: 0 none, 1 floor-like (static mesh with dominant z normal, or `CF_COLLIDEFLOOR`), 2 ceiling, 3 wall, 4 actor |
| `+0x74` | int | `impactType` (surface material `+0x228`) |
| `+0x78` / `+0x7a` | int16 | `wBoneID` / `wBoneType` (-1) |
| `+0x7c` | bool | `bHitWater` (`CF_COLLIDEWATER` 0x800) |
| `+0x80` | ptr | surface hit |

## Reading a route

After a successful search `pf+0x1960` is the start region's link; following `link+8` (parent) to null walks start → goal (`link+0` region, `+0x10` depth from the goal, `+0x14` cost). `FindPath` sets the result to the parent's centroid only when depth > 2. No global, static or per-actor state is read or written by `FindPath`, `Expand`, `Region_CanCross` or `World_FindRegion` (all state is in the pathfinder object; the actor is only ref-counted at `+0x60` and released before returning), so the same inputs give the same answer: a different result means the actor's origin, `wc+0x68` region, `wc+0xd0` flags (`WCF_ON_PLATFORM` returns 1 at once), `wc+0xe0` or the goal region changed.

## Lifts, jumps and climbing (partial)

- Lifts are actors with `kexPlatformComponent` (`platformComponent.cpp`, functions `0x30dae0`..`0x312c70`); no region or set bit marks a lift. An actor standing on one has `WCF_ON_PLATFORM`, and `FindPath` then returns the goal without searching. Details in [Lifts](#lifts) below.
- The AI's climb and drop abilities are per-enemy `EAIGF_CLIMBUP` / `EAIGF_DROPOFF`; where they set `CF_ALLOWCLIMB` / `CF_DROPOFF` and whether the AI ever jumps was not traced (`Climb up` string in `0x2e4140`).
- Player modes are registered by `0x37e2f0` (`MODE_MovementTick`, `MODE_GroundCrouchTick`, `MODE_ClimbTick`, `MODE_JumpTick`, `MODE_GroundLand`, ...); the climb state relates to region flag 0x10 and `WCF_AT_CLIMBING_SURFACE` 0x200 (crossing test); its entry condition and inputs were not traced. Ledge grabbing (`g_ledgeGrabbing`) is always on in multiplayer. Player jump speeds: def `jump.minSpeed` 9.5744, `jump.maxSpeed` 21.2992.

## Lifts

All `candidate` (Ghidra and capstone reads of build 22373491, no run).

### Finding them

- Every `kexGameObject` is on one intrusive list, head node at `.data` `0xbb7bf0` (`{next, prev}`): the ctor `0x25aaa0` links the node at `obj+8` (`+8` next, `+0x10` prev, `+0x18` = obj) at the tail; `obj+0x64` is a unique id. Walk `n = *(0xbb7bf0); while n != &head: obj = n[2]; n = n[0]` (as `0x245920` and the platform tick do). Particles are on it too.
- Is-a test: `ci = obj->vtbl[0](obj)` returns the class info (`+8` runtime id, `+0x10` name, `+0x20` parent); walk `+0x20` comparing `+8` with the id in `kexActor`'s class info (`.data` `0xb0b4b0`, id at `0xb0b4b8`).
- An actor holds its components in an array at `+0x170` (count `+0x17c`) and in typed slots filled by `AddComponent`'s attach `0x2224b0`: `+0x188` world, `+0x190` movement, `+0x198` render mesh, `+0x1a0` static mesh, `+0x1a8` anim track, **`+0x1b0` platform**, `+0x1b8` mode state, `+0x1c0` light, `+0x1c8` sun light. A component's `+8` is its owner.
- So: platform = `actor+0x1b0`, non-null; its vtable is `kexPlatformComponent` `0x8a98f8` (class info `.data` `0xb14a40`, factory `0x30f370`, size 0x140). Class ids are assigned at run time; compare vtables, not ids.
- Actor origin `+0x20`, yaw `+0x38`. Box used to link it into the world: the platform's oriented box when `+0x1b0` is set, else the static mesh's (`+0x1a0`, world box `+0xc0..+0xd4`), else origin ± max(`wc+0xd4`, `wc+0xdc`) (`0x32a2a0`).

### kexPlatformComponent

Properties (registration chain `0x30db70`..`0x30edf0`, name and offset in each `kexComponentProperty`):

| Off | Type | Property / meaning |
|---|---|---|
| `+0x10` | u8 | component active (tick returns when 0) |
| `+0x68` | u32 | `commonFlags`: 0x1 box bottom snaps to the region floor; 0x2 active at level start (else dormant, non-solid until triggered); 0x4 hide owner |
| `+0x6c` | int | `collisionType`: **0 region lift**, 1 cylinder, 2 box |
| `+0x70` / `+0x74` | float | `collisionRadius` / `collisionHeight` |
| `+0x78` / `+0x7c` | float | `collisionLength` (y half ×2) / `collisionWidth` (x half ×2) |
| `+0x80` | kVec3 | `collisionOffset` |
| `+0x8c` | u32 | `flags` (bits below) |
| `+0x90` | float | `trigDelayTime` |
| `+0x94` / `+0x98` | float | `horizDir` (yaw) / `horizDist` |
| `+0x9c` / `+0xa0` | float | `hoverAmplitude` / `hoverPeriod` |
| `+0xa4` | int | `motionStyle`: 0 eased `(1 − cos πp)/2`, else linear |
| `+0xa8` | float | `moveTime` |
| `+0xac` | float | `returnDelayTime` |
| `+0xb0` / `+0xb4` | float / int | `rotation` / `rotationType` |
| `+0xb8`, `+0xbc`, `+0xc0` | float | `specialDelay`, `specialSinkDist`, `specialSinkTime` (sinking platforms) |
| `+0xc4` | float | `startOffset` (initial progress) |
| `+0xc8` | int | `type` (hover style) |
| `+0xcc` | float | `vertDist` |
| `+0xd0` | float | **progress**, 0 = start, 1 = end |
| `+0xd8` | kVec3 | **base**: owner origin at init (`0x311640`); position at progress 0 |
| `+0xe4` | kVec3 | position computed this tick |
| `+0xf0` | kVec3 | sink/shake offset added to it |
| `+0xfc` | float | base yaw |
| `+0x108` | int | sink state 0..4 (`0x310000`) |
| `+0x110` | list | riders: nodes are world components' `+0x88`, node `[2]` = rider actor |

- Position (`0x3104f0`): `base + f(progress)·(sin(horizDir)·horizDist, cos(horizDir)·horizDist, vertDist)` + hover + sink offset, where `f` is `motionStyle`'s curve. **End point = base + that vector at progress 1.** The sin/cos pair matches the `atan2f(dx, dy)` yaw convention.
- State is the owner's `kexModeStateComponent` (`actor+0x1b8`): current mode `ms+0x7c`, time in mode `ms+0x90` (+0.25 per mode tick, `0x307bb0`). Modes, from the transitions the tick delegates make (`0x308530(ms, mode, 0)`):

| Mode | Meaning | Leaves when |
|---|---|---|
| 0 | waiting at start (`TrigDelayTick` `0x3121a0`) | start conditions hold for `trigDelayTime` → 1 |
| 1 | moving to end (`TriggerTick` `0x312260`, progress += 0.25 / max(`moveTime`, 1)); entering it fires `OnPlatformStart` (`0x312220`) | progress ≥ 1 → 2 |
| 2 | waiting at end (`ReturnDelayTick` `0x312310`) | return conditions hold for `returnDelayTime` → 3 |
| 3 | returning (`ReturnTick` `0x3123d0`, progress −= the same); entering it fires `OnPlatformReturn` (`0x312390`) | progress ≤ 0 → 0 |

- `flags` bits (names ours, from the tests): 0x2 occupied (set by a rider landing, cleared by the tick when the rider list is empty); 0x4 start latched / 0x8 return latched (by a trigger; cleared on mode entry unless 0x40 / 0x80); 0x10 start needs the latch; 0x20 return needs the latch; 0x100 start only when occupied; 0x400 start only when empty; 0x200 return only when occupied; 0x800 return only when empty; 0x4000 / 0x10000 move out only when occupied / empty; 0x8000 / 0x20000 move back only when occupied / empty; 0x400000..0x4000000 sink and shake behaviours. With none of the condition bits a platform cycles on its own.
- `OnTrigger` (`0x311280`, switch on the owner's trigger message `+0x8c`, `enumTrig` values): 1 start now (mode 1), 2 return now (mode 3), 3 deactivate and make non-solid, 4/5 activate, 6 activate + start latch, 7 activate + return latch, 8 hide.
- Footprint (`0x312500`, `0x312880`): local box `collisionOffset ± (radius, radius)` (type 1) or `± (width/2, length/2)` (type 2), z from offset.z to offset.z + `collisionHeight`, rotated about z by owner yaw + π, then moved to the owner origin; all-zero extents fall back to the render mesh bounds. Top at a point: `0x312bd0` (type 0: `Region_FloorZ` of the owner's region).

### Platforms and regions

- **Type 0 (region lift)** moves regions, not a solid. Each tick it writes the new height into the `z` of all 3 vertices of the owner's region and, flood-filling across neighbours, of every connected region with the **same region set** (`region+0` s16 = set index) (`0x30f1e0`); it recomputes floor planes only for regions with flag 0x2000 (`0x30f2e0` → `0x2b23e0`), and moves only `z` (horizontal travel is ignored for type 0). The owner must stand in a region (`pRegion != nullptr` assert). Flat regions read the new height at once, since floor z is solved from vertex 0 and the normal. No region flag, `+0x144` or bridge is touched.
- Vertices come from one shared pool, so a wall region sharing an edge vertex with the lift region deforms with it. Whether shafts share vertices (wall flattens when the lift is up) is **open**.
- Types 1/2 are solids over fixed regions: the regions under them never change.
- Riding (`0x32a7b0`, world component move, `worldComponent.cpp`): every move first clears `WCF_ON_PLATFORM`, the held platform actor `wc+0xc8` and the rider link (`0x32a000`); then, if the collision result names a platform whose top at the mover's xy is ≥ its floor `wc+0xf8` − 0.01, it sets `WCF_ON_PLATFORM`, `wc+0xf8` = that top and `wc+0xc8` = the platform's owner; if the mover is within 0.5 above it (`0x32a6d0`), it joins the rider list and sets flag 0x2. Only this function sets bit 4 (`or word [rbx+0xd0], 4` at `0x32ac0e`, the only such store in `.text`).
- The tick moves riders with the platform: type 0 sets their `z` to floor + Δz and, when rising, zeroes vertical velocity (movement `+0x8c`); types 1/2 move their origin by the platform's Δ (and turn them with `rotation`), then re-find their region with `World_FindRegion` (`g_world` slot 10). So a rider's region is always the region under it by the normal rule: on a type-0 lift, the lift's own region; on a type 1/2 platform, the floor region below.

### For a bot

1. After level start, walk the actor list; keep actors whose `+0x1b0` has vtable `0x8a98f8`. Per lift record type, flags, base, `vertDist`, horizontal vector, and its two ends `z0 = base.z`, `z1 = base.z + vertDist` (type 1/2 tops: add `offset.z + collisionHeight`). Type 0: lift set = `*(s16 *)(owner wc+0x68)`.
2. A route step **into or out of a region whose set is a type-0 lift set** involves the lift, whatever the floor heights (the crossing test ignores floor rises between non-wall regions, so a raised lift region links to both floors). A rise A → walls → B is served by lift L if a route region next to the wall run is in L's set (type 0) or inside L's footprint at the A end (type 1/2), and FloorZ(B) is near the end opposite A's height. Unusable when the needed start or return depends on a latch (0x10 / 0x20): only a trigger moves it.
3. Board when the lift is at A's end: mode 0 (or 2 if A is the far end) and its current height (type 0: `Region_FloorZ` of a lift region, or owner `+0x28`; else `z0/z1` by progress `+0xd0`) is within a step of FloorZ(A). Walk to the lift region's centroid (type 0) or the footprint centre `origin + R(yaw+π)·offset` (type 1/2), then stop steering while `WCF_ON_PLATFORM` is set and the mode is 1 or 3.
4. Step off when progress reaches the far end (mode changes to 2 or 0), then resume the route. If it occupies-to-start (0x100), it leaves `trigDelayTime` after boarding.

## How the AI follows it

- `kexEnemyAIComponent` `0x2ef8d0(ai, target)` picks the goal (target actor's origin and region, a path node, or the stored point `ai+0x1be0`/region `ai+0x1bf0`), calls `FindPath(ai+0xe8, owner, &goal, goalRegion, flags)`, and on success stores `ai+0x1bd8` = result z (raised when the result is outside the actor's region) and `ai+0x1bdc` = yaw to the result, `atan2f(dx, dy)` (`0x7c26e0`).
- Steering `0x2f0ab0` (every think): re-runs the search for the current target, then aims either at the result point `ai+0x1a70` directly (target mode 1) or at the owner's origin + wall radius (`wc+0xd8`) along `ai+0x1bdc`; the turn helper `0x2db180` writes the owner's yaw `+0x38`, limited by the turn rate. Forward motion comes from the movement animation, not from the path.

## For a bot

Everything `FindPath` touches on the actor is generic (`+0x20` origin, `+0x60` refcount, `+0x188` world component: `+0x68` region, `+0xd0` flags, `+0xe0`, `+0x08`), so a `kexPuppet` should do. Per bot: allocate 0x1af0 bytes (16-aligned), call `0x2d1ee0`; each few tics call `0x2f29b0(pf, puppet, &goal, World_FindRegion(&g_world, 0, &goal), clip)` on the game thread; on 1 steer towards `pf+0x1988` (yaw delta from `atan2f(dx, dy)` minus puppet `+0x38`, forward axis); on 0 pick another goal. Destroy with `0x2d1f90` before freeing, and never across a level change (the regions are reallocated).

## Teleporters

`candidate` (capstone and Ghidra reads) unless a run is named. Teleporters and jump pads are **region-set properties**, not actors: no trigger class exists (no teleport class in RTTI). Set offsets come from the editor's region-property panel `0x41aab0`, whose staging struct is set + 0x28c (its Water Height `+0x2ac`, Jump Pad Height `+0x2c0` and Jump Pad Time `+0x2e3` land on the fields the game code reads).

| Set off | Type | Editor name | Use |
|---|---|---|---|
| `+0` | u32 | flags | 0x40000 Teleport, 0x200000 Teleport Air |
| `+4` | u16 | flags | 0x1000 Jumppad |
| `+6` | u16 | flags | 0x40 Local Teleport (the only kind that works in MP); without it the game mode's level warp runs |
| `+0x28` | kVec3 | Jump Pad Position | jump pad landing point |
| `+0x34` | float | Jump Pad Height | arc height above the straight line |
| `+0x40` + i·2 | s16 | Arg 1..8 | Arg 3 (`+0x44`) = destination warp id |
| `+0x57` | u8 | Jump Pad Time | flight time, ×15 timer units |
| `+0x5c` | | Tag ID | |

| What | Evidence |
|---|---|
| Arming: the puppet's `OnEnterRegion` handler `0x384580` (delegate stored at `0x388a98`) sets puppet `+0x230 \|= 0x40` when the new region's set has 0x40000, puppet `+0x74` >= 8 and actor flags `+0x84 & 0x8000` are clear (`0x3847c8..0x3847ea`). `OnEnterRegion` fires only when the set index (region `+0` s16) changes (`0x384950`) | disasm |
| Firing: `kexPlayer` tick `0x37b310` (called by `kexGameModeNetwork` Tick, slot 9 `0x3343a0`), tail `0x37b5c3..0x37b66d`: puppet `+0x230 & 0x40`, `wc = puppet+0x188`, `wc+0xd0 & 4` clear (not on a platform), set of region `wc+0x68` has 0x40000, and on the floor (`0x32a6d0`: owner z − `wc+0xf8` <= 0.5) or set has 0x200000. Clears bit 0x40; with set `+6 & 0x40` calls `WarpToDestination(player, (s16)set+0x44, 1)`; otherwise `gm->vtbl[0xb8/8](gm, id, region)`, the empty `ret` `0x2a0f0` in every network mode (SP `0x33cda0`, level warp) | disasm; vtables `0x8ab0c8`, `0x8ab210`, `0x8acd40` slot 23 |
| `WarpToDestination(player, id, fx)` `0x37adb0`: first object on `0xbb7bf0` that is-a `kexActor` with type `+0x80` == 20001 (`kActor_WarpPoint`, `defs/common.txt`) and TID `+0x88` == id (id < 0: first actor of type 100, the SP start) and a world component `+0x188`; calls `Puppet_Teleport(puppet, actor+0x20, actor+0x38 yaw, actor wc+0x68, fx)`; returns 0 if none | Ghidra; TID accessor `0x22f320` (`lea rax,[rcx+0x88]`, script `int32 &TID()`) |
| `Puppet_Teleport(puppet, pos, yaw, region, fx)` `0x384950`: null region → `World_FindRegion`; `OnExitRegion`/`OnEnterRegion` on a set change; origin `+0x20` (region centroid if `pos` is outside it); `wc+0xf8/+0xfc` floor/ceiling; yaw `+0x38` wrapped; zeroes `+0x3c..+0x44`, `+0x494..+0x4a0`; fx spawns `particles/generic_teleport.particle`. Every MP `Respawn` uses it too | Ghidra; callers by `xref.py` |
| Jump pad start `0x382850(puppet, region)`, from `OnEnterRegion` (`0x3847f8`) and the ground state (`0x381895`): set `+4 & 0x1000`, puppet mode `+0x3a0` != 9; in a netgame (`.data 0xbb7c09` != 0) no gate (SP: set flags 0x800/0x20000 need inventory 0x111e/0x111f). `0x3822f0`: z − floor <= 1.024; stores region `+0x4b0`, start `+0x4b8`, timer `+0x4a8` = 0, yaw `+0x4c4` = `atan2f(set.x − x, set.y − y)`; mode `+0x3a0` = 9 | Ghidra |
| Jump pad flight `0x382530` (mode 9 in `0x387437`, `0x3878fc`): timer += 0.25 per call; f = timer / (set `+0x57` × 15); position = lerp(start, set `+0x28`, f), z + 4·(f − f²)·set `+0x34`, moved by `0x32a7b0` with clip 0x10e085; yaw turns toward `+0x4c4`; at f >= 1 mode 0. A fixed arc to a point, no launch velocity | Ghidra |

**Enumerating at load** (host, regions built): for each region `r` = `world+0x68` + i·0x188, i < `world+0x74`, `s = *(r+0x18)`:

- Teleporter: `*(u32*)s & 0x40000` and `*(u16*)(s+6) & 0x40`. The trigger area is every region of that set (group by `s`), entered from another set, standing on the floor unless `*(u32*)s & 0x200000`. Destination: walk `0xbb7bf0` (node `[0]` next, `[2]` object) for an is-a `kexActor` with `+0x68` clear, `*(int*)(o+0x80)` == 20001, `*(int*)(o+0x88)` == `*(s16*)(s+0x44)`, `*(o+0x188)` non-null: point `o+0x20`, yaw `*(float*)(o+0x38)`, region `*(*(o+0x188)+0x68)`. No match: the region does nothing.
- Jump pad: `*(u16*)(s+4) & 0x1000`: entering a region of that set on the floor flies the player to `s+0x28` (kVec3), peak `*(float*)(s+0x34)` above the line, in `*(u8*)(s+0x57)`×15 / 0.25 flight calls.

Runs (2026-12-08, Lair of Oblivion, `confirmed`): each pad is two regions of one set (165 and 851, 849 and 850, logged set pointers equal). Walking into a pad from another set fires it; walking from one half of a pad into the other does not; a player put down on the destination pad by the teleport is not sent on, and walking off it and back on fires it. The region the bot detector records lags one tic: Lair's south pad fired with the bot logged in region 843 beside it, so Harbor-9's set 0x40100040 regions were most likely the same. Arrival does not arm the pad: `WarpToDestination` calls `Puppet_Teleport` (`0x37ae87`), whose `OnEnterRegion` arms it, then clears the armed bit (`0x37ae93`, `and [puppet+0x230], ~0x40`); `0x384830` also clears it on leaving into a set without 0x40000 (`0x384931`), so only entering the set again arms it (disasm). Open: whether `0x382530` runs once per tic, and what puppet `+0x74` counts.

## Open

- Which `clipFlags` a puppet should pass (its movement component's value is unread; `CF_CHARACTER` is a guess to test), and whether the player's movement then crosses every edge the search accepts.
- Whether the player yaw uses the same `atan2f(dx, dy)` convention as the AI.
- Lifts ([Lifts](#lifts)): whether lift shafts share vertices with their wall regions; which `collisionType` the MP maps' lifts use; the mode-tick rate (time units of `moveTime` and the delays); a run reading `+0xd0`, `ms+0x7c` and the lift region's floor while a puppet rides. How the AI uses `EAIGF_CLIMBUP`/`EAIGF_DROPOFF`, and the player climb state's entry and inputs (see [Lifts, jumps and climbing](#lifts-jumps-and-climbing-partial)).
- How the player's own movement treats a neighbour edge across a height step (`0x21bf60` skips regions whose lowest vertex is more than half the height above the mover).
- H2 Whoa!: bots drop from the upper walkways into the ground floor, in and out of fights, though routes and strafes keep to the main area: 2 in 3 minutes with 3 bots (2026-12-08). Counting a wall's foot as a drop in `t2b_nav_drop` did not lower that.
- Solid props the region data does not show (City-4's walkway at (-222 620 258) and (-250 830 258), likely static meshes, which `Clip_StaticMeshes` collides with): bots still lose 2-5 s at each, and now and then one falls past the ledge guard. `HitScan` with `CF_POLYCOLLISION` (0x10000) traces static meshes and actors but no region walls (result 0 clear, 4 actor, else a mesh); stepping sideways when such a trace 48 units ahead at 56 units up hits (2026-12-08) never fired at these two props and stayed at 3-14 s stuck in 3 minutes of City-4 goals against 19 without it, roaming 9-11 s against 4-6: dropped.
- `PathTarget()` (`kAITargetInfo &`, method `0x293c00`) and the AI's target modes from `0x2ef320` were not traced further.

## Run (2026-12-07)

A bot puppet (local lobby, Rok Match, N64 Endangered Species) followed the host with a pathfinder of our own (`src/dll/nav.c`): construct, `FindPath`, read `pf+0x1988`, destroy, every 15 tics. It crossed from (873 20 0) to the host near (-1272 -866 0) in about 10 s through regions 0 -> 101 -> 46 -> 45, climbing to z 154 on the way. The puppet's movement clip flags were 0x28308045 and gave the same route as `CF_CHARACTER`. Steering by `atan2f(dx, dy)` minus puppet `+0x38` holds for players too. The result point only advances once the puppet is inside the next region, so a follower must walk through it, not stop at it.

## Runs (2026-12-07, N5)

- Route chain confirmed: from `pf+0x1960` along `link+8` the regions run start to goal with depth falling to 0 at the goal. To the ledge goal (220 -990 306) on N64 Endangered Species it runs over floor regions 0..25 and 143, then Wall regions 152 and 153 (flag 0x8), then 124, 145, 144, 123 on the ledge: the search climbs a wall, as the crossing test predicts.
- A bot on that route ping-pongs at floor level between regions 15 and 16 (result point the other region's centroid each time) until it gives up.
- Two searches in one tic, fresh pathfinder each, same puppet and goal: the first returned 1, the second 0. This contradicts the static reading (no shared state); open.
- Refusing routes by floor rise alone refused nearly everything; blocking the first rise of a route a bot gave up on blocked steps it walks, and did not reduce stuck time. Both dropped.
- N64 Endangered Species has no platform lifts: the object list (`0xbb7bf0`) held 572-585 objects and none had a platform slot (`+0x1b0`). Every object there also passed the `kexActor` is-a test; on other maps it separates them (PC City-5: 812 actors of 2127 objects).
- Its one vertical rise, near (216 -1060) from z 0 to 306, is a ladder: regions 158/159 flags 0x8018 (Wall, Climb), set 0x42100018 (Ladder 0x2000000), and the climbing puppet's world component has `WCF_AT_CLIMBING_SURFACE` 0x200. A walking bot climbs it with no extra input.
- Rule in use (`src/dll/nav.c`): a route whose floor rises more than 48 between floor regions across Wall regions is refused unless one of those walls is Climb (0x10) or Ladder (0x2000000). Over 5 minutes of roaming: 38 goals reached, 2 dropped, 9 refused, 2 s stuck, 84 000 travelled (without it: 23, 4, -, 32 s, 62 000).

## Runs (2026-12-07, all MP maps)

One bot roaming for 3 minutes per map (local lobby, Rok Match), rule above in use; logs in `out/runs/20261207-n5-maps/`.

| Map | Reached | Dropped (30 s / no route / climbs a wall) | Refused | Stuck s | Travelled |
|---|---|---|---|---|---|
| N64 Experimentata | 31 | 1 (0/1/0) | 0 | 3 | 44 074 |
| N64 Moonlit Mayhem | 23 | 3 (3/1/0) | 13 | 38 | 37 307 |
| N64 Vulcan's Forge | 16 | 13 (1/0/13) | 10 | 17 | 47 580 |
| N64 H2 Whoa! | 12 | 8 (4/1/4) | 20 | 45 | 33 111 |
| N64 Escheria | 28 | 8 (1/1/7) | 25 | 4 | 62 061 |
| N64 Mosh Crypt | 5 | 4 (5/0/0) | 31 | 6 | 69 368 |
| N64 Crazy Eight | 17 | 4 (0/0/4) | 1 | 4 | 57 271 |
| N64 Bullseye | 43 | 11 (1/4/8) | 36 | 16 | 42 984 |
| PC City-4 | 16 | 7 (2/3/2) | 17 | 6 | 46 140 |
| PC City-5 | 11 | 3 (2/1/0) | 1 | 5 | 51 394 |
| PC Marshes-5 | 21 | 7 (1/3/4) | 21 | 17 | 46 055 |
| PC Harbor-9 | 73 | 4 (0/5/0) | 0 | 1 | 7 543 |
| Caverns | 70 | 2 (0/1/1) | 29 | 3 | 51 333 |
| Lair of Oblivion | 11 | 2 (1/1/0) | 2 | 25 | 49 034 |

(Drop reasons are counted over the whole log, so they can exceed the 180 s total.)

- **Goals on walls.** The roam picked centroids of Wall regions too (Moonlit Mayhem region 161, flags 0x48, z 0/-614/-614). The route check compares floor regions only, so a route ending on a wall passed, and the bot pushed against it until the 30 s drop: every stuck spot on Moonlit Mayhem, H2 Whoa! and Vulcan's Forge had a Wall region as its next step. Goals are now never Wall regions; Moonlit Mayhem then gave 97 reached, 0 dropped, 7 refused, 3 s stuck, 47 237 travelled.
- **Harbor-9: no route out of the spawn room.** All accepted goals were regions 1045..1087 around (-4700 7100 307); goals outside it returned no route. Cause: the 200-link cap, below.
- **Mosh Crypt: thrown up and back.** On the way to goals near (-100 900 -305) the bot rose from z -252 to about 410 every 2 s for 30 s near (480 1540), above region 100 (flags 0x8040, set 0x40100040, floor z 311), and fell back each time. Something launches it there (a jump pad or a lift; no platform component on this map); the route runs through it and the bot never lands on the far side. Flag 0x8000 is unexplained.
- **Lifts.** Only PC City-5 has a `kexPlatformComponent`: actor id 66 at (-1894 -3072 512), `collisionType` 2 (box), `vertDist` 0, `horizDist` 0, `flags` 0x4000000, `moveTime` 15, `returnDelayTime` 15, cycling 1 → 2 → 3 on its own with no rider. With no travel it is no lift a bot can ride. The other 13 maps have none.

## Runs (2026-12-07, own planner)

- **`FindPath` reaches about 200 regions.** A bot at rest searched once per tic to each of the 400 regions nearest it by neighbour steps (`T2B_NAV_PROBE=400`, PC Harbor-9, from region 1366): 23 of the first 200 had no route (walls, bridges), and all 200 after them had none. The search expands from the goal and stops at `PATH_FIND_MAX_LINKS` (200) links, so on a finely meshed map it never reaches a start a few rooms away (Harbor-9 has 2291 regions). Confirmed.
- **Own planner** (`t2b_nav_plan`, `src/dll/nav.c`): A* over region neighbours (`+0xb8`, only edges listed both ways, as the engine requires), cost the 3D centroid distance. Refused: Block without Door, Crawl, Death Pit, Lava, set `+6` Block Players. A step into a Wall or steep region (normal z <= 0.5) that climbs is limited by `max_z(wall)` minus the floor (or the previous wall's lowest vertex); a step between walkable regions by the floor rise at the shared edge's midpoint. Up to 48 walks, up to 100 is a jump (cost + 256), more is refused; Climb or Ladder on either side allows any step; drops are free. The bot steers to the centroid of the next region a player stands on (past Wall regions, up to 5 ahead), holds jump 16 tics within 48 of a jump edge, re-plans after 30 tics off the next 32 path regions, and logs the regions it can reach each minute (`region N reaches M of K`; under 200 it also logs why each way out is refused, as `T2B_EXPLAIN=<region>` does for any region).
- **Jump.** A bot standing still and holding jump for 15, 30 or 45 tics rose 104.7 each time; for 1 tic, 7.3.
- **Teleporters.** No region or set flag marks them (Harbor-9's lie in regions with set 0x40100040, the same as the floor around them). A bot that moves more than 400 in one tic while alive records the region it was in as a teleporter to the region it is in; the planner then leaves that region only by that link (cost 64). Harbor-9's basin around (-5600 400 -614) has no other way out: regions 2171 and 2166 there both send a player to (-5673 6492 10).
- **Harbor-9**, 3 minutes from the spawn room (region 1080): the planner reaches 2051 of 2291 regions; first goal (z 614) in 6.6 s, up the ladder (regions 1233/1234, set Ladder, `WCF_AT_CLIMBING_SURFACE` set while on it); 9 reached, 2 dropped, 1 s stuck, 52 775 travelled (with `FindPath`: 73 goals inside the room, 7 543 travelled). From region 148 (a sunken spot at z 0 near (-8836 1330)) the only ways out are Wall regions 96-98 high, which need the jump.
- **N64 Endangered Species**, 3 minutes: the planner reaches all 160 regions; 36 reached, 0 dropped, 0 refused, 2 s stuck, 57 042 travelled.
- **Hazards.** N64 Vulcan's Forge's pits are regions with Damage (0x80000; set 0x40180000); the planner refuses them. The bot still fell in from the regions beside them (35 deaths in 3 minutes), so a bot that dies marks the route region it was in and the next one deadly, and the planner avoids both for the rest of the level: 2 deaths. The marks also close the only bridge, so reach falls from 421 to 95 regions. A combat death would mark its regions the same way.
- **Stuck** is now under 64 units of net movement over 3 s: a bot rocking between two regions reset the earlier per-second counters.
- **Teleporter regions** are left by walking to the point where the teleporter fired, not toward its destination.

## Runs (2026-12-07, planner on all MP maps)

One bot roaming for 3 minutes per map, as in the `FindPath` series above; logs `*-planner*.log` in `out/runs/20261207-n5-maps/`. Reach is the planner's count from where the bot stood at 180 s.

| Map | Reached | Dropped (30 s / no route / stuck) | Refused | Stuck s | Died | Travelled | Reach |
|---|---|---|---|---|---|---|---|
| N64 Experimentata | 5 | 4 (4/0/0) | 12 | 2 | 0 | 56 523 | 339 of 739 |
| N64 Moonlit Mayhem | 6 | 3 (3/0/0) | 0 | 21 | 0 | 40 870 | 311 of 325 |
| N64 Endangered Species | 33 | 0 | 0 | 3 | 0 | 54 829 | 160 of 160 |
| N64 Vulcan's Forge | 44 | 1 (0/1/0) | 141 | 5 | 2 | 56 633 | 95 of 421 |
| N64 H2 Whoa! | 40 | 0 | 136 | 4 | 0 | 69 258 | 49 of 265 |
| N64 Escheria | 13 | 4 (4/0/0) | 21 | 15 | 0 | 41 143 | 74 of 288 |
| N64 Mosh Crypt | 24 | 1 (1/0/0) | 17 | 7 | 0 | 61 844 | 150 of 265 |
| N64 Crazy Eight | 25 | 0 | 0 | 4 | 0 | 66 949 | 213 of 213 |
| N64 Bullseye | 26 | 0 | 0 | 5 | 0 | 62 757 | 218 of 218 |
| PC City-4 | 13 | 16 (1/0/15) | 206 | 91 | 0 | 34 345 | 130 of 1240 |
| PC City-5 | 10 | 1 (1/0/0) | 4 | 1 | 0 | 63 578 | 1556 of 2405 |
| PC Marshes-5 | 4 | 4 (4/0/0) | 0 | 1 | 0 | 54 426 | 924 of 1165 |
| PC Harbor-9 | 9 | 2 (1/1/0) | 12 | 4 | 0 | 58 419 | 2051 of 2291 |
| Caverns | 11 | 0 | 0 | 8 | 0 | 64 217 | 678 of 700 |
| Lair of Oblivion | 57 | 0 | 5137 | 7 | 0 | 23 812 | 7 of 866 |

- Goals now spread over the whole map, so fewer are reached on the large maps; the 30 s drops on Experimentata, Marshes-5 and City-5 come with 1-2 s stuck and over 54 000 travelled: routes longer than the timeout.
- **One-way drops.** On H2 Whoa!, Escheria and Lair of Oblivion the bot dropped into an area the planner cannot leave (49, 74 and 7 regions). H2's is enclosed by Wall regions rising 308. Lair's is refused partly wrongly: 525 (z 37/38/40) to 526 (z 11/38/37) reads "too high", although no point of 526 lies more than 1 above 525. Its 57 goals all lie inside those 7 regions.
- **Water.** On City-4 the bot sank to the floor of a pool (region 74, flag Water, floor -1536) whose way out is a Climb wall (region 15, set Ladder) up to -1229, and stayed motionless there for 90 s: the bot does not swim (fixed: [swimming](#runs-2026-12-08-swimming)).
- **Ladders.** On Moonlit Mayhem the bot stood at the foot of region 323 (flags 0x8058, set Ladder, 0 to 310) from 120 s on without climbing it (fixed: [climbing](#runs-2026-12-08-swimming)).


## Runs (2026-12-08, swimming)

Logs in `out/runs/20261208-swim/`.

- **Edge order.** Neighbour `i` lies across the edge from vertex (i+2)%3 to vertex i (City-4: region 44's link 2 shares its v1-v2, region 26's link 0 its v2-v0). The step test had measured edge (i, i+1), so ramps meeting a floor at their top read as "too high": City-4's start area reached 130 of 1240 regions, now 1123; Lair 809 of 866 (was 366).
- **Swimming.** In water (puppet mode 3 or 4) a bot pitches toward its next point, holds jump to rise when it lies above, and at the surface releases jump one tic and presses it to leave. On City-4 with goals alternating between the pool floor (-1536) and the floor above (`T2B_GOAL`), one bot made 29 trips in 4 minutes with no goal dropped; each climb out of the pool took 4-6 s. A 4-minute roam with 3 bots: stuck 24, 3 and 5 s.
- **Climbing.** Steering aimed past climb walls at the next floor, so bots met them up to 90° off and the engine's 40° gate refused the step. Bots now aim at the climb wall, square up to it within 96 units, slide along it toward its centre, tap jump after 20 tics without climbing, and never jump while climbing. With goals across each wall: Moonlit Mayhem region 323 (Ladder, 0 to 310), never climbed before, 82 goals in 3 minutes, about 2.6 s up; Lair region 288 climbed on the first approach (317 to 609 in 1.5 s), roaming 28 goals, 4 s stuck, none dropped (was 21, 21 s, 2); City-4 region 146 climbed every 4-6 s.
- **Climb walls (before the fix).** On Lair the bot stalled up to 15 s at the foot of Climb wall region 288 (flags 0x18, 317 to 625) before the stuck jump got it climbing; on City-4 Ladder wall region 146 (-307 to 0) cost three 30 s goal timeouts.
- **One-way drops.** At load the planner reads teleporters and jump pads from the region sets ([Teleporters](#teleporters)) and adds their edges, finds the largest strongly connected part of the step graph (the main area) and marks a region safe if it can reach it. Routes and combat strafes never step from a safe region into an unsafe one. Main areas: Lair 805 of 866, Escheria 252 of 288 (74 reachable before), City-4 1083 of 1240, H2 Whoa! 71 of 265.
- **Climb walls as floors.** A step off a steep region lands at its foot (`can_step` measures the rise from the wall's lowest vertex), and a puppet the engine places on a non-climbable wall above its foot is put on the floor beside it. Aiming past the next points stops at a climb wall.
- **Results, 3 minutes, 1 bot.** Lair 38 goals, 9 s stuck, 1 dropped; Escheria 25 goals, 4 s stuck, none dropped, never left the main area; City-4 5 goals, 3 s stuck, 3 dropped, all 30 s timeouts on routes of 35-53 regions (before: 5 goals in 4 minutes, 20 s stuck).
- **H2 Whoa!** (no teleporters or jump pads) still loses bots to the ground floor in fights, about 9 times in 3 minutes with 3 bots, with strafing off as well; they leave the upper walkways across their edges (sets 0x40100040 to 0x40100008). Left open.
- **Goal timeout.** A goal is dropped once its route has not shrunk for 15 s (or after 3 minutes), instead of after a fixed 30 s. City-4, 3 minutes: 7 goals, 2 dropped, 2 s stuck (5, 3 and 3 s before), routes of 39-52 regions finished in up to 26 s. Both drops were stalls: one at step 24 of 39, and one where the bot went up and down the ramp between regions 198 and 197 toward (-1331 -358 719), the goal dropped twice in the earlier run as well.
- **City-4 walkway and roof.** The rooftop item at (-1331 -358 719) was never reached. Two causes: (1) `World_FindRegion` takes the floor closest below the point, and a point resting on a floor can round to just under it: a goal typed at z 719 resolved to the ground region 241 below. Lookups now lift the point 8 units. (2) The way up is a 60-unit walkway at z 258 split lengthwise into two thin regions (197, 193) with a 258-unit drop beside it. A solid prop the region data does not show stands at about (-222 620): facing north and pressing forward, the bot stopped at y 595 and slid west 3.5 units a tic until it dropped off (per-tic trace, `T2B_TRACE_AT`). Region 193's centroid lies at that prop. On the roof the way from 564 into 571 is a 105-unit edge at the far end of two long thin regions, and heading for 571's centroid led back into 563.
- **Fixes.** Bots aim at the nearest point of the edge into the next floor region, kept 24 units off its ends, instead of its centroid, and when within 48 units of it aim at the next edge (one step only: edges meeting at a corner otherwise chain the aim far ahead). A ledge guard stops a bot whose motion would take it within 24 units over a floor more than a step down that is not on its route: it brakes against the motion and holds still half a second. A goal given up while the guard held the bot marks that crossing blocked for the level, and routes avoid it.
- **Results, 3 minutes, 1 bot.** City-4 with goals alternating between the rooftop item and the ramp foot: every goal reached, 19-30 s each (none before). City-4 roam: 9 goals, none dropped, 4 s stuck (7, 2 and 2 s before). Lair roam: 40 goals, 1 dropped, 5 s stuck (38, 1, 9 s); walls climbed.
- **Teleporters.** Every Lair pad sends to the other pad, so the planner, which sent a player on from every teleporter region, found no way off the far pad and refused every goal beyond it. It now plans over regions plus, for each teleporter region, an arrived state: a teleport arrives in that state, walking within the pad's set keeps it, and only entering the set from another set fires the pad ([Teleporters](#teleporters)). A bot spawned or teleported into a teleporter region plans from the arrived state, steering never aims past a wall back to the region the bot stands in, and a learned teleporter whose neighbour is a known one with the same destination is ignored. With goals on the two Lair pads one bot shuttled north to south in 1.7 s (off the pad's edge and back on) and back in 0.3 s (into the pad's other half); before, every such goal was refused. Roaming, 3 minutes: Lair 41 goals, 1 dropped, 4 s stuck; City-4 8 goals, 1 dropped, 6 s stuck, one teleporter taken, main area 1090 of 1240 regions (1083 before).
