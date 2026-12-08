# Formats

## `game.kpf`

A plain zip (`PK\3\4`), 23,600 entries, ~510 MB, read with Python's `zipfile`. `kexPakFileLocal::LoadZipFile` loads it; `mods/` holds further paks. `tools/vendor.py` extracts the text files and writes `analysis/kpf-index.tsv`.

| Directory | Contents |
|---|---|
| `scripts/` | AngelScript (17 files, `main.txt` includes the rest): weapons, doors, bosses, turrets, `netcallbacks.txt`. GPL headers |
| `defs/` | Engine definitions: `mapInfo.txt` (levels), `weaponInfo.txt`, `ammoInfo.txt`, `inventoryInfo.txt`, `skinInfo.txt`, `raptorFestInfo.txt`, `actors/*.txt` (actor classes with components) |
| `levels/` | `.map` binaries: `mp/` (6), `n64/` (restored N64 arenas), campaign, cinematics, `custom/test-*.map` |
| `cinemas/` | Camera scripts (text) |
| `models/`, `char/`, `anims/`, `textures/`, `materials/`, `sounds/`, `particles/` | Assets |
| `progs/` | HLSL/GLSL shaders |

The bots read sectors and regions at run time; see Levels for the file.

## Multiplayer levels

15 `kLevel_MP_*` entries in `defs/mapInfo.txt`, each with `levelFile` and `scriptFile "scripts/map/generic_script.txt"` (that script is not in `game.kpf`; probably compiled in or optional):

City4, City5, Marshes5, Harbor9, Cavern1, OblivionDM (PC, `levels/mp/`); Experimentata, Moonlit Mayhem, Endangered Species, Vulcan's Forge, H2Whoa, Escheria, Mosh Crypt, Crazy Eight, Bullseye (N64, `levels/n64/`).

## Map rotations

`mprotation/*.txt` in the install directory (not in the pak): `PC Maps`, `N64 Maps`, `Nightdive Created`, `Size Small/Medium/Large Maps`, one `levels/...map` path per line. `sv_maprotation` selects one.

## Levels

Read and written by `tools/t2map.py` (2026-12-08: levels it builds load from a local lobby, render, and bots route and fight on them).

**Container.** Every node is 8-aligned. A *table* is u32 `n`, u32 offsets[`n`+1] relative to the table (the last is its end), then the children. An *array* is u32 element size, u32 count, data. A string is an array of one element, NUL included. The file is a table of 9 sections:

| # | Section | Contents |
|---|---|---|
| 0 | version | array, element size 2, count 0 |
| 1 | sky | table: 16 material names, 16 sky layers of 44 bytes |
| 2 | regions | table: vertices (16 bytes: `x, y`, floor `z`, ceiling `w`), region sets (96 bytes, the runtime set as in [ai](ai.md#region-and-set-flags)), regions (18 bytes: u16 set, u16 flags, u16 vertices[3], u16 neighbours[3] across edge (v[i+2], v[i]), 0xffff none, u16 unknown, 0 in the developer maps) |
| 3 | bounds | table: u16 cell counts (x, y), then the cells' 2D min and max |
| 4 | static meshes | table of one table: placements (88 bytes: origin, scale, rotation, world box min/max, 6 u32, a float), then the mesh paths |
| 5 | actors | per actor a table: a 48-byte record (u32 type, position, scale, yaw/pitch/roll, s32 TID, u16 0xf, pad) and its components, each a table of name and `key, value` strings (`kexWorldComponent regionID` is the region index) |
| 6-8 | lightmaps and the like | empty in the developer maps (8 bytes each) |

- Regions are triangles, counter-clockwise seen from above. A drop is a steep region flagged Wall (0x8) from the upper edge down to the floor below, as in the shipped maps; a player walks off it and falls. Falling to a floor 2048 below whose set has Death Pit (0x4000) killed the player; whether the flag or the fall did is open.
- A placement with -1 at `+0x3c` and `+0x44` has no lightmap. Such meshes are lit only by `kexLightComponent` actors with `bVertex 1`; under the sun alone they render black.
- Mesh triangles are counter-clockwise seen from the outside (`cull back`).
- `.staticmesh`: u32 version 2, 20 bytes (zero in `models/cube.staticmesh`), u32 section count, then per section the material path and NUL, u32 triangle count, u16 indices, u32 vertex count, vertices of 32 bytes (position, `u v`, normal). Shipped meshes carry `01 'C' 'N' 'R'` and a u32 at `+0x14`, open.
- A material path is a `.kmat` file's path without the extension plus `/<material name>`; a `.kmat` (text) names textures by path, so a pak can use the game's textures without copying them.
- Actor types: `kActor_DeathmatchStart` 1120 (spawn points), `Generator_*` 50001-50025 (`defs/actors/generatorPickups.txt`, with `singleObjectType` the item), `kActor_WarpPoint` 20001.
- Jump pads are region sets with `+4` 0x1000 ([Teleporters](ai.md#teleporters)); `kActor_Misc_JumpPadThingie` (50000) is only a particle prefab.
- `levels/custom/test*.map`: developer samples (`test-simple.map` is one cube, a sun and a light).

**Registering a level.** The lobby lists the levels of `kHub_Multiplayer` in `defs/hubInfo.txt` (`level_N <id>`), each defined by a `Level <id> { ... levelFile ... levelName ... }` line in `defs/mapInfo.txt`; ids are numbers or `#define`s from `defs/common.txt`, and `levelName` may be plain text. A pak given with `-file` overrides both files.

## Editor and mod paks

- `kexstudio` (console, from the main menu, 2026-12-08) opens the Kex Editor: tabs Level, Texture Set, Model, Animation and Particle Editor; File has only New, Open, Save and Exit, and where Save writes is open. Actor, region and mesh edit modes, a model picker over the pak's static meshes, region drawing from vertices, grid snap, rebuild lighting, lightmap and reject. Its file dialog filters "Kex Turok 2 EX Map Files"; it has no mesh import.
- The pak loader (0x857b0) loads every `-file <name>.kpf` argument after `game.kpf`, then the `.kpf` files under `mods/`; an absolute path works (2026-12-08), and the pak's files override the game's.

## Script API

The AngelScript API seen in `scripts/` and in registration strings: `kActor`, `kPuppet`, `kPlayer` (`kPlayer LocalPlayer`), `kParticle`, `kDict`, `kStr`, `ActorFactory.Spawn(type, origin, ...)`, `Network.IsNetgame()`, `Network.IsClient()`, `Network.GetNetActor(id)`, `NetRecv::ReadInt16()`, `Sys.Print()`. Nothing seen so far lets a script create a player or set its input, so scripts cannot carry bots alone.
