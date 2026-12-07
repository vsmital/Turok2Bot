#!/usr/bin/env python3
"""List console commands from their static records in .data.

    tools/commands.py vendor/<build>/Turok2.exe

A record is {char *name, 0, handler, 0}: a pointer to a lowercase identifier in
.rdata, a zero qword, then a pointer into .text. Prints record RVA, handler RVA, name.
"""
import re
import sys

from pe import PE

NAME = re.compile(r'^[a-z_][a-z0-9_.+-]{1,40}$')


def main():
    pe = PE(sys.argv[1])
    text, rdata = pe.section('.text'), pe.section('.rdata')
    lo, hi = pe.base + text.va, pe.base + text.va + text.vsize
    rows = []
    for s in pe.sections:
        if s.name != '.data':
            continue
        for at in range(s.va, s.va + s.rsize - 24, 8):
            name, zero, fn = pe.u64(at), pe.u64(at + 8), pe.u64(at + 16)
            if zero != 0 or not (lo <= (fn or 0) < hi) or not name:
                continue
            r = name - pe.base
            if r not in rdata:
                continue
            n = pe.cstr(r, 48)
            if n and NAME.match(n):
                rows.append((n, at, fn - pe.base))
    for n, at, fn in sorted(rows):
        print('0x%x\t0x%x\t%s' % (at, fn, n))
    print('%d commands' % len(rows), file=sys.stderr)


if __name__ == '__main__':
    main()
