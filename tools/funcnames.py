#!/usr/bin/env python3
"""Name functions from the __FUNCTION__/__FUNCSIG__ strings their log calls and asserts use.

    python tools/funcnames.py vendor/<build>/Turok2.exe [-o funcnames.tsv]

A function that loads the string "kexFoo::Bar" (LEA) is very likely kexFoo::Bar
itself, but an inlined callee's name lands in its caller: treat every row as a
candidate. Columns: function RVA, name, string RVA, number of functions using it.
"""
import argparse
import bisect
import collections
import re
import sys

from pe import PE
from xref import scan

QUAL = re.compile(r'^(?:[A-Za-z_]\w*::)+~?[A-Za-z_]\w*$')
SIG = re.compile(r'^[\w <>*&,:]*?\b((?:[A-Za-z_]\w*::)+~?[A-Za-z_]\w*)\s*\(')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('-o', '--out')
    a = ap.parse_args()
    pe = PE(a.exe)
    names = {}
    for rva, kind, text in pe.strings(4, ('.rdata',)):
        if kind != 'a':
            continue
        if QUAL.match(text):
            names[rva] = text
        else:
            m = SIG.match(text)
            if m and '__cdecl' in text:
                names[rva] = m.group(1)
    funcs = pe.functions()
    starts = [f[0] for f in funcs]
    users = collections.defaultdict(set)
    for at, kind, tgt in scan(pe, names):
        if kind != 'lea':
            continue
        k = bisect.bisect_right(starts, at) - 1
        if k < 0 or at >= funcs[k][1]:
            continue
        ext = pe.function_extent(at)
        users[tgt].add(ext[0] if ext else funcs[k][0])
    rows = sorted((f, names[s], s, len(fs)) for s, fs in users.items() for f in fs)
    out = open(a.out, 'w', encoding='utf-8') if a.out else sys.stdout
    for f, n, s, c in rows:
        out.write('0x%x\t%s\t0x%x\t%d\n' % (f, n, s, c))
    print('%d names, %d functions' % (len(users), len(rows)), file=sys.stderr)


if __name__ == '__main__':
    main()
