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
| `user_svc` (local user/sign-in service pointer) | `0xb55000` | Vtable calls `+0x18` busy(slot), `+0x20` signed-in(slot), `+0x50` sign-in(slot), `+0x68` pump; set at run time | candidate |

## Structures

None yet. Record a layout as a table of offset, size, type, meaning and evidence per field.
