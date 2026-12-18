#!/usr/bin/env python3
"""List MSVC RTTI classes with their vtables and base classes.

    tools/rtti.py vendor/<build>/Turok2.exe [-o rtti.tsv]

Columns: class, vtable RVA, COL offset, vfunc count, bases (most derived first).
"""
import argparse
import struct
import sys

from pe import PE


def demangle(name):
    # .?AVkexPuppet@@ / .?AUfoo@@ -> kexPuppet; nested names keep MSVC order reversed.
    body = name[4:].rstrip('@')
    parts = [p for p in body.split('@') if p]
    return '::'.join(reversed(parts)) if parts and '?' not in body else name


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('-o', '--out')
    a = ap.parse_args()
    pe = PE(a.exe)
    rdata = pe.section('.rdata')
    text = pe.section('.text')
    blob = pe.section_bytes(rdata)

    # Type descriptors live in .data: vftable ptr, spare, ".?AV...".
    tds = {}
    for s in pe.sections:
        if s.name != '.data':
            continue
        b = pe.section_bytes(s)
        i = b.find(b'.?A')
        while i >= 0:
            rva = s.va + i - 16
            name = pe.cstr(rva + 16)
            if name and name[3] in 'VU':
                tds[rva] = name
            i = b.find(b'.?A', i + 4)

    def bases(chd_rva):
        n = pe.u32(chd_rva + 8)
        arr = pe.u32(chd_rva + 12)
        out = []
        for i in range(min(n or 0, 64)):
            bcd = pe.u32(arr + 4 * i)
            td = pe.u32(bcd) if bcd else None
            out.append(demangle(tds.get(td, '?')))
        return out

    # Complete object locators (x64 signature 1) point at a type descriptor and themselves.
    rows = []
    for i in range(0, len(blob) - 24, 4):
        sig, off, cdoff, td, chd, self_rva = struct.unpack_from('<IIIIII', blob, i)
        col = rdata.va + i
        if sig != 1 or self_rva != col or td not in tds:
            continue
        # vtable: an 8-byte slot holding the COL's VA, followed by the functions.
        target = (pe.base + col).to_bytes(8, 'little')
        j = blob.find(target)
        while j >= 0:
            vt = rdata.va + j + 8
            n = 0
            while True:
                v = pe.u64(vt + 8 * n)
                if v is None or not (pe.base + text.va <= v < pe.base + text.va + text.vsize):
                    break
                n += 1
            rows.append((demangle(tds[td]), vt, off, n, bases(chd)))
            j = blob.find(target, j + 8)

    rows.sort()
    out = open(a.out, 'w', encoding='utf-8') if a.out else sys.stdout
    out.write('class\tvtable\tcol_offset\tvfuncs\tbases\n')
    for name, vt, off, n, b in rows:
        out.write('%s\t0x%x\t%d\t%d\t%s\n' % (name, vt, off, n, ' < '.join(b[1:])))
    print('%d type descriptors, %d vtables' % (len(tds), len(rows)), file=sys.stderr)


if __name__ == '__main__':
    main()
