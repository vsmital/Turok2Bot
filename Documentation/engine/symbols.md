# Symbols

Build 22373491 ([binary.md](binary.md)). RVAs; add the module base at run time. Code uses `confirmed` entries only.

## Functions

| Name | RVA | Evidence | Status |
|---|---|---|---|
| `Cmd_AddLocalPlayer` (handler of `addlocalplayer`) | `0x35a340` | Command record at `.data` `0xb16258`, handler slot | candidate |
| `Cmd_TestSplitscreen` (handler of `testsplitscreen`) | `0x240db0` | Command record at `.data` `0xb0f7b0` | candidate |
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

## Structures

None yet. Record a layout as a table of offset, size, type, meaning and evidence per field.
