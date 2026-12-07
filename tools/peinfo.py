#!/usr/bin/env python3
"""Identity, sections, imports and function count of a PE32+ image.

    tools/peinfo.py vendor/<build>/Turok2.exe [--imports]
"""
import argparse
import collections
import hashlib
import math

from pe import PE


def entropy(b):
    if not b:
        return 0.0
    c = collections.Counter(b)
    return -sum(v / len(b) * math.log2(v / len(b)) for v in c.values())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('--imports', action='store_true')
    a = ap.parse_args()
    pe = PE(a.exe)
    print('sha256    ', hashlib.sha256(pe.data).hexdigest())
    print('timestamp  0x%08x' % pe.timestamp)
    print('base       0x%x' % pe.base)
    print('entry      0x%x (%s)' % (pe.entry, pe.section_of(pe.entry).name))
    print('codeview  ', pe.codeview())
    print('functions  %d (.pdata)' % len(pe.functions()))
    for s in pe.sections:
        print('  %-9s va 0x%07x vsize 0x%07x entropy %.2f'
              % (s.name, s.va, s.vsize, entropy(pe.section_bytes(s)[:4 << 20])))
    imps = pe.imports()
    for dll, syms in imps.items():
        print('import     %s (%d)' % (dll, len(syms)))
        if a.imports:
            for name, iat in syms:
                print('             0x%x %s' % (iat, name))


if __name__ == '__main__':
    main()
