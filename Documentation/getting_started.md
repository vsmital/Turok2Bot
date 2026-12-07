# Getting started

## Requirements

- Turok 2: Seeds of Evil from Steam (app 405830), Steam running.
- Python 3.10+ for `tools/`; `pip install capstone` for `disasm.py`.
- Ghidra 10.2+ with Java 17 for `ghidra.py` (`GHIDRA_INSTALL_DIR`, default the newest `D:/Programs/ghidra_*`).
- VS 2022 Build Tools with MSVC x64 and a Windows SDK (CMake and Ninja ship with them) for the DLL and launcher, from M1.

## Snapshot a build

```sh
python tools/vendor.py "E:/SteamLibrary/steamapps/common/Turok 2 - Seeds of Evil"
```

Creates `vendor/<buildid>/` with a copy of `Turok2.exe`, `build.json` (Steam build id, SHA-256, PDB name), the text files of `game.kpf` under `kpf/` and the analyses under `analysis/`:

| File | Contents |
|---|---|
| `strings.tsv` | RVA, `a`/`w` (ASCII/UTF-16), text |
| `rtti.tsv` | class, vtable RVA, COL offset, virtual function count, bases |
| `functions.tsv` | begin and end RVA of every function in `.pdata` |
| `kpf-index.tsv` | every file in `game.kpf` with its size |

Then `python tools/ghidra.py import` builds the Ghidra project `vendor/<buildid>/ghidra/` and `analysis/ghidra-functions.tsv` (RVA, size, name); it runs for tens of minutes and needs about 6 GB of heap.

`vendor/current` names the build the docs refer to. Run it again after every game update and compare with [engine/binary.md](engine/binary.md).

## Build

From M1; not yet written.
