#!/usr/bin/env python3
"""Ghidra headless wrapper for the current vendor build.

    python tools/ghidra.py import                 # create + analyse vendor/<build>/ghidra/ (long)
    python tools/ghidra.py decompile 0x35a340 ... [-o file]
    python tools/ghidra.py script Name.py [args]  # any script in tools/ghidra/, read-only

GHIDRA_INSTALL_DIR overrides the install (default: newest D:/Programs/ghidra_*),
GHIDRA_MAXMEM the heap (default 6G). The project is opened read-only except by import.
"""
import glob
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SCRIPTS = os.path.join(HERE, 'ghidra')


def install():
    d = os.environ.get('GHIDRA_INSTALL_DIR')
    if d:
        return d
    found = sorted(glob.glob('D:/Programs/ghidra_*'))
    if not found:
        sys.exit('set GHIDRA_INSTALL_DIR')
    return found[-1]


def build_dir():
    b = open(os.path.join(ROOT, 'vendor', 'current')).read().strip()
    return os.path.join(ROOT, 'vendor', b)


def headless(args):
    g = install()
    mem = os.environ.get('GHIDRA_MAXMEM', '6G')
    launch = os.path.join(g, 'support', 'launch.bat')
    cmd = [launch, 'fg', 'jdk', 'Ghidra-Headless', mem, '',
           'ghidra.app.util.headless.AnalyzeHeadless'] + args
    return subprocess.call(cmd)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    op, rest = sys.argv[1], sys.argv[2:]
    b = build_dir()
    proj = os.path.join(b, 'ghidra')
    os.makedirs(proj, exist_ok=True)
    common = [proj, 'turok2']
    if op == 'import':
        out = os.path.join(b, 'analysis', 'ghidra-functions.tsv')
        sys.exit(headless(common + ['-import', os.path.join(b, 'Turok2.exe'), '-overwrite',
                                    '-scriptPath', SCRIPTS,
                                    '-postScript', 'ExportFunctions.py', out,
                                    '-analysisTimeoutPerFile', '14400']))
    if op == 'decompile':
        out = None
        if '-o' in rest:
            i = rest.index('-o')
            out = rest[i + 1]
            rest = rest[:i] + rest[i + 2:]
        args = [out or '-'] + rest
        sys.exit(headless(common + ['-process', 'Turok2.exe', '-noanalysis', '-readOnly',
                                    '-scriptPath', SCRIPTS, '-postScript', 'Decompile.py'] + args))
    if op == 'script':
        sys.exit(headless(common + ['-process', 'Turok2.exe', '-noanalysis', '-readOnly',
                                    '-scriptPath', SCRIPTS, '-postScript'] + rest))
    sys.exit(__doc__)


if __name__ == '__main__':
    main()
