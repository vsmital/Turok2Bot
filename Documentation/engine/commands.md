# Console commands

## Table

Each command is a static 32-byte record in `.data` (layout below). `tools/commands.py` lists all 129 of build 22373491 (`vendor/<build>/analysis/commands.tsv`: record RVA, handler RVA, name). Handlers of the ones we use go into [symbols.md](symbols.md).

## Command system (build 22373491)

Addresses and their status are in [symbols.md](symbols.md); our `bot` command links and dispatches this way (2026-12-07).

| Off | Type | Meaning | Evidence |
|---|---|---|---|
| +0x00 | `const char *` | name, matched case-insensitively against argv[0] | lookup loop at 0x1511f0 |
| +0x08 | record `*` | next; 0 in the image, set when linked | static ctor 0x1df60 writes `[tail+8]`; walks via `[rec+8]` at 0x151393, 0x1531ec |
| +0x10 | `void (*)(void)` | handler, called with no arguments if non-null | `call rax` at 0x1514b5 |
| +0x18 | `uint8_t` | owned: 1 = heap record freed at exit, 0 = static | set 1 at 0x1530bd; destructor 0x80a500 frees only when non-zero |

Registration: one static initializer per record (0x1df60 for `addlocalplayer`, 0x12610 for `testsplitscreen`; reached from the CRT initializer table, e.g. pointer at 0x81ef90) calls `GetCmdSystem` 0x1510c0 and appends: head `[sys+0x10040]` set if null, `[tail+8] = rec`, tail `[sys+0x10048] = rec`. No lock.

Runtime registration: 0x152ed0 is the engine's `Cmd_AddCommand` (strings `Cmd_AddCommand: {} already defined`, `... already defined as a var`), compiled with name `listRuntimeClasses` and handler 0x8ffc0 constant-propagated, so it cannot register another name. Its sequence is the one to copy: lock the command mutex; reject a name that is a cvar (0x154bc0 on `*0xb54bb0`), an existing command (strcmp walk from head) or an action (array `*0xb95968`, count `*0xb95974`, stride 0x40, name at +0x18); `new` a record `{name, 0, handler, owned=1}`; append at tail; unlock. An injected DLL links its own static record the same way with owned = 0, and must stay mapped until exit: the destructor 0x80a500 walks the list at `atexit`.

Singleton `sys` at 0xc87a70 (function-local static of 0x1510c0, thread-safe init that leaves head/tail alone; they start zero in `.bss`); pointer cached in `*0xb96e08` by 0xadc0. Fields: argc `int` +0x28, argv[i] `char[0x400]` at +0x2c + i·0x400, parser object +0x10038, head +0x10040, tail +0x10048.

Mutex: platform object at 0xb05fb8 (vtable +0x50 create, +0x58 lock(obj, h, 0), +0x60 unlock(obj, h)); handle created lazily, cached at `*0xc66630`. `Cmd_Run` 0x151160 holds it while the handler runs and the argc/argv accessors take it again, so it is recursive.

Dispatch: `Cmd_ExecuteText` 0x1525b0 (`rdx` text, `r8d` source, `[rsp+0x20]` filter or 0; `help` 0x719f0 calls it with `"listcmds"`) tokenizes through the parser and runs 0x151d60 per command, which calls `Cmd_Run` 0x151160 (walk list, case-insensitive match, call handler, return 1), else tries a cvar (`{}: {} ({}) - {}`), else prints `Unknown command: {}` with "Did you mean" suggestions. A non-null filter (hash set, `rdx` of 0x151160) restricts which names may run; which callers pass one is open.

Arguments: handlers call `Cmd_Argc` 0x151790 (`int(void)`, `[sys+0x28]`) and `Cmd_Argv` 0x151810 (index in `edx`, `rcx` ignored; `const char *` to `sys+0x2c+i·0x400`, no bounds check). `warp` 0x337be0 checks `Argc()==3`, reads `Argv(1)`, `Argv(2)` through `atoi` 0x7971e8; `map` 0x252c90 and `exec` 0x183fb0 likewise.

Console print: global `kexPlatformAppSDLWindows` at 0xb05ec0 (vtable 0x887308): +0x160 `Print(this, const char *msg)` (white), +0x168 `PrintColor(this, const uint8_t rgba[4], const char *msg)`, +0x170 `Warning(this, const char *msg)` (yellow). Not printf: text goes as is (callers add `\n`) to the console buffer at 0xa80a20 (`kexInteractiveTextBuffer`, vtable+0x20 with the colour) and the platform log (+0x158). Formatted output uses `{}`-style template helpers (0x95d00, 0x153470, 0x1535a0); format with `snprintf` and call +0x160.

`bot` collides with nothing: no command and no string `bot` in the image.

## Notable

| Command | Why |
|---|---|
| `addlocalplayer` | Adds a local player: the bot's way in |
| `testsplitscreen` | Starts a split-screen test game |
| `kexmultiplayer`, `map`, `spectate`, `suicide` | Game and match control |
| `debugai`, `debugainextpage` | Enemy AI state |
| `showregioninfo`, `showlinkedareanodes`, `debugrejecttable`, `showcollision` | Sectors, regions and links the pathfinder uses. Each only flips a byte (`showcollision` `0xc687d4`, `showregioninfo` `0xc687dc`) and sets no cheat flag; the draw `0x3a5160` returns unless `showcollision` is on, and draws coloured outlines, no region numbers |
| `printnearbyactors`, `spawnactor` | Actor inspection |
| `giveweapons`, `givempweapons`, `giveammo`, `god`, `noclip`, `fly`, `warp` | Test setup |
| `listcmds`, `listvars`, `condump`, `kexlog`, `kexlog_channels` | Discover cvars and log channels at run time |
| `freezeobjects`, `gamespeed` | Slow down for observation |

Player actions such as attack and jump are not in this table: they are bindings (`bind`, `listbinds`).

## Cvars

Server cvars seen as strings: `sv_gamemode`, `sv_map`, `sv_maprotation`, `sv_maxplayers`, `sv_fraglimit`, `sv_timelimit`, `sv_pointlimit`, `sv_forcebalanceteams`, `sv_privacy`, `sv_filter`, `sv_rf_hydra`, `sv_rf_maxenemies`, `sv_rf_minperplayer`, `sv_pfm_maxoverlap`. Use `listvars` in game for the full set.
