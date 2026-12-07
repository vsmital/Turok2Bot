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

The level format is undocumented here; the pathfinder reads its sectors and regions at run time, which is all M3 needs.

## Multiplayer levels

15 `kLevel_MP_*` entries in `defs/mapInfo.txt`, each with `levelFile` and `scriptFile "scripts/map/generic_script.txt"` (that script is not in `game.kpf`; probably compiled in or optional):

City4, City5, Marshes5, Harbor9, Cavern1, OblivionDM (PC, `levels/mp/`); Experimentata, Moonlit Mayhem, Endangered Species, Vulcan's Forge, H2Whoa, Escheria, Mosh Crypt, Crazy Eight, Bullseye (N64, `levels/n64/`).

## Map rotations

`mprotation/*.txt` in the install directory (not in the pak): `PC Maps`, `N64 Maps`, `Nightdive Created`, `Size Small/Medium/Large Maps`, one `levels/...map` path per line. `sv_maprotation` selects one.

## Script API

The AngelScript API seen in `scripts/` and in registration strings: `kActor`, `kPuppet`, `kPlayer` (`kPlayer LocalPlayer`), `kParticle`, `kDict`, `kStr`, `ActorFactory.Spawn(type, origin, ...)`, `Network.IsNetgame()`, `Network.IsClient()`, `Network.GetNetActor(id)`, `NetRecv::ReadInt16()`, `Sys.Print()`. Nothing seen so far lets a script create a player or set its input, so scripts cannot carry bots alone.
