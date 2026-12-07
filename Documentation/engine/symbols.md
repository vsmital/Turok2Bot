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
| `user_svc` (local user/sign-in service pointer) | `0xb55000` | Vtable calls `+0x18` busy(slot), `+0x20` signed-in(slot), `+0x50` sign-in(slot), `+0x68` pump; set at run time | candidate |

## Structures

None yet. Record a layout as a table of offset, size, type, meaning and evidence per field.
