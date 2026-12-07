# AI navigation

Build 22373491. How `kexEnemyAIComponent` finds and follows a route through the level's regions, and what a DLL needs to do the same for a player puppet. Entries are `candidate` (Ghidra and capstone reads) except where a run is cited. RVAs and evidence are in [symbols.md](symbols.md).

## Regions

A level's walkable space is a mesh of **triangles** (regions), held by the static world object `g_world` (`kexWorldLocal`, `.data` `0xb145a0`): regions at `world+0x68` (stride 0x188), count `world+0x74`, region sets at `world+0x50` (stride 0x60), vertices at `world+0x38` (stride 0x10). Built by the region loader `0x2b3250` from the map file's 16-byte records (set index, flags, 3 vertex indices, 3 neighbour indices).

| Region off | Type | Meaning |
|---|---|---|
| `+0x18` | ptr | region set (`world+0x50` + set·0x60); set `+0` u32 flags, `+0x10` float |
| `+0x20` | u16 | region flags (from the file record `+2`) |
| `+0x28`, `+0x30`, `+0x38` | `float *` | the 3 vertices (`x, y, z, w`); centroid = mean of `x, y, z` |
| `+0x40` + i·0x28 | edge | edge i: 2D endpoints, direction, inward normal at `+0x10/+0x14` |
| `+0xb8` + i·8 | `region *` | neighbour across edge i; null = wall (or a sector bridge) |
| `+0xd0` + i·0x10 | plane | edge plane i |
| `+0x100` | plane | normal z compared against a slope limit in the crossing test (likely the floor) |
| `+0x110` | plane | built by the loader from the vertices' `x, y, w` (likely the ceiling) |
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
| `CF_NOENTERWATER` 0x8 / `CF_NOEXITWATER` 0x10 | entering / leaving a water region (how water is read was not traced) |
| `CF_IGNOREBLOCKERS` 0x2 clear | target region flags `& 6 == 2` |
| `CF_ALLOWRESTRICTEDAREAS` 0x4000 clear / `CF_NOEXITRESTRICTEDAREAS` 0x1000000 | entering / leaving set flag 0x1000 |
| `CF_ALLOWPLAYERRESTRICTED` 0x2000000 clear / `CF_NOEXITPLAYERRESTRICTED` 0x4000000 | entering / leaving set flag 0x20000 |
| `CF_NOENTERLAVA` 0x8000000 / `CF_NOEXITLAVA` 0x10000000 | entering / leaving set flag 0x400000 |
| `CF_NOENTERSWAMP` 0x20000000 / `CF_NOEXITSWAMP` 0x40000000 | entering / leaving set flag 0x8000 |
| `CF_CHECKLINKEDBRIDGES` 0x8000 | needed to cross into a bridge region (flag 0x20) |

Floor height and step limits are tested too (floor planes, `wc+0xe0` height). The search tests each crossing in the reverse of the walking direction, so one-way conditions (drop-offs, exit-only flags) are judged backwards.

`CF_CHARACTER` = 0x2a029009, `CF_NEARREGIONTEST` = 0x20cc067. The AI passes its `+0x1de4` (its anim track component's `MovementClipFlags`, `+0x1a8` -> `+0xec`), plus `CF_WALKWALLS` 0x40000 when `+0x1c68` is 1. A puppet's own clip flags are `kMovementComponent::ClipFlags` (`puppet+0x190` -> `+0xa0`).

## How the AI follows it

- `kexEnemyAIComponent` `0x2ef8d0(ai, target)` picks the goal (target actor's origin and region, a path node, or the stored point `ai+0x1be0`/region `ai+0x1bf0`), calls `FindPath(ai+0xe8, owner, &goal, goalRegion, flags)`, and on success stores `ai+0x1bd8` = result z (raised when the result is outside the actor's region) and `ai+0x1bdc` = yaw to the result, `atan2f(dx, dy)` (`0x7c26e0`).
- Steering `0x2f0ab0` (every think): re-runs the search for the current target, then aims either at the result point `ai+0x1a70` directly (target mode 1) or at the owner's origin + wall radius (`wc+0xd8`) along `ai+0x1bdc`; the turn helper `0x2db180` writes the owner's yaw `+0x38`, limited by the turn rate. Forward motion comes from the movement animation, not from the path.

## For a bot

Everything `FindPath` touches on the actor is generic (`+0x20` origin, `+0x60` refcount, `+0x188` world component: `+0x68` region, `+0xd0` flags, `+0xe0`, `+0x08`), so a `kexPuppet` should do. Per bot: allocate 0x1af0 bytes (16-aligned), call `0x2d1ee0`; each few tics call `0x2f29b0(pf, puppet, &goal, World_FindRegion(&g_world, 0, &goal), clip)` on the game thread; on 1 steer towards `pf+0x1988` (yaw delta from `atan2f(dx, dy)` minus puppet `+0x38`, forward axis); on 0 pick another goal. Destroy with `0x2d1f90` before freeing, and never across a level change (the regions are reallocated).

## Open

- Which `clipFlags` a puppet should pass (its movement component's value is unread; `CF_CHARACTER` is a guess to test), and whether the player's movement then crosses every edge the search accepts.
- Whether the player yaw uses the same `atan2f(dx, dy)` convention as the AI.
- What region flags `0x10`, `0x20`, `0x40` and set flag `0x20000000` mean; how jumps and ladders (`CF_ALLOWCLIMB`) appear to the search.
- Whether a 200-link limit and the ±5120 box reach far goals on large MP maps; the result is 0 when they do not.
- `PathTarget()` (`kAITargetInfo &`, method `0x293c00`) and the AI's target modes from `0x2ef320` were not traced further.

## Run (2026-12-07)

A bot puppet (local lobby, Rok Match, N64 Endangered Species) followed the host with a pathfinder of our own (`src/dll/nav.c`): construct, `FindPath`, read `pf+0x1988`, destroy, every 15 tics. It crossed from (873 20 0) to the host near (-1272 -866 0) in about 10 s through regions 0 -> 101 -> 46 -> 45, climbing to z 154 on the way. The puppet's movement clip flags were 0x28308045 and gave the same route as `CF_CHARACTER`. Steering by `atan2f(dx, dy)` minus puppet `+0x38` holds for players too. The result point only advances once the puppet is inside the next region, so a follower must walk through it, not stop at it.
