"""Minimal PE32+ reader (stdlib only), shared by the analysis tools."""
import re
import struct


class Section:
    def __init__(self, name, va, vsize, raw, rsize):
        self.name, self.va, self.vsize, self.raw, self.rsize = name, va, vsize, raw, rsize

    def __contains__(self, rva):
        return self.va <= rva < self.va + max(self.vsize, self.rsize)


class PE:
    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as f:
            self.data = f.read()
        d = self.data
        pe = struct.unpack_from('<I', d, 0x3C)[0]
        if d[pe:pe + 4] != b'PE\0\0':
            raise ValueError('not a PE file')
        nsec, = struct.unpack_from('<H', d, pe + 6)
        optsz, = struct.unpack_from('<H', d, pe + 20)
        opt = pe + 24
        if struct.unpack_from('<H', d, opt)[0] != 0x20B:
            raise ValueError('not PE32+')
        self.entry, = struct.unpack_from('<I', d, opt + 16)
        self.base, = struct.unpack_from('<Q', d, opt + 24)
        self.timestamp, = struct.unpack_from('<I', d, pe + 8)
        ndirs, = struct.unpack_from('<I', d, opt + 108)
        self.dirs = [struct.unpack_from('<II', d, opt + 112 + 8 * i) for i in range(ndirs)]
        self.sections = []
        for i in range(nsec):
            o = opt + optsz + 40 * i
            name = d[o:o + 8].rstrip(b'\0').decode('latin1')
            vsize, va, rsize, raw = struct.unpack_from('<IIII', d, o + 8)
            self.sections.append(Section(name, va, vsize, raw, rsize))

    def section(self, name):
        return next(s for s in self.sections if s.name == name)

    def section_of(self, rva):
        return next((s for s in self.sections if rva in s), None)

    def off(self, rva):
        s = self.section_of(rva)
        if s is None or rva - s.va >= s.rsize:
            return None
        return s.raw + rva - s.va

    def bytes(self, rva, n):
        o = self.off(rva)
        return None if o is None else self.data[o:o + n]

    def u32(self, rva):
        b = self.bytes(rva, 4)
        return None if b is None or len(b) < 4 else struct.unpack('<I', b)[0]

    def u64(self, rva):
        b = self.bytes(rva, 8)
        return None if b is None or len(b) < 8 else struct.unpack('<Q', b)[0]

    def cstr(self, rva, limit=512):
        b = self.bytes(rva, limit)
        return None if b is None else b.split(b'\0', 1)[0].decode('latin1')

    def section_bytes(self, s):
        return self.data[s.raw:s.raw + s.rsize]

    def functions(self):
        """(begin, end, unwind) RVAs from the exception directory (.pdata)."""
        rva, size = self.dirs[3]
        out = []
        for i in range(size // 12):
            out.append(struct.unpack('<III', self.bytes(rva + 12 * i, 12)))
        return out

    def function_extent(self, rva):
        """(begin, end) of the function holding rva, joining chained-unwind fragments."""
        funcs = self.functions()
        idx = {f[0]: i for i, f in enumerate(funcs)}
        k = next((i for i, f in enumerate(funcs) if f[0] <= rva < f[1]), None)
        if k is None:
            return None

        def chained(i):
            b = self.bytes(funcs[i][2] & ~1, 4)
            return b is not None and (b[0] >> 3) & 0x4

        def parent(i):
            u = funcs[i][2] & ~1
            n = self.bytes(u, 4)[2]
            return idx.get(self.u32(u + 4 + 2 * ((n + 1) & ~1)))

        seen = set()
        while chained(k) and k not in seen:
            seen.add(k)
            p = parent(k)
            if p is None:
                break
            k = p
        begin, end = funcs[k][0], funcs[k][1]
        while end in idx and chained(idx[end]):
            end = funcs[idx[end]][1]
        return begin, end

    def imports(self):
        """{dll: [(name, iat_rva)]}"""
        rva, _ = self.dirs[1]
        out = {}
        while True:
            desc = self.bytes(rva, 20)
            olt, _, _, name, iat = struct.unpack('<IIIII', desc)
            if not name:
                return out
            dll = self.cstr(name)
            thunk = olt or iat
            entries = []
            i = 0
            while True:
                v = self.u64(thunk + 8 * i)
                if not v:
                    break
                sym = '#%d' % (v & 0xFFFF) if v >> 63 else self.cstr((v & 0x7FFFFFFF) + 2)
                entries.append((sym, iat + 8 * i))
                i += 1
            out[dll] = entries
            rva += 20

    def codeview(self):
        """(pdb path, guid hex, age) from the debug directory, or None."""
        rva, size = self.dirs[6]
        for i in range(size // 28):
            typ, _, rawrva, _ = struct.unpack_from('<IIII', self.bytes(rva + 28 * i, 28), 12)
            if typ == 2:
                b = self.bytes(rawrva, 24)
                if b[:4] == b'RSDS':
                    return self.cstr(rawrva + 24), b[4:20].hex(), struct.unpack('<I', b[20:24])[0]
        return None

    def strings(self, minlen=5, sections=('.rdata', '.data')):
        """Yield (rva, kind, text) for ASCII and UTF-16LE strings."""
        for s in self.sections:
            if s.name not in sections:
                continue
            blob = self.section_bytes(s)
            for m in re.finditer(rb'[\x20-\x7e\t]{%d,}' % minlen, blob):
                yield s.va + m.start(), 'a', m.group().decode('latin1')
            for m in re.finditer(rb'(?:[\x20-\x7e]\x00){%d,}' % minlen, blob):
                yield s.va + m.start(), 'w', m.group().decode('utf-16le')
