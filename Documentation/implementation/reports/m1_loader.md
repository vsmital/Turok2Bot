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
| `bot` output on screen | Yes (fourth run): typed in the console, `argv[0..3]` printed there; console-only, not in `kexengine.log` |
| "Entered a map" detection | Yes (fourth run): Multiplayer > New Lobby > local > Rok Match on Endangered Species; `tic 4149: entered a map`, level tic counting |

## Side effect

The third run executed `map 214`. `map` is a debug command that sets the cheats flag ("Cheats have been enabled. All achievements will be disabled.") before it parses its argument. Whether that flag persists beyond the session is unknown. Cheat commands are now banned from tests without the user's consent ([CLAUDE.md](../../../CLAUDE.md)).

## Early M2 observation (fourth run)

In that offline local lobby, mid-match, `addlocalplayer` printed `vojtech.smital (1) connected`: a second local player joined with no controller or sign-in prompt, and the host's view stayed full screen. Whether that player spawned a body is not known yet.

## How the fourth run went

The game window starts behind other windows; restoring it with `ShowWindow`/`SetForegroundWindow` on `Turok2.exe`'s main window made it visible to screen control, which needs `turok2.exe` itself granted.

## Not done

- The refusal path of the build check.
