# Symbols

Build 22373491 ([binary.md](binary.md)). RVAs; add the module base at run time. Code uses `confirmed` entries only.

## Functions

| Name | RVA | Evidence | Status |
|---|---|---|---|
| `Cmd_AddLocalPlayer` (handler of `addlocalplayer`) | `0x35a340` | Command record at `.data` `0xb16258`, handler slot | candidate |
| `Cmd_TestSplitscreen` (handler of `testsplitscreen`) | `0x240db0` | Command record at `.data` `0xb0f7b0` | candidate |
| `CountActiveLocalUsers` | `0x36f460` | Loops `i < mgr+0x44`, counts `user_svc->vfunc[0x20](i)` true; result is `addlocalplayer`'s slot | candidate |
| `AddLocalPlayer(mgr, slot)` | `0xa3ef0` | Called by `addlocalplayer`; signs slot in via `user_svc` (`+0x50`, pumps `+0x68`/`+0x18`), then `mgr+0x110` driver `vfunc[+8](slot)` | candidate |
| `GetMultiplayerManager` (lazy create of `mgr`) | `0xac280` | Called when `0xc65b08` is null before every use | candidate |
| `GetCmdSystem` | `0x1510c0` | Called by every command record's static initializer (`0x1df60`) before appending | candidate |
| `Cmd_Argc` | `0x151790` | `int(void)`; returns `[sys+0x28]` under the command mutex | confirmed (run 2026-12-07: 4 for `bot args one two`) |
| `Cmd_Argv` | `0x151810` | `const char *(void *unused, int i)`; `sys+0x2c+i*0x400`, no bounds check | confirmed (same run) |
| `Cmd_Run` | `0x151160` | Walks the list, case-insensitive match, calls `[rec+0x10]` | candidate |
| `Cmd_ExecuteText` | `0x1525b0` | `void(void *, const char *text, int source, void *, void *filter)`; `help` calls it with `listcmds`, 0, filter 0 | confirmed (our self-test ran `bot`) |
| `Cmd_AddCommand` (specialised to `listRuntimeClasses`) | `0x152ed0` | Strings `Cmd_AddCommand: {} already defined`; unusable for other names | candidate |
| `kexPlatformApp::Main` | `0x188500` | Its signature string; app vtable slot 14 (`0x887378`) | candidate |
| `kexEngineLocal::Run` (frame loop) | `0x7f3c0` | `kexEngineLocal` vtable `0x842e78` slot 3; called from Main | candidate |
| `Engine_RunTics(engine, tics)` | `0x7cc30` | Calls `0x7c850` `tics` times, then `game->vfunc[6]` | candidate |
| `Engine_Tic` | `0x7c850` | `call [vptr(0xba3ae0)+0x20]` | candidate |
| `Engine_DispatchEvents` | `0x7c1e0` | Pending events -> `game->vfunc[9]` | candidate |
| `kexTurokGame::Tick` | `0x247700` | vtable `0x89c7f8` slot 4; calls `loop->vfunc[4]` or `[7]` | confirmed (our vtable hook ran every tic on the game window thread, ~64 tics/s, 2026-12-07) |
| `kexTurokGame::Draw` | `0x2480f0` | slot 6; calls `loop->vfunc[6]` | candidate |
| `kexTurokGame::SetGameLoop` | `0x247290` | Writes `game+0x141d8`; `new`s each loop class by state | candidate |
| `kexPlayLoop::Start` | `0x280500` | `kexPlayLoop` vtable `0x89f848` slot 2; `playLoop.cpp` asserts | candidate |
| `kexPlayLoop::Stop` | `0x2809d0` | slot 3 | candidate |
| `kexPlayLoop::Tick` | `0x281710` | slot 4 | candidate |
| `kexPlayLoop::Draw` | `0x280c40` | slot 6; asserts `GS_LEVEL` | candidate |
| `kexPlayLoop::PausedTick` | `0x281b00` | slot 7 | candidate |
| `kexPlayLoop::Responder` | `0x281b10` | slot 9 | candidate |
| `GetLog` | `0x158900` | Lazily builds `kexLogImpl` at `0xc97be0` | candidate |
| `kexLogImpl::Log` | `0x1585d0` | vtable `0x883f80` slot 4; `Logging Initialized` | candidate |
| `kexPlatformApp::Print` | `0x1849d0` | vtable slot 44 (`+0x160`); takes a finished string | candidate |
| `Cmd_map` (handler of `map`) | `0x252c90` | Usage `map <filename> <difficulty (optional)>`; refuses in netgames; sets the cheats flag (`[*0xb55008+8] |= 1`, "All achievements will be disabled") | candidate |
| `LocalPlayer` accessors asserting `localnum < MAX_LOCALPLAYERS` | `0x2460b0`, `0x2461b0`, `0x2462a0`, `0x246330`, `0x246590`, `0x246680` | `xref.py` LEA hits on the assert string `0x89b920` | candidate |

Names in this table are ours unless a string in the binary gives them.

## Vtables

From `vendor/<build>/analysis/rtti.tsv`; see [classes.md](classes.md).

| Class | Vtable RVA | Virtuals | Status |
|---|---|---|---|
| `kexTurokGame` | `0x89c7f8` | 74 | confirmed (RTTI) |
| `kexPuppet` | `0x8b38f0` | 36 | confirmed (RTTI) |
| `kexEnemyAIComponent` | `0x8a7188` | 20 | confirmed (RTTI) |
| `kexPathComponent` | `0x8a9560` | 21 | confirmed (RTTI) |
| `kexGameModeDM` | `0x8ab210` | 40 | confirmed (RTTI) |

## Data

| Name | RVA | Evidence | Status |
|---|---|---|---|
| `mgr` (multiplayer/lobby manager pointer) | `0xc65b08` | Lazy singleton read by `0x35a340`, `0x36f460`, `0xa3ef0`; `+0x44` local slot count, `+0x48` flags, `+0x4c` state, `+0x110` lobby driver | candidate |
| `g_cmdSystem` | `0xb96e08` | `void *` to the command system (`0xc87a70`); head `+0x10040`, tail `+0x10048`, argc `+0x28`, argv `+0x2c` | confirmed (run: pointer = base+`0xc87a70`; `bot` linked at the tail and dispatched) |
| Platform mutex object / command mutex handle | `0xb05fb8` / `0xc66630` | vtable `+0x50` create, `+0x58` lock(obj, h, 0), `+0x60` unlock(obj, h); same sequence in `Cmd_Argc` | confirmed (our link took and released it, no deadlock) |
| Platform app object (`kexPlatformAppSDLWindows`) | `0xb05ec0` | vtable `+0x160` `Print(this, const char *)`, `+0x168` `PrintColor`, `+0x170` `Warning`; `help` calls `+0x160` | candidate (our call returned; on-screen text not yet seen) |
| `g_engine` (`kexEngineLocal`) | `.data` `0xb96470` | ctor `0x7b9a0` stores vtable `0x842e78` | candidate |
| `g_game` (`kexTurokGame`) | `.data` `0xba3ae0` | ctor `0x240eb0` stores vtable `0x89c7f8` | candidate |
| `g_game.curLoop` | `.data` `0xbb7cb8` (`game+0x141d8`) | `SetGameLoop` writes, Tick reads | confirmed (read each tic by our hook) |
| `g_game.paused` | `.data` `0xbb7c08` (`game+0x14128`) | Set when the in-game menu opens; selects slot 7 | candidate |
| `g_app` (`kexPlatformAppSDLWindows`) | `.data` `0xb05ec0` | atexit dtor `0x80acd0` restores `kexPlatformApp` vtable | candidate |
| `kexPlayLoop` vtable slot 4 | `.rdata` `0x89f868` | holds `0x281710` | candidate |
| `kexTurokGame` vtable slot 4 | `.rdata` `0x89c818` | holds `0x247700` | confirmed (hooked) |
| `user_svc` (local user/sign-in service pointer) | `0xb55000` | Vtable calls `+0x18` busy(slot), `+0x20` signed-in(slot), `+0x50` sign-in(slot), `+0x68` pump; set at run time | candidate |

## Structures

None yet. Record a layout as a table of offset, size, type, meaning and evidence per field.
