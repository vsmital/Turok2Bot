#!/usr/bin/env python3
"""Build a multiplayer level from a height-grid layout into a pak the game loads with -file.

    python tools/t2map.py maps/arena1.py [-o out/maps/arena1.kpf] [--game <install dir>]

The layout module names platforms on a grid, jump pads, spawns and pickups. Cells outside
every platform are the void: a deep floor that kills. The pak holds the level, its static
meshes, a material file whose samplers name the game's own textures, and copies of
defs/mapInfo.txt and defs/hubInfo.txt from game.kpf with the level added to the multiplayer
hub. Sky, sun and actor templates are read from game.kpf when the pak is built.
"""
import argparse
import importlib.util
import math
import os
import re
import struct
import zipfile

DEFAULT_GAME = 'E:/SteamLibrary/steamapps/common/Turok 2 - Seeds of Evil'

# Region-set flags (Documentation/engine/ai.md, Region and set flags).
DRAW_SKY, WALL, DEATH_PIT = 0x100000, 0x8, 0x4000
JUMPPAD4 = 0x1000

# ---------------------------------------------------------------- container format

def pad8(b):
    return b + b'\0' * (-len(b) % 8)


def arr(es, items):
    data = b''.join(items) if isinstance(items, list) else items
    n = len(data) // es if es else 0
    return pad8(struct.pack('<II', es, n) + data)


def text(s):
    b = s.encode('latin-1') + b'\0'
    return arr(len(b), [b])


def table(children):
    head = 4 + 4 * (len(children) + 1)
    head += -head % 8
    offs, o = [], head
    for c in children:
        offs.append(o)
        o += len(c)
    offs.append(o)
    h = struct.pack('<I%dI' % len(offs), len(children), *offs)
    return pad8(h) + b''.join(children)


class Reader:
    def __init__(self, data):
        self.d = data

    def u(self, o):
        return struct.unpack_from('<I', self.d, o)[0]

    def tab(self, o):
        n = self.u(o)
        return [o + x for x in struct.unpack_from('<%dI' % (n + 1), self.d, o + 4)]

    def raw(self, o, end):
        return self.d[o:end]

    def text(self, o):
        es, n = self.u(o), self.u(o + 4)
        return self.d[o + 8:o + 8 + es * n].rstrip(b'\0').decode('latin-1')

    def section(self, i):
        n = self.u(0)
        offs = list(struct.unpack_from('<%dI' % n, self.d, 4)) + [len(self.d)]
        return offs[i], offs[i + 1]


def components(r, o):
    """[(name, {key: value})] of an actor's component table at o."""
    out = []
    for c in r.tab(o)[:-1]:
        ct = r.tab(c)
        props = {}
        if r.u(ct[1]):
            kv = r.tab(ct[1])
            for i in range(0, len(kv) - 1, 2):
                props[r.text(kv[i])] = r.text(kv[i + 1])
        out.append((r.text(ct[0]), props))
    return out


def actors(r):
    """[(record bytes, components)] of a level."""
    o, _ = r.section(5)
    out = []
    for a in r.tab(o)[:-1]:
        t = r.tab(a)
        out.append((r.raw(t[0] + 8, t[0] + 56), components(r, t[1])))
    return out


def comp_bytes(name, props):
    if not props:
        return table([text(name), table([])])
    kv = []
    for k, v in props.items():
        kv += [text(k), text(v)]
    return table([text(name), table(kv)])


def actor_bytes(typ, pos, yaw, comps, region, tid=-1):
    comps = [(n, dict(p, regionID=str(region)) if n == 'kexWorldComponent' else p) for n, p in comps]
    rec = struct.pack('<I3f3f3fiHH', typ & 0xffffffff, *pos, 1.0, 1.0, 1.0, yaw, 0.0, 0.0, tid, 0xf, 0)
    return table([arr(48, rec), table([comp_bytes(n, p) for n, p in comps])])

# ---------------------------------------------------------------- static meshes

def staticmesh(material, tris):
    """tris: [(p0, p1, p2)], each p = (x, y, z, u, v, nx, ny, nz)."""
    verts, idx, seen = [], [], {}
    for t in tris:
        for p in t:
            k = tuple(round(c, 4) for c in p)
            if k not in seen:
                seen[k] = len(verts)
                verts.append(p)
            idx.append(seen[k])
    assert len(verts) < 65536
    out = struct.pack('<I6I', 2, 0, 0, 0, 0, 0, 0) + struct.pack('<I', 1)
    out += material.encode() + b'\0' + struct.pack('<I', len(tris))
    out += struct.pack('<%dH' % len(idx), *idx) + struct.pack('<I', len(verts))
    out += b''.join(struct.pack('<8f', *p) for p in verts)
    bmin = [min(p[i] for p in verts) for i in range(3)]
    bmax = [max(p[i] for p in verts) for i in range(3)]
    return out, bmin, bmax


def placement(bmin, bmax):
    # -1 at +0x3c and +0x44 as in the developer's test maps, which carry no lightmaps.
    return struct.pack('<3f3f3f3f3fiIiIIIf', 0, 0, 0, 1, 1, 1, 0, 0, 0, *bmin, *bmax, -1, 0, -1, 0, 0, 0, 0.0)


def quad(a, b, c, d, n, uv):
    """Two triangles of the quad a b c d (counter-clockwise seen from n)."""
    p = [tuple(x) + uv(x) + n for x in (a, b, c, d)]
    return [(p[0], p[1], p[2]), (p[0], p[2], p[3])]

# ---------------------------------------------------------------- the level

class Level:
    def __init__(self, lay):
        self.g = lay.GRID
        self.void = lay.VOID
        self.cells = {}  # (i, j) -> (z, kind)
        for x0, y0, x1, y1, z, kind in lay.PLATFORMS:
            for i in range(x0, x1):
                for j in range(y0, y1):
                    self.cells[(i, j)] = (z, kind)
        self.pads = {}
        for k, (i, j, target, height, time) in enumerate(lay.PADS):
            assert (i, j) in self.cells, 'pad off a platform'
            self.pads[(i, j)] = k
        self.lay = lay
        xs = [i for i, _ in self.cells]
        ys = [j for _, j in self.cells]
        self.i0, self.i1 = min(xs) - 2, max(xs) + 3
        self.j0, self.j1 = min(ys) - 2, max(ys) + 3

    def h(self, i, j):
        c = self.cells.get((i, j))
        return c[0] if c else self.void

    def vz(self, i, j):
        """Height of grid corner (i, j): the highest of its four cells."""
        return max(self.h(i - 1, j - 1), self.h(i, j - 1), self.h(i - 1, j), self.h(i, j))

    def regions(self, set_floor, set_wall, set_void, set_pad):
        g = self.g
        vid, verts, tris = {}, [], []

        def v(i, j):
            if (i, j) not in vid:
                vid[(i, j)] = len(verts)
                verts.append((i * g, j * g, self.vz(i, j)))
            return vid[(i, j)]

        for i in range(self.i0, self.i1):
            for j in range(self.j0, self.j1):
                c = [v(i, j), v(i + 1, j), v(i + 1, j + 1), v(i, j + 1)]
                z = [verts[k][2] for k in c]
                # Split along the diagonal whose ends are level, so a raised corner stays in one triangle.
                halves = [(c[0], c[1], c[2]), (c[0], c[2], c[3])] if z[0] == z[2] or z[1] != z[3] else \
                         [(c[0], c[1], c[3]), (c[1], c[2], c[3])]
                for t in halves:
                    tz = [verts[k][2] for k in t]
                    if max(tz) - min(tz) > g * 0.75:
                        s = set_wall
                    elif (i, j) in self.pads:
                        s = set_pad + self.pads[(i, j)]
                    elif (i, j) in self.cells:
                        s = set_floor
                    else:
                        s = set_void
                    tris.append([s, list(t)])
        edges = {}
        for n, (_, t) in enumerate(tris):
            for k in range(3):
                edges.setdefault(frozenset((t[(k + 2) % 3], t[k])), []).append(n)
        out = []
        for n, (s, t) in enumerate(tris):
            nb = []
            for k in range(3):
                o = [x for x in edges[frozenset((t[(k + 2) % 3], t[k]))] if x != n]
                nb.append(o[0] if o else 0xffff)
            out.append((s, t, nb))
        return verts, out

    def meshes(self):
        """Triangles per material: flat tops, pad tops, and sides where the next cell is lower."""
        g, lay = self.g, self.lay
        top_uv = lambda p: (p[0] / lay.TILE, p[1] / lay.TILE)
        out = {}
        for (i, j), (z, kind) in self.cells.items():
            x0, y0, x1, y1 = i * g, j * g, (i + 1) * g, (j + 1) * g
            mat = 'pad' if (i, j) in self.pads else kind
            out.setdefault(mat, []).extend(quad((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), (0, 0, 1), top_uv))
            bottom = z - lay.THICK
            out.setdefault('under', []).extend(quad((x0, y1, bottom), (x1, y1, bottom), (x1, y0, bottom), (x0, y0, bottom), (0, 0, -1), top_uv))
            for di, dj, a, b, n in ((1, 0, (x1, y0), (x1, y1), (1, 0, 0)), (-1, 0, (x0, y1), (x0, y0), (-1, 0, 0)),
                                    (0, 1, (x1, y1), (x0, y1), (0, 1, 0)), (0, -1, (x0, y0), (x1, y0), (0, -1, 0))):
                lo = max(self.h(i + di, j + dj), bottom)
                if lo >= z:
                    continue
                side_uv = lambda p, n=n: ((p[1] if n[0] else p[0]) / lay.TILE, -p[2] / lay.TILE)
                out.setdefault('side', []).extend(quad((*a, lo), (*b, lo), (*b, z), (*a, z), n, side_uv))
        return out

    def floor_z(self, x, y):
        return self.h(math.floor(x / self.g), math.floor(y / self.g))

# ---------------------------------------------------------------- build

def build(lay, game):
    kpf = zipfile.ZipFile(os.path.join(game, 'game.kpf'))
    simple = Reader(kpf.read('levels/custom/test-simple.map'))
    name = lay.NAME
    lev = Level(lay)

    r2 = simple.tab(simple.section(2)[0])
    base_set = bytearray(simple.raw(r2[1] + 8, r2[1] + 8 + 96))

    def region_set(flags, f4=0):
        s = bytearray(base_set)
        struct.pack_into('<IHH', s, 0, flags, f4, 0)
        struct.pack_into('<4f', s, 0x10, *lay.FOG)
        return bytes(s)

    sets = [region_set(DRAW_SKY), region_set(DRAW_SKY | WALL), region_set(DRAW_SKY | DEATH_PIT)]
    for i, j, target, height, time in lay.PADS:
        s = bytearray(region_set(DRAW_SKY, JUMPPAD4))
        struct.pack_into('<3ff', s, 0x28, *target, height)
        s[0x57] = time
        sets.append(bytes(s))
    verts, tris = lev.regions(0, 1, 2, 3)
    sec2 = table([
        arr(16, [struct.pack('<4f', x, y, z, 0.0) for x, y, z in verts]),
        arr(96, sets),
        arr(18, [struct.pack('<9H', s, struct.unpack_from('<I', sets[s])[0] & 0xffff, *t, *nb, 0) for s, t, nb in tris]),
    ])
    g = lev.g
    lo = (lev.i0 * g - g, lev.j0 * g - g)
    hi = (lev.i1 * g + g, lev.j1 * g + g)
    sec3 = table([arr(2, struct.pack('<2H', 1, 1)), arr(8, struct.pack('<2f', *lo)), arr(8, struct.pack('<2f', *hi))])

    files, recs, paths = {}, [], []
    for mat, tris_m in sorted(lev.meshes().items()):
        path = 'models/t2b/%s_%s.staticmesh' % (name, mat)
        src = lay.MATERIALS[mat]
        data, bmin, bmax = staticmesh(src if src.startswith('materials/') else 'materials/t2b/%s/%s' % (name, mat), tris_m)
        files[path] = data
        recs.append(placement(bmin, bmax))
        paths.append(text(path))
    sec4 = table([table([arr(88, recs), table(paths)])])

    files['materials/t2b/%s.kmat' % name] = kmat(lay.MATERIALS)

    # Actors: sun from test-simple, spawn and pickups from shipped multiplayer levels.
    sun_rec, sun = next((rec, c) for rec, c in actors(simple) if c[0][0] == 'kexSunLightComponent')
    sun[0][1]['ambience'] = lay.AMBIENCE
    city = Reader(kpf.read('levels/mp/City-4.map'))
    start = next(c for rec, c in actors(city) if struct.unpack_from('<I', rec)[0] == 1120)
    ens = Reader(kpf.read('levels/n64/Endangered_species_(3).map'))
    gen = next(c for rec, c in actors(ens) if struct.unpack_from('<I', rec)[0] == 50014)
    items = item_ids(kpf)
    acts = [actor_bytes(struct.unpack_from('<i', sun_rec)[0], (0.0, 0.0, 2048.0), 0.0, sun, 0)]
    # Vertex lights as in the N64 levels: static meshes without lightmaps are lit only by these.
    light = next(c for rec, c in actors(ens) if c[0][0] == 'kexLightComponent')
    for x, y, z, color in lay.LIGHTS:
        comps = [(n, dict(p)) for n, p in light]
        comps[0][1].update({'bounds_min': '%f %f %f' % (lo[0], lo[1], lay.VOID), 'bounds_max': '%f %f %f' % (hi[0], hi[1], 4096.0),
                            'color': color, 'bVertex': '1', 'bLightmap': '0'})
        acts.append(actor_bytes(-1, (x, y, z), 0.0, comps, 0))
    for x, y, yaw in lay.SPAWNS:
        acts.append(actor_bytes(1120, (x, y, lev.floor_z(x, y)), math.radians(yaw), start, region_at(verts, tris, x, y)))
    for gid, obj, x, y in lay.PICKUPS:
        comps = [(n, dict(p)) for n, p in gen]
        for n, p in comps:
            if n == 'kexGeneratorComponent':
                p['singleObjectType'] = str(items[obj])
        acts.append(actor_bytes(gid, (x, y, lev.floor_z(x, y)), 0.0, comps, region_at(verts, tris, x, y)))
    sec5 = table(acts)

    sections = [arr(2, b''), simple.raw(*simple.section(1)), sec2, sec3, sec4, sec5,
                struct.pack('<II', 0, 0), table([]), struct.pack('<II', 0, 0)]
    files['levels/t2b/%s.map' % name] = table(sections)

    hub = kpf.read('defs/hubInfo.txt').decode('latin-1')
    m = list(re.finditer(r'(\n[ \t]*level_(\d+)\s+\S+)', hub[hub.index('kHub_Multiplayer'):]))[-1]
    at = hub.index('kHub_Multiplayer') + m.end()
    hub = hub[:at] + '\r\n    level_%d       %d' % (int(m.group(2)) + 1, lay.LEVEL_ID) + hub[at:]
    mi = kpf.read('defs/mapInfo.txt').decode('latin-1')
    mi += ('\r\nLevel %d { bEnableBloom FALSE saturation_color "0.0 0.0 0.0" saturation_power 1.0 maxZDrawDistance %d.0 '
           'scriptFile "scripts/map/generic_script.txt" levelFile "levels/t2b/%s.map" levelName "%s" }\r\n'
           % (lay.LEVEL_ID, lay.DRAW_DISTANCE, name, lay.TITLE))
    files['defs/hubInfo.txt'] = hub.encode('latin-1')
    files['defs/mapInfo.txt'] = mi.encode('latin-1')
    return files, len(tris), len(verts)


def region_at(verts, tris, x, y):
    """The highest region under (x, y)."""
    best, bz = -1, None
    for n, (_, t, _) in enumerate(tris):
        a, b, c = (verts[k] for k in t)
        d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if not d:
            continue
        l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d
        l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d
        l3 = 1 - l1 - l2
        if min(l1, l2, l3) >= 0:
            z = l1 * a[2] + l2 * b[2] + l3 * c[2]
            if bz is None or z > bz:
                best, bz = n, z
    return best


def kmat(materials):
    out = []
    for name, tex in materials.items():
        if tex.startswith('materials/'):
            continue
        out.append('material %s {\n    cull back\n    sort default\n    surface_type default\n    depthtest\n'
                   '    color_environment "0.000000 0.000000 0.000000 1.000000"\n'
                   '    color_diffuse "1.000000 1.000000 1.000000 1.000000"\n'
                   '    sampler "diffuse" 0 "%s" {\n        filter      linear_anisotropic\n        wrap        repeat\n    }\n}\n'
                   % (name, tex))
    return '\n'.join(out).encode()


def item_ids(kpf):
    common = kpf.read('defs/common.txt').decode('latin-1')
    return {k: int(v) for k, v in re.findall(r'#define\s+(kActor_\w+)\s+(\d+)', common)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('layout')
    ap.add_argument('-o')
    ap.add_argument('--game', default=DEFAULT_GAME)
    a = ap.parse_args()
    spec = importlib.util.spec_from_file_location('layout', a.layout)
    lay = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(lay)
    out = a.o or os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'out', 'maps', lay.NAME + '.kpf')
    files, nt, nv = build(lay, a.game)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_STORED) as z:
        for k in sorted(files):
            z.writestr(k, files[k])
    print('%s: %d regions, %d vertices, %d files' % (out, nt, nv, len(files)))


if __name__ == '__main__':
    main()
