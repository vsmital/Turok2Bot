# AI navigation

Build 22373491. How `kexEnemyAIComponent` finds and follows a route through the level's regions, and what a DLL needs to do the same for a player puppet. Entries are `candidate` (Ghidra and capstone reads) except where a run is cited. RVAs and evidence are in [symbols.md](symbols.md).

## Regions

A level's walkable space is a mesh of **triangles** (regions), held by the static world object `g_world` (`kexWorldLocal`, `.data` `0xb145a0`): regions at `world+0x68` (stride 0x188), count `world+0x74`, region sets at `world+0x50` (stride 0x60), vertices at `world+0x38` (stride 0x10). Built by the region loader `0x2b3250` from the map file's 16-byte records (set index, flags, 3 vertex indices, 3 neighbour indices).

| Region off | Type | Meaning |
|---|---|---|
| `+0x18` | ptr | region set (`world+0x50` + set·0x60); set `+0` u32 flags, `+4` u16 area flags, `+6` u16 more flags, `+0x10` float ([flags](#region-and-set-flags)) |
| `+0x20` | u16 | region flags (from the file record `+2`; bit meanings as set `+0` low 16 bits, [flags](#region-and-set-flags)) |
| `+0x28`, `+0x30`, `+0x38` | `float *` | the 3 vertices (`x, y` position, `z` floor height, `w` ceiling height); centroid = mean of `x, y, z` |
| `+0x40` + i·0x28 | edge | edge i: 2D endpoints, direction, inward normal at `+0x10/+0x14` |
| `+0xb8` + i·8 | `region *` | neighbour across edge i; null = wall (or a sector bridge) |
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

## Reading a route

After a successful search `pf+0x1960` is the start region's link; following `link+8` (parent) to null walks start → goal (`link+0` region, `+0x10` depth from the goal, `+0x14` cost). `FindPath` sets the result to the parent's centroid only when depth > 2. No global, static or per-actor state is read or written by `FindPath`, `Expand`, `Region_CanCross` or `World_FindRegion` (all state is in the pathfinder object; the actor is only ref-counted at `+0x60` and released before returning), so the same inputs give the same answer: a different result means the actor's origin, `wc+0x68` region, `wc+0xd0` flags (`WCF_ON_PLATFORM` returns 1 at once), `wc+0xe0` or the goal region changed.

## Lifts, jumps and climbing (partial)

- Lifts are actors with `kexPlatformComponent` (`platformComponent.cpp`, functions `0x30f370`..`0x312517`; script callbacks `OnPlatformStart`, `OnPlatformReturn`); no region or set bit marks a lift. An actor standing on one has `WCF_ON_PLATFORM`, and `FindPath` then returns the goal without searching. How the platform's position relates to the regions under it was not traced.
- The AI's climb and drop abilities are per-enemy `EAIGF_CLIMBUP` / `EAIGF_DROPOFF`; where they set `CF_ALLOWCLIMB` / `CF_DROPOFF` and whether the AI ever jumps was not traced (`Climb up` string in `0x2e4140`).
- Player modes are registered by `0x37e2f0` (`MODE_MovementTick`, `MODE_GroundCrouchTick`, `MODE_ClimbTick`, `MODE_JumpTick`, `MODE_GroundLand`, ...); the climb state relates to region flag 0x10 and `WCF_AT_CLIMBING_SURFACE` 0x200 (crossing test); its entry condition and inputs were not traced. Ledge grabbing (`g_ledgeGrabbing`) is always on in multiplayer. Player jump speeds: def `jump.minSpeed` 9.5744, `jump.maxSpeed` 21.2992.

## How the AI follows it

- `kexEnemyAIComponent` `0x2ef8d0(ai, target)` picks the goal (target actor's origin and region, a path node, or the stored point `ai+0x1be0`/region `ai+0x1bf0`), calls `FindPath(ai+0xe8, owner, &goal, goalRegion, flags)`, and on success stores `ai+0x1bd8` = result z (raised when the result is outside the actor's region) and `ai+0x1bdc` = yaw to the result, `atan2f(dx, dy)` (`0x7c26e0`).
- Steering `0x2f0ab0` (every think): re-runs the search for the current target, then aims either at the result point `ai+0x1a70` directly (target mode 1) or at the owner's origin + wall radius (`wc+0xd8`) along `ai+0x1bdc`; the turn helper `0x2db180` writes the owner's yaw `+0x38`, limited by the turn rate. Forward motion comes from the movement animation, not from the path.

## For a bot

Everything `FindPath` touches on the actor is generic (`+0x20` origin, `+0x60` refcount, `+0x188` world component: `+0x68` region, `+0xd0` flags, `+0xe0`, `+0x08`), so a `kexPuppet` should do. Per bot: allocate 0x1af0 bytes (16-aligned), call `0x2d1ee0`; each few tics call `0x2f29b0(pf, puppet, &goal, World_FindRegion(&g_world, 0, &goal), clip)` on the game thread; on 1 steer towards `pf+0x1988` (yaw delta from `atan2f(dx, dy)` minus puppet `+0x38`, forward axis); on 0 pick another goal. Destroy with `0x2d1f90` before freeing, and never across a level change (the regions are reallocated).

## Open

- Which `clipFlags` a puppet should pass (its movement component's value is unread; `CF_CHARACTER` is a guess to test), and whether the player's movement then crosses every edge the search accepts.
- Whether the player yaw uses the same `atan2f(dx, dy)` convention as the AI.
- How a lift's position maps onto regions, how the AI uses `EAIGF_CLIMBUP`/`EAIGF_DROPOFF`, and the player climb state's entry and inputs (see [Lifts, jumps and climbing](#lifts-jumps-and-climbing-partial)).
- How the player's own movement treats a neighbour edge across a height step (`0x21bf60` skips regions whose lowest vertex is more than half the height above the mover).
- Whether a 200-link limit and the ±5120 box reach far goals on large MP maps; the result is 0 when they do not.
- `PathTarget()` (`kAITargetInfo &`, method `0x293c00`) and the AI's target modes from `0x2ef320` were not traced further.

## Run (2026-12-07)

A bot puppet (local lobby, Rok Match, N64 Endangered Species) followed the host with a pathfinder of our own (`src/dll/nav.c`): construct, `FindPath`, read `pf+0x1988`, destroy, every 15 tics. It crossed from (873 20 0) to the host near (-1272 -866 0) in about 10 s through regions 0 -> 101 -> 46 -> 45, climbing to z 154 on the way. The puppet's movement clip flags were 0x28308045 and gave the same route as `CF_CHARACTER`. Steering by `atan2f(dx, dy)` minus puppet `+0x38` holds for players too. The result point only advances once the puppet is inside the next region, so a follower must walk through it, not stop at it.

## Runs (2026-12-07, N5)

- Route chain confirmed: from `pf+0x1960` along `link+8` the regions run start to goal with depth falling to 0 at the goal. To the ledge goal (220 -990 306) on N64 Endangered Species it runs over floor regions 0..25 and 143, then Wall regions 152 and 153 (flag 0x8), then 124, 145, 144, 123 on the ledge: the search climbs a wall, as the crossing test predicts.
- A bot on that route ping-pongs at floor level between regions 15 and 16 (result point the other region's centroid each time) until it gives up.
- Two searches in one tic, fresh pathfinder each, same puppet and goal: the first returned 1, the second 0. This contradicts the static reading (no shared state); open.
- Refusing routes by floor rise alone also refuses lifts: a lift shaft looks like any other rise across Wall regions. Blocking the first rise of a route a bot gave up on (by time) blocked steps the bot walks or rides, and did not reduce stuck time; switched off.
