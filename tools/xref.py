#!/usr/bin/env python3
"""Find code that references an address through RIP-relative LEA/MOV/CALL/JMP.

    tools/xref.py vendor/<build>/Turok2.exe 0x9a1234        # an RVA
    tools/xref.py vendor/<build>/Turok2.exe -s 'addlocalplayer'  # strings matching a regex

A byte-pattern scan, not a disassembler: it can report false hits inside other
instructions, so confirm each one in a disassembly before relying on it.
Prints: referencing RVA, instruction kind, containing function (from .pdata).
"""
import argparse
import bisect
import re
import struct

from pe import PE

# (prefix bytes, kind); the disp32 follows the ModRM byte.
REX = (0x48, 0x4C)
OPS = {0x8D: 'lea', 0x8B: 'mov', 0x89: 'store', 0x3B: 'cmp', 0x39: 'cmp'}


def scan(pe, targets):
    text = pe.section('.text')
    b = pe.section_bytes(text)
    want = set(targets)
    hits = []
    for i in range(len(b) - 7):
        c = b[i]
        if c in REX and b[i + 1] in OPS and (b[i + 2] & 0xC7) == 0x05:
            n, kind = 7, OPS[b[i + 1]]
            disp = struct.unpack_from('<i', b, i + 3)[0]
        elif c in (0xE8, 0xE9):
            n, kind = 5, 'call' if c == 0xE8 else 'jmp'
            disp = struct.unpack_from('<i', b, i + 1)[0]
        elif c == 0xFF and b[i + 1] in (0x15, 0x25):
            n, kind = 6, 'call*' if b[i + 1] == 0x15 else 'jmp*'
            disp = struct.unpack_from('<i', b, i + 2)[0]
        else:
            continue
        tgt = text.va + i + n + disp
        if tgt in want:
            hits.append((text.va + i, kind, tgt))
    return hits


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('rva', nargs='*')
    ap.add_argument('-s', '--string', help='regex over strings in .rdata/.data')
    a = ap.parse_args()
    pe = PE(a.exe)
    names = {int(r, 16): r for r in a.rva}
    if a.string:
        pat = re.compile(a.string)
        for rva, _, text in pe.strings(4):
            if pat.search(text):
                names[rva] = repr(text)
    funcs = pe.functions()
    starts = [f[0] for f in funcs]
    for at, kind, tgt in scan(pe, names):
        k = bisect.bisect_right(starts, at) - 1
        fn = '0x%x' % funcs[k][0] if k >= 0 and at < funcs[k][1] else '?'
        print('0x%x\t%s\tfunc %s\t-> 0x%x %s' % (at, kind, fn, tgt, names[tgt]))
    # Absolute pointers in data (command tables, vtables, descriptors).
    for s in pe.sections:
        if s.name not in ('.rdata', '.data'):
            continue
        b = pe.section_bytes(s)
        for tgt in names:
            needle = (pe.base + tgt).to_bytes(8, 'little')
            i = b.find(needle)
            while i >= 0:
                print('0x%x\tptr\t%s\t-> 0x%x %s' % (s.va + i, s.name, tgt, names[tgt]))
                i = b.find(needle, i + 8)


if __name__ == '__main__':
    main()
