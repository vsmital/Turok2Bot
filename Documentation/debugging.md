# Debugging

## Files the engine writes

In `%USERPROFILE%\Saved Games\Nightdive Studios\Turok 2 - Seeds of Evil\`:

| File | Contents |
|---|---|
| `kexengine.log` | Engine log: `time uptime LEVEL [channel] (Class::Function) - message`. Locked while the game runs; copy it after closing |
| `stdout.txt`, `stderr.txt` | Empty in this build |
| `kexengine.cfg`, `consoleHistory.txt`, `saves/` | Cvars and bindings, console history, saves |

Next to `Turok2.exe`: `crashlog.tar` and `horus_Shipping_Playfab_Steam_x64.dmp` on a crash (the `stdout.txt` there is from an old build).

Our DLL logs to `%LOCALAPPDATA%\turok2bot\turok2bot.log`, rewritten at each start.

Copy them out before the next start. The `(Class::Function)` names in the log are strings in the binary: `tools/funcnames.py` maps them to functions. The minidump opens in WinDbg or Visual Studio against our copy in `vendor/<build>/`. There are no symbols: map addresses back with `functions.tsv` and [engine/symbols.md](engine/symbols.md).

## Console

Developer commands seen in the binary include `addlocalplayer`, `testsplitscreen` and `freezeobjects`; how to open the console and which need a developer cvar is still open ([engine/commands.md](engine/commands.md)).
