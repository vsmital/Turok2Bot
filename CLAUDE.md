# CLAUDE.md

Guidance for Claude Code working in this repository.

## What this project is

turok2bot adds multiplayer bots to Nightdive's remaster of Turok 2: Seeds of Evil (KEX4 engine, Steam app 405830) by injecting our own DLL into the stock, closed-source `Turok2.exe`: no engine source, no patched files on disk. The game ships no bots and no debug symbols; everything known about the engine comes from disassembly and recorded runtime observation. [Documentation/readme.md](Documentation/readme.md) indexes the rest.

## Approach (decided)

- A bot is an extra **local split-screen player** whose input we synthesize. The engine already spawns, scores and replicates local players (`addlocalplayer`, up to `MAX_LOCALPLAYERS`), so bots need no fake network client. Their viewports must not render.
- Navigation uses the engine's own sector pathfinder (`kexEnemyAIComponent`, `source\game\ai\pathFinder.cpp`), not generated data. Gladiator/AAS does not apply: levels are KEX sector maps, not BSPs.
- Contracts: [loader](Documentation/contracts/loader_contracts.md), [bots](Documentation/contracts/bot_contracts.md). Plan: [roadmap](Documentation/roadmap.md).

## Layout

| Path | What |
|---|---|
| `tools/` | Python analysis tools: `vendor.py`, `peinfo.py`, `rtti.py`, `strings.py`, `xref.py`, `commands.py`, `disasm.py` (capstone), `ghidra.py` (headless Ghidra; its Jython scripts in `tools/ghidra/`), `check-docs.py`; `pe.py` is their shared PE reader |
| `out/` | Run outputs (gitignored): `out/runs/<time>-<scenario>/` holds a run's copied logs |
| `Documentation/` | Index in `readme.md`; `engine/` holds every reverse-engineered fact, `contracts/` the decisions, `implementation/reports/` dated results |
| `src/` | `launcher/launch.c` (`turok2bot-launch.exe`), `dll/` (`turok2bot.dll`): `main.c` (attach, build check), `frame.c` (tick hook), `cmd.c` (`bot` command), `engine.{h,c}` (RVAs and engine calls), `hook.c`, `log.c`, `build.c` |
| `.claude/agents/` | Subagents: `re-analyst` (answers one engine question with evidence), `game-runner` (runs one in-game scenario, returns a summary) |
| `vendor/` | Per-build snapshot from `tools/vendor.py` (gitignored): exe copy, `kpf/` text files, `analysis/*.tsv` |

## Commands

```sh
python tools/vendor.py                       # snapshot the installed build into vendor/<buildid>/
B=vendor/$(cat vendor/current)
python tools/peinfo.py $B/Turok2.exe         # identity, sections, imports
python tools/xref.py $B/Turok2.exe -s 'regex'   # code and data references to matching strings
python tools/xref.py $B/Turok2.exe 0x35a340      # references to an RVA
grep kexPuppet $B/analysis/rtti.tsv          # class -> vtable, bases
python tools/disasm.py $B/Turok2.exe 0x35a340    # capstone, targets annotated (fast)
python tools/ghidra.py import                # once per build: Ghidra project in $B/ghidra/ (tens of minutes)
python tools/ghidra.py decompile 0x35a340 0xa3ef0 -o out/dec.c   # pseudo-C (~10 s JVM start per call)
python tools/check-docs.py                   # relative links and paths in the docs
```

`tools\build.cmd` builds `build/turok2bot.dll` and `build/turok2bot-launch.exe`. Builds use MSVC 14.44 from VS 2022 Build Tools (CMake and Ninja ship with it); there is no MinGW or WSL on this machine. Ghidra 10.2.2 is in `D:/Programs/` (Java 17); `ghidra.py` runs it with a 6 GB heap and leaves its install untouched. Batch several RVAs into one `decompile` call.

## Rules

### Engine facts

- **Never guess the ABI.** Every offset, prototype and struct layout comes from disassembly or a recorded runtime observation, and goes into [Documentation/engine/symbols.md](Documentation/engine/symbols.md) with its evidence and status (`confirmed` or `candidate`). Code uses only confirmed entries; anything else is an open question.
- Addresses are RVAs of one build (`vendor/current`, recorded in [binary.md](Documentation/engine/binary.md)). The DLL refuses to hook a build whose SHA-256 it does not know. A new build means re-deriving every entry, preferably by byte signature.
- `.text` is plaintext on disk: the SteamStub `.bind` section only wraps the entry point. Analyse the file directly; never ship or commit an unwrapped exe.
- `xref.py` is a byte scan, not a disassembler: confirm each hit with `disasm.py` or Ghidra before recording it.
- Ghidra's names come from RTTI and its own guesses; a decompiled prototype is a hypothesis until the call sites agree with it.
- Console commands sit in static 32-byte records `{name, 0, handler, ...}` in `.data`; find a command's handler with `xref.py -s '^name$'` and read the slot two qwords later.
- RTTI exists only for polymorphic classes: `kexPlayer` has none, `kexPuppet` (the player's actor) does.

### Running the game

- Never test bots in a public lobby or against other people's games. Use split-screen or a private lobby, and close the game afterwards.
- Steam must be running. Start the game only through `build/turok2bot-launch.exe`: it sets `SteamAppId`, which keeps the SteamStub from relaunching through Steam ([loader contract](Documentation/contracts/loader_contracts.md)).
- Never run console commands that enable cheats (`map`, `give*`, `god`, `noclip`, `warp`, ...) without asking: they set the cheats flag and disable achievements. Reach maps through the game's own menus or lobby code.
- `T2B_SELFTEST=1` dispatches `bot args one two` at the first tic; `T2B_EXEC="<cmd>"` runs one command at tic `T2B_EXEC_TIC` (default 300); `T2B_BOT_FIRST_ID=<n>` makes network bots take player ids from n up, as if remote players held the lower ones; `T2B_GOAL="x y z[;x y z...]"` sends bots to those points in turn; `T2B_TRACE=1` logs each route with its first regions' vertices and the bot's place on it twice a second; `T2B_TRACE_AT="r1 r2 ..."` logs every tic a bot spends in those regions (position, yaw, inputs). Test hooks only.
- Never write into the Steam install: no files next to `Turok2.exe`, no edits to `game.kpf` or `kexengine.cfg` without asking. Mods go in `mods/` only when a milestone calls for it.
- The engine logs to `kexengine.log` in `%USERPROFILE%\Saved Games\Nightdive Studios\Turok 2 - Seeds of Evil\` (saves and `kexengine.cfg` live there too), locked while the game runs; our log is `%LOCALAPPDATA%\turok2bot\turok2bot.log`. [debugging.md](Documentation/debugging.md) says what to keep.

### Repository

- Game files (`Turok2.exe`, `game.kpf`, extracted scripts) never enter git. The game's AngelScript files carry GPL headers; quoting them in docs is limited to identifiers, and nothing here is derived from them unless a mod milestone decides otherwise ([NOTICE.md](NOTICE.md)).
- One maintained description per topic, linked from elsewhere. Facts go in `engine/`, decisions in `contracts/`, plans in `roadmap.md` only, and dated results in `implementation/reports/`.
- Keep comments and docs minimal: a one-line comment only where the code cannot say it, no history in code.
- Prefer editing over rewriting; read before writing; no fluff in output.

## Working with subagents

The main session orchestrates: it owns the plan, the contracts and every commit. Delegate to keep bulky output (disassembly, logs) out of the main context:

- `re-analyst`: one precise engine question per call ("where is local player input read each frame?"). It writes its findings into `Documentation/engine/` as `candidate` entries and returns a short summary; the main session promotes entries to `confirmed` once code or a run proves them.
- `game-runner`: one scenario per call (build, launch, run, collect `stdout.txt`/our log, close the game). It never changes code.
- Several independent RE questions may run as parallel `re-analyst` calls; never two agents editing the same doc file at once.
