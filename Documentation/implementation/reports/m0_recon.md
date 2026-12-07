# M0 reconnaissance (2026-12-07)

Build 22373491 (game 3.0.1). Static analysis only; the game was not started.

## Findings

- The engine is KEX4 "horus", one x64 executable with AngelScript, physics and game linked in. No PDB ships ([binary.md](../../engine/binary.md)).
- `.text` is plaintext; the SteamStub only wraps the entry. `.pdata` gives 24,979 function bounds; RTTI gives 956 vtables of 1,153 type descriptors ([classes.md](../../engine/classes.md)).
- No bot code or bot strings exist.
- Local split-screen up to `MAX_LOCALPLAYERS` players, with `addlocalplayer` and `testsplitscreen` console commands ([commands.md](../../engine/commands.md)). This decided the [bot approach](../../contracts/bot_contracts.md).
- Enemy AI has a sector pathfinder (`pathFinder.cpp`, `kexEnemyAIComponent`, `kexPathComponent`) and debug views for it (`debugai`, `showregioninfo`, `showlinkedareanodes`).
- Three lobby drivers: PlayFab (online), LAN and local. LAN is the test bed for networked bots.
- 15 multiplayer levels, 7 network game modes ([formats.md](../../engine/formats.md)).
- Gameplay scripts are AngelScript with GPL headers. Their API exposes actors, not player creation or input.

## Tools written

`tools/vendor.py`, `peinfo.py`, `rtti.py`, `strings.py`, `xref.py`, `commands.py`, `disasm.py`, `ghidra.py`, `check-docs.py`.

## Not done

- Nothing was run in game: the launch path through the SteamStub, the console, and `addlocalplayer` in a network game are all untested ([loader open questions](../../contracts/loader_contracts.md#answered-2026-12-07)).
- Disassembly came later the same day: capstone (`disasm.py`) and Ghidra headless (`ghidra.py`).
