#!/usr/bin/env python3
"""Disassemble functions with capstone, annotating RIP-relative targets.

    python tools/disasm.py vendor/<build>/Turok2.exe 0x35a340 [0x...] [-n MAX]

Bounds come from .pdata. Targets are annotated with strings, imports, RTTI
vtables, console commands and names from Documentation/engine/symbols.md.
Needs `pip install capstone`.
"""
import argparse
import os
import re

import capstone

from pe import PE

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def labels(pe, exe):
    lab = {}
    for dll, syms in pe.imports().items():
        for name, iat in syms:
            lab[iat] = '[%s!%s]' % (dll, name)
    an = os.path.join(os.path.dirname(exe), 'analysis')
    for fn, col, fmt in (('rtti.tsv', 1, 'vtable %s'), ('commands.tsv', 1, 'cmd handler %s')):
        p = os.path.join(an, fn)
        if not os.path.exists(p):
            continue
        for line in open(p, encoding='utf-8'):
            f = line.rstrip('\n').split('\t')
            if fn == 'rtti.tsv' and f[0] != 'class':
                lab.setdefault(int(f[1], 16), fmt % f[0])
            elif fn == 'commands.tsv':
                lab.setdefault(int(f[1], 16), fmt % f[2])
    gf = os.path.join(an, 'ghidra-functions.tsv')
    if os.path.exists(gf):
        for line in open(gf, encoding='utf-8'):
            f = line.rstrip('\n').split('\t')
            if not f[2].startswith('FUN_'):
                lab.setdefault(int(f[0], 16), f[2])
    sym = os.path.join(ROOT, 'Documentation', 'engine', 'symbols.md')
    for line in open(sym, encoding='utf-8'):
        m = re.match(r'\| `([^`]+)`[^|]*\| `0x([0-9a-f]+)`', line)
        if m:
            lab[int(m.group(2), 16)] = m.group(1)
    return lab


def describe(pe, lab, rva):
    if rva in lab:
        return lab[rva]
    s = pe.section_of(rva)
    if s and s.name == '.rdata':
        t = pe.cstr(rva, 80)
        if t and len(t) >= 3 and all(32 <= ord(c) < 127 for c in t):
            return repr(t)
    return s.name if s else ''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('rva', nargs='+')
    ap.add_argument('-n', type=int, default=400, help='max instructions per function')
    a = ap.parse_args()
    pe = PE(a.exe)
    lab = labels(pe, a.exe)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    for r in a.rva:
        rva = int(r, 16)
        begin, end = pe.function_extent(rva) or (rva, rva + 0x200)
        print('; ===== function 0x%x-0x%x %s' % (begin, end, lab.get(begin, '')))
        code = pe.bytes(begin, end - begin)
        for i, ins in enumerate(md.disasm(code, begin)):
            if i >= a.n:
                print('; ... truncated')
                break
            note = ''
            tgt = None
            for op in ins.operands:
                if op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP:
                    tgt = ins.address + ins.size + op.mem.disp
                elif op.type == capstone.x86.X86_OP_IMM and ins.group(capstone.CS_GRP_JUMP) or \
                        op.type == capstone.x86.X86_OP_IMM and ins.group(capstone.CS_GRP_CALL):
                    tgt = op.imm
            if tgt is not None:
                d = describe(pe, lab, tgt)
                note = '\t; 0x%x %s' % (tgt, d) if d else '\t; 0x%x' % tgt
            print('%8x  %-7s %s%s' % (ins.address, ins.mnemonic, ins.op_str, note))


if __name__ == '__main__':
    main()
