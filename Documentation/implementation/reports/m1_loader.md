# M1 loader (2026-12-07)

Build 22373491. Runs in `out/runs/` (not in git).

## Delivered

- `turok2bot-launch.exe`: starts `Turok2.exe` suspended with `SteamAppId`/`SteamGameId` 405830, injects `turok2bot.dll`, resumes, waits.
- `turok2bot.dll`: SHA-256 build check, log, vtable hook on `kexTurokGame::Tick`, `bot` console command, test hooks `T2B_SELFTEST` and `T2B_EXEC`.
- `tools/funcnames.py`: names 452 functions from their log and assert strings.
- Engine facts from two parallel `re-analyst` runs ([commands.md](../../engine/commands.md), [gameloop.md](../../engine/gameloop.md)); the main session re-read the key disassembly before use.

## Results

| Check | Result |
|---|---|
| SteamStub keeps the injected process | Yes, three launches with Steam running |
| Build check | Known build accepted |
| Tick hook | Every tic, ~64 tics/s, on the game window's thread |
| `bot` linked and dispatched through `Cmd_ExecuteText` | Yes; `argv[0..3]` = `bot args one two` |
| `bot` output on screen | Not seen: no screen access in these runs; not in `kexengine.log` |
| "Entered a map" detection | Not observed: `map 214` was wrong (`map` takes a filename) |

## Side effect

The third run executed `map 214`. `map` is a debug command that sets the cheats flag ("Cheats have been enabled. All achievements will be disabled.") before it parses its argument. Whether that flag persists beyond the session is unknown. Cheat commands are now banned from tests without the user's consent ([CLAUDE.md](../../../CLAUDE.md)).

## Not done

- Entering a map through the menus or the local lobby with the tick hook active, and seeing `bot` output in the console: needs screen access to the game window, or the lobby code (M2).
- The refusal path of the build check.
