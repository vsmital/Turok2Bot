# Turok2Bot

Multiplayer bots for Nightdive's **Turok 2: Seeds of Evil** remaster (Steam, KEX engine). A launcher starts the stock game and injects `turok2bot.dll`, which adds bots as extra local players in a local multiplayer match. No game file is changed.

You need your own copy of the game. This repository holds no game files.

## Status

Bots play Rok Match and the other multiplayer modes (Team Rok Match, Last Turok Standing, Frag Tag, InstaRok, Raptor-Fest, Rok Mix) on the 15 stock multiplayer maps. They aim, fire, choose weapons, pick up items, respawn, swim, climb ladders and walls, and ride jump pads. They work in a **local** match hosted on your machine; bots in a LAN or online lobby do not work yet. The [roadmap](Documentation/roadmap.md) lists what is done and what is open.

The launcher accepts one game build, Steam build 22373491 (game version 3.0.1). A game update needs the DLL's offsets checked again.

## Requirements

- Turok 2: Seeds of Evil from Steam (app 405830), with Steam running.
- Windows x64.
- To build: Visual Studio 2022 Build Tools with the "Desktop development with C++" workload (MSVC x64 and a Windows SDK; CMake and Ninja come with it).

## Download

Each `v*` tag publishes a release with `turok2bot-<version>-windows-x64.zip` on the [Releases](https://github.com/vsmital/Turok2Bot/releases) page: unpack it anywhere and run `turok2bot-launch.exe` as under [Start](#start). Builds of `main` are kept for 14 days as artifacts of the CI runs.

## Build


```bat
tools\build.cmd
```

This builds `build\turok2bot.dll` and `build\turok2bot-launch.exe` (`tools\build.cmd Release` or `Debug` for another configuration). Close the game first: while it runs it holds the DLL open.

## Start

1. Start Steam.
2. Run `build\turok2bot-launch.exe`. It finds the game in whichever Steam library holds it; to start another copy, set `T2B_GAME` to the full path of its `Turok2.exe`:

   ```bat
   set T2B_GAME=D:\Games\Turok 2 - Seeds of Evil\Turok2.exe
   build\turok2bot-launch.exe
   ```

   Keep `turok2bot.dll` next to the launcher, or set `T2B_DLL` to its path.
3. In the game: **Multiplayer → Continue → New Lobby → local**, pick the game mode and map, then **Start Game**.
4. The bots join one per second from about 5 s into the match.

### Console

`bot add` adds one more bot, `bot status` reports on the bots, `bot reload` re-reads the settings file, and `bot follow` / `bot roam` switch the bots between following you and roaming the map.

### Log

`%LOCALAPPDATA%\turok2bot\turok2bot.log` records what the bots do, including each bot's skill values. If the DLL fails to load, the launcher points there.

## Bot count and difficulty

Settings live in `%LOCALAPPDATA%\turok2bot\turok2bot.ini` (`T2B_CONFIG` names another file, `T2B_BOTS` overrides `count`). The file is read when a bot first plays; `bot reload` re-reads it.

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
```

Each level's defaults:

| Level | reaction | aim_error | turn | fire_cone | fov | lead | strafe | detours |
|---|---|---|---|---|---|---|---|---|
| 1 | 1.00 | 7.0 | 4.5 | 14 | 140 | 0 | 0 | 0 |
| 2 | 0.70 | 4.5 | 7 | 11 | 180 | 0 | 0.4 | 1 |
| 3 | 0.45 | 3.0 | 10 | 9 | 220 | 1 | 0.7 | 1 |
| 4 | 0.25 | 1.7 | 14 | 7 | 300 | 1 | 1 | 1 |
| 5 | 0.10 | 0.8 | 17 | 6 | 360 | 1 | 1 | 1 |

## Custom levels

`tools/t2map.py` builds a level from a layout in `maps/` (platforms on a grid over a deadly void, jump pads, spawns, pickups, the game's own textures) into a pak under `out/maps/`:

```
python tools/t2map.py maps/skyshrine.py
build/turok2bot-launch.exe -file D:/turok2bot/out/maps/skyshrine.kpf
```

The level is last in the lobby's map list. Formats: [formats](Documentation/engine/formats.md#levels).

## More

- [Getting started](Documentation/getting_started.md): analysis tools and game build snapshots
- [Documentation](Documentation/readme.md): how the engine and the bots work
- [Licensing](NOTICE.md)
