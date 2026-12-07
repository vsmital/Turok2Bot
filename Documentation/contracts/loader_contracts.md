# Loader

## Decisions (2026-12-07)

- **Inject a DLL; patch nothing on disk.** `turok2bot.dll` is loaded into the running `Turok2.exe`. Neither the install nor `game.kpf` is modified.
- **Refuse unknown builds.** The DLL hashes the mapped image's code (or the exe file) and hooks only builds listed with their RVAs; any other build logs the hash and stays inert.
- **Hooks swap vtable slots where one exists** (no code patching); inline detours, when needed, go on confirmed functions only ([symbols.md](../engine/symbols.md)). The hook code is ours, or MIT/BSD (MinHook is BSD-2), recorded in [NOTICE.md](../../NOTICE.md).
- **MSVC x64**, CMake with Ninja from VS 2022 Build Tools.
- **Our log** goes to our own file outside the install (`%LOCALAPPDATA%\turok2bot\turok2bot.log`); never into `stdout.txt`.

## Answered (2026-12-07)

- **Launch path:** start suspended with `SteamAppId`/`SteamGameId` = 405830 in the environment, inject with `LoadLibraryW` in a remote thread, resume. The SteamStub keeps the process (Steam running).
- **Console registration:** link a static record at the list tail under the command mutex ([commands.md](../engine/commands.md)); the first tic is the place.
- **Main-thread hook point:** `kexTurokGame` vtable slot 4 (`Tick`), once per tic in every state, on the window thread ([gameloop.md](../engine/gameloop.md)).

## Open questions

1. **Console output.** Our `Print` call returns, but the text is not in `kexengine.log`; whether it shows in the console is unverified.

## Superseded

1. **Launch path.** The SteamStub `.bind` entry checks Steam and may restart through `steam.exe`, which loses a process we started suspended. Options, to be tried in this order:
   1. start suspended, inject, resume, and see whether the stub keeps our process when Steam is running;
   2. start through Steam (`steam://rungameid/405830`) and inject into the running process before the first map; the DLL then hooks late, which is enough if nothing we need runs only at start-up;
   3. a proxy DLL the exe loads by name (`XAudio2_9Redist.dll` sits next to the exe); this writes into the install and needs the user's approval.
