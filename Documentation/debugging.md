# Debugging

## Files the engine writes next to `Turok2.exe`

| File | Contents |
|---|---|
| `stdout.txt` | Timestamped engine log: subsystems, pak loading, script compilation, server start (`Server spawned on port <n>`) |
| `stderr.txt` | Warnings and asserts |
| `crashlog.tar` | Written on a crash |
| `horus_Shipping_Playfab_Steam_x64.dmp` | Minidump from the same crash |
| `kexengine.cfg` | Saved cvars and bindings |

Copy them out before the next start. The minidump opens in WinDbg or Visual Studio against our copy in `vendor/<build>/`. There are no symbols: map addresses back with `functions.tsv` and [engine/symbols.md](engine/symbols.md).

## Console

Developer commands seen in the binary include `addlocalplayer`, `testsplitscreen` and `freezeobjects`; how to open the console and which need a developer cvar is still open ([engine/commands.md](engine/commands.md)).
