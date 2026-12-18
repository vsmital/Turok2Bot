# Getting started

## Requirements

- Turok 2: Seeds of Evil from Steam (app 405830), Steam running.
- Python 3.10+ for `tools/`; `pip install capstone` for `disasm.py`.
- Ghidra 10.2+ with Java 17 for `ghidra.py` (`GHIDRA_INSTALL_DIR`, default the newest `D:/Programs/ghidra_*`).
- VS 2022 Build Tools with MSVC x64 and a Windows SDK (CMake and Ninja ship with them) for the DLL and launcher, from M1.

## Snapshot a build

```sh
python tools/vendor.py "E:/SteamLibrary/steamapps/common/Turok 2 - Seeds of Evil"
```

Creates `vendor/<buildid>/` with a copy of `Turok2.exe`, `build.json` (Steam build id, SHA-256, PDB name), the text files of `game.kpf` under `kpf/` and the analyses under `analysis/`:

| File | Contents |
|---|---|
| `strings.tsv` | RVA, `a`/`w` (ASCII/UTF-16), text |
| `rtti.tsv` | class, vtable RVA, COL offset, virtual function count, bases |
| `functions.tsv` | begin and end RVA of every function in `.pdata` |
| `kpf-index.tsv` | every file in `game.kpf` with its size |

Then `python tools/ghidra.py import` builds the Ghidra project `vendor/<buildid>/ghidra/` and `analysis/ghidra-functions.tsv` (RVA, size, name); it runs for tens of minutes and needs about 6 GB of heap.

`vendor/current` names the build the docs refer to. Run it again after every game update and compare with [engine/binary.md](engine/binary.md).

## Build

`tools\build.cmd` builds `build/turok2bot.dll` and `build/turok2bot-launch.exe` (close the game first: it holds the DLL).

## Bots

Start the game with `build/turok2bot-launch.exe`, host a local multiplayer match, and the bots join one per second from about 5 s in. Settings live in `%LOCALAPPDATA%\turok2bot\turok2bot.ini` (`T2B_CONFIG` names another file; `T2B_BOTS` overrides `count`):

```ini
[bots]
count=3        ; bots added at each match start
skill=3        ; level 1-5 for every bot
skill2=5       ; level for the bot in player slot 2 (slots 1-7)

[skill3]       ; overrides for one level; any key may be left out
reaction=0.45  ; seconds from first sight to first shot
aim_error=3    ; degrees of wandering aim offset
turn=10        ; degrees per tic the view may turn
fire_cone=9    ; degrees off target still fired at
fov=220        ; degrees of view in which new enemies are noticed (360: all round)
lead=1         ; lead moving targets
strafe=0.7     ; 0-1 strength of side-to-side combat movement
detours=1      ; turn aside for needed pickups while roaming
range=0        ; farthest enemy fired at, in units (0: any)
burst_gap=20   ; tics (1/60 s) from one burst to the next, at least 20
```

| Level | reaction | aim_error | turn | fire_cone | fov | lead | strafe | detours | range | burst_gap |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 1.40 | 10.0 | 4.5 | 16 | 140 | 0 | 0 | 0 | 1200 | 60 |
| 2 | 0.90 | 6.0 | 7 | 12 | 180 | 0 | 0.4 | 1 | 2000 | 40 |
| 3 | 0.45 | 3.0 | 10 | 9 | 220 | 1 | 0.7 | 1 | 0 | 20 |
| 4 | 0.25 | 1.7 | 14 | 7 | 300 | 1 | 1 | 1 | 0 | 20 |
| 5 | 0.10 | 0.8 | 17 | 6 | 360 | 1 | 1 | 1 | 0 | 20 |

The file is read when a bot first plays; `bot reload` in the console re-reads it. Our log `%LOCALAPPDATA%\turok2bot\turok2bot.log` shows each bot's resulting values.
