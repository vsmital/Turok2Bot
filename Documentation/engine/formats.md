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

A `.map` starts with a u32 section count (9 in every shipped map) and as many u32 offsets; the sections hold regions, static mesh placements (`models/.../*.staticmesh` paths) and actors with their components and properties as named strings (`kexWorldComponent regionID`, `kexLightComponent`, `kexSunLightComponent`, `kexGeneratorComponent` with the item/weapon spawn tables, `kexRenderMeshComponent`). Section layout beyond that is open.

- Geometry is not brushes: a level is placed static meshes (5,344 in the pak, 2,215 of them `models/n64/`, 1,142 `models/mp/`; each carries its material) plus regions drawn as floor polygons from vertices, which carry movement and collision.
- `.staticmesh`: u32 version 2, bounds, a section count, per section a material name, u16 indices and vertex records of floats (position first).
- `levels/custom/test.map`, `test-simple.map` (one `models/cube.staticmesh`, a sun, a light), `test-ai`, `test-jumppad`, `test-water`: developer samples.
- Jump pads are likely a region flag, `JumpPad` (with `JumpPadWhispers`), next to `QuickWarp`, `Falling` and the rest of the flag names at 0x8b5000; `kActor_Misc_JumpPadThingie` (50000, `defs/actors/misc.txt`) is only its particle prefab. Player handling: `source\game\player\playerJumpPadState.cpp`.
- A level is registered by a `Level` line in `defs/mapInfo.txt` (`levelFile`, `levelName`, `scriptFile`); whether the lobby's map list comes from it is open.

## Editor and mod paks

- `kexstudio` (console, from the main menu, 2026-12-08) opens the Kex Editor: tabs Level, Texture Set, Model, Animation and Particle Editor; File has only New, Open, Save and Exit, and where Save writes is open. Actor, region and mesh edit modes, a model picker over the pak's static meshes, region drawing from vertices, grid snap, rebuild lighting, lightmap and reject. Its file dialog filters "Kex Turok 2 EX Map Files"; it has no mesh import, so new shapes need new `.staticmesh` files.
- The pak loader (0x857b0) loads every `-file <name>.kpf` argument, then the `.kpf` files under `mods/`. A pak given with `-file` keeps a custom level out of the install directory; whether it takes an absolute path is open.

## Script API

The AngelScript API seen in `scripts/` and in registration strings: `kActor`, `kPuppet`, `kPlayer` (`kPlayer LocalPlayer`), `kParticle`, `kDict`, `kStr`, `ActorFactory.Spawn(type, origin, ...)`, `Network.IsNetgame()`, `Network.IsClient()`, `Network.GetNetActor(id)`, `NetRecv::ReadInt16()`, `Sys.Print()`. Nothing seen so far lets a script create a player or set its input, so scripts cannot carry bots alone.
