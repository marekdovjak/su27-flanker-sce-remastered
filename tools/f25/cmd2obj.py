#!/usr/bin/env python3
"""Flanker 2.5 (Eagle Dynamics, 1999) .cmd shape -> Wavefront OBJ + MTL.

usage: python -I cmd2obj.py <file.cmd> <out.obj> [options]

  --lod N          LOD to export (0 = most detailed, default). Ignored without a LOD node.
  --all-lods       export every LOD (groups are prefixed lodN/)
  --arg K=V        set draw argument K to V (repeatable). All arguments default to 0.
                   arg 70 selects the paint scheme: 0 -> OKRAS-1, 0.1 -> OKRAS-2 ... 0.9 -> OKRAS-10
  --gear-down      shortcut for --arg 0=1 --arg 3=1 --arg 5=1 (landing gear extended)
  --raw            ignore conditions and animations: every mesh, stored coordinates
  --texdir DIR     write map_Kd paths relative to the OBJ pointing into DIR
  --swap-yz        write (x, -z, y) instead of the native (x, y, z) (for Z-up tools)
  --info           also print the node tree with the animation/condition records

Native axes (kept in the OBJ): +X forward (nose), +Y up, +Z right wing; right-handed,
metres, front faces counter-clockwise (matches the stored normals).
"""
import math
import os
import struct
import sys

BASE = 0x38          # all offsets inside the file are relative to this position

T_GROUP, T_ANIM, T_LOD, T_MESH = 0x0A, 0x0C, 0x1F, 0x22


class CmdFile:
    def __init__(self, path):
        self.path = path
        self.d = open(path, 'rb').read()
        d = self.d
        (self.tex_off, self.list_count, self.unk_off1, self.unk_off2,
         self.seg_off, self.seg_count) = struct.unpack_from('<6I', d, 0)
        self.bbox = struct.unpack_from('<6f', d, 0x18)
        self.radius, self.unk_f34 = struct.unpack_from('<2f', d, 0x30)
        # texture table: u32 count, then 32-byte zero-padded names
        to = BASE + self.tex_off
        n = struct.unpack_from('<I', d, to)[0]
        self.textures = [self._cstr(to + 4 + 32 * i, 32) for i in range(n)]
        # collision / hit segments: (p1, p2, length)
        self.segments = [struct.unpack_from('<7f', d, BASE + self.seg_off + 28 * i)
                         for i in range(self.seg_count)] if self.seg_count else []

    def _cstr(self, o, n):
        s = self.d[o:o + n]
        return s.split(b'\0', 1)[0].decode('latin-1')

    def u32(self, o):
        return struct.unpack_from('<I', self.d, BASE + o)[0]

    def f32(self, o):
        return struct.unpack_from('<f', self.d, BASE + o)[0]

    def node_type(self, o):
        return self.u32(o)

    def group(self, o):
        name = self._cstr(BASE + o + 4, 28)
        cnt, lst = self.u32(o + 0x24), self.u32(o + 0x28)
        return name, [self.u32(lst + 4 * i) for i in range(cnt)]

    def lod(self, o):
        n = self.u32(o + 4)
        dist = list(struct.unpack_from('<%df' % n, self.d, BASE + o + 8))
        kids = [self.u32(o + 0x48 + 4 * i) for i in range(n)]
        return dist, kids

    def anim(self, o):
        """0x0C node: list of 13-word records {op, p1[3], p2[3], r0, r1, a0, a1, w, arg}."""
        rec_off, n = self.u32(o + 4), self.u32(o + 8)
        recs = []
        for i in range(n):
            w = struct.unpack_from('<I6f4fII', self.d, BASE + rec_off + 52 * i)
            # w: op, p1(3), p2(3), r0, r1, a0, a1, w11(raw), arg
            recs.append(dict(op=w[0], p1=w[1:4], p2=w[4:7], r=(w[7], w[8]), a=(w[9], w[10]),
                             w11=w[11], arg=w[12]))
        return recs

    def mesh(self, o):
        f = struct.unpack_from('<22I', self.d, BASE + o)
        m = dict(off=o, tex=f[9] if f[9] != 0xFFFFFFFF else None, nv=f[15], nprim=f[17],
                 prim=f[18], fmt=f[16], flags=f[19], bbox_off=f[2], mat_off=f[5])
        d = self.d
        nv = m['nv']
        m['v'] = [struct.unpack_from('<3f', d, BASE + f[10] + 12 * i) for i in range(nv)]
        m['n'] = ([struct.unpack_from('<3f', d, BASE + f[11] + 12 * i) for i in range(nv)]
                  if f[11] else None)
        m['uv'] = ([struct.unpack_from('<2f', d, BASE + f[12] + 8 * i) for i in range(nv)]
                   if f[12] else None)
        if f[14]:
            ni = m['nprim'] * m['prim']
            idx = struct.unpack_from('<%dH' % ni, d, BASE + f[14])
            m['prims'] = [idx[i:i + m['prim']] for i in range(0, ni, m['prim'])]
        else:   # no index list (seen only on single-vertex light points): use vertices in order
            m['prims'] = [tuple(range(i, i + m['prim'])) for i in range(0, nv - m['prim'] + 1, m['prim'])]
            m['nprim'] = len(m['prims'])
        mo = BASE + m['mat_off']
        m['ambient'] = struct.unpack_from('<4f', d, mo)
        m['diffuse'] = struct.unpack_from('<4f', d, mo + 16)
        m['specular'] = struct.unpack_from('<4f', d, mo + 32)
        m['mat_extra'] = struct.unpack_from('<f', d, mo + 48)[0]
        return m


# ---------------------------------------------------------------- 3x4 affine matrices
IDENT = ((1.0, 0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0))


def mmul(a, b):
    r = []
    for i in range(3):
        row = []
        for j in range(4):
            s = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j]
            if j == 3:
                s += a[i][3]
            row.append(s)
        r.append(tuple(row))
    return tuple(r)


def xform(m, v):
    return (m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2] + m[0][3],
            m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2] + m[1][3],
            m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2] + m[2][3])


def translate(t):
    return ((1, 0, 0, t[0]), (0, 1, 0, t[1]), (0, 0, 1, t[2]))


def rot_axis(p, axis, deg):
    x, y, z = axis
    ln = math.sqrt(x * x + y * y + z * z) or 1.0
    x, y, z = x / ln, y / ln, z / ln
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    C = 1 - c
    r = ((c + x * x * C, x * y * C - z * s, x * z * C + y * s, 0),
         (y * x * C + z * s, c + y * y * C, y * z * C - x * s, 0),
         (z * x * C - y * s, z * y * C + x * s, c + z * z * C, 0))
    return mmul(translate(p), mmul(r, translate((-p[0], -p[1], -p[2]))))


def record_matrix(rec, args):
    """Matrix for one animation record (op 0/1/2) at the current argument value."""
    a0, a1 = rec['a']
    val = args.get(rec['arg'] & 0xFFFF, 0.0)
    t = 0.0 if a1 == a0 else (val - a0) / (a1 - a0)
    t = min(1.0, max(0.0, t))
    if rec['arg'] & 0x10000:                 # flag bit 16: reversed direction
        t = 1.0 - t
    r = rec['r'][0] + (rec['r'][1] - rec['r'][0]) * t
    p1, p2 = rec['p1'], rec['p2']
    ax = (p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2])
    if rec['op'] == 1:                       # rotation about axis p1->p2, degrees
        return IDENT if r == 0 else rot_axis(p1, ax, r)
    if rec['op'] == 0:                       # translation along p1->p2, metres
        ln = math.sqrt(sum(c * c for c in ax)) or 1.0
        return translate((ax[0] / ln * r, ax[1] / ln * r, ax[2] / ln * r))
    if rec['op'] == 2:                       # move p1 (t=0) -> p2 (t=1), scale r0 -> r1 (drag chute)
        s = r
        pos = (p1[0] + ax[0] * t, p1[1] + ax[1] * t, p1[2] + ax[2] * t)
        return ((s, 0, 0, pos[0] - s * p2[0]), (0, s, 0, pos[1] - s * p2[1]),
                (0, 0, s, pos[2] - s * p2[2]))
    return IDENT


def record_visible(rec, args):
    a0, a1 = rec['a']
    val = args.get(rec['arg'] & 0xFFFF, 0.0)
    return a0 - 1e-6 <= val <= a1 + 1e-6


# ---------------------------------------------------------------- traversal
def collect(cf, args, lods, raw=False, log=None):
    """Return list of (lod, path, mesh, matrix)."""
    out = []

    def walk_list(kids, path, lodi, mat, depth):
        for k in kids:
            t = cf.node_type(k)
            if t == T_ANIM:
                recs = cf.anim(k)
                if log:
                    log('%s0x0C @%x %s' % ('  ' * depth, k, ' '.join(
                        'op%d/arg%d%s[%g..%g]->[%g..%g]' % (r['op'], r['arg'] & 0xFFFF,
                                                           '*' if r['arg'] >> 16 else '',
                                                           r['a'][0], r['a'][1], r['r'][0], r['r'][1])
                        for r in recs)))
                if raw:
                    continue
                vis = True
                for r in recs:
                    if r['op'] == 3:
                        vis = vis and record_visible(r, args)
                    else:
                        mat = mmul(mat, record_matrix(r, args))
                if not vis:
                    return            # condition false: the rest of this group is skipped
            else:
                walk(k, path, lodi, mat, depth)

    def walk(o, path, lodi, mat, depth):
        t = cf.node_type(o)
        if t == T_GROUP:
            name, kids = cf.group(o)
            if log:
                log('%sGROUP @%x "%s" (%d)' % ('  ' * depth, o, name, len(kids)))
            walk_list(kids, path + [name] if name else path, lodi, mat, depth + 1)
        elif t == T_LOD:
            dist, kids = cf.lod(o)
            if log:
                log('%sLOD @%x switch distances %s' % ('  ' * depth, o, ['%.0f' % x for x in dist]))
            for i, k in enumerate(kids):
                if lods is None or i in lods:
                    walk(k, path, i, mat, depth + 1)
        elif t == T_MESH:
            m = cf.mesh(o)
            if log:
                log('%sMESH @%x tex=%s nv=%d %s=%d' % ('  ' * depth, o,
                    cf.textures[m['tex']] if m['tex'] is not None else '-', m['nv'],
                    {3: 'tris', 2: 'lines', 1: 'points'}.get(m['prim'], '?'), m['nprim']))
            out.append((lodi, path, m, mat))
        elif t == T_ANIM:
            walk_list([o], path, lodi, mat, depth)
        else:
            raise ValueError('unknown node type %#x at %#x' % (t, o))

    walk(0, [], 0, IDENT, 0)
    return out


def sanitize(s):
    return ''.join(c if c.isalnum() or c in '-_.' else '_' for c in s) or 'unnamed'


def write_obj(cf, items, obj_path, texdir=None, swap_yz=False, multi_lod=False):
    base = os.path.splitext(obj_path)[0]
    mtl_path = base + '.mtl'
    mats = {}
    lines = ['# exported from %s by cmd2obj.py' % os.path.basename(cf.path),
             '# units: metres; axes: %s' % ('+X nose, +Z up, -Y right wing' if swap_yz
                                             else '+X nose, +Y up, +Z right wing'),
             'mtllib %s' % os.path.basename(mtl_path)]
    vbase = tbase = nbase = 1
    stats = dict(meshes=0, verts=0, tris=0, lines=0, points=0)
    def outv(p):
        x, y, z = p
        if swap_yz:
            return (x, -z, y)
        return (x, y, z)

    for idx, (lodi, path, m, mat) in enumerate(items):
        key = (m['tex'], m['ambient'], m['diffuse'], m['specular'])
        if key not in mats:
            tn = cf.textures[m['tex']] if m['tex'] is not None else None
            mats[key] = ('tex_%s' % sanitize(os.path.splitext(tn)[0]) if tn else 'col') + '_%d' % len(mats), m
        mname = mats[key][0]
        gname = '/'.join(sanitize(p) for p in path) or 'root'
        if multi_lod:
            gname = 'lod%d/%s' % (lodi, gname)
        lines.append('o %s#%x' % (gname, m['off']))
        lines.append('g %s' % gname)
        lines.append('usemtl %s' % mname)
        nm = None
        if mat is not IDENT:
            # normal matrix = rotation part (transforms are rigid or uniform scale)
            nm = tuple(tuple(mat[i][:3]) + (0.0,) for i in range(3))
        for v in m['v']:
            lines.append('v %.6f %.6f %.6f' % outv(xform(mat, v)))
        if m['uv']:
            for u, v in m['uv']:
                lines.append('vt %.6f %.6f' % (u, 1.0 - v))
        if m['n']:
            for n in m['n']:
                if nm:
                    n = xform(nm, n)
                lines.append('vn %.6f %.6f %.6f' % outv(n))
        for pr in m['prims']:
            if m['prim'] == 3:
                order = pr
                if m['uv'] and m['n']:
                    lines.append('f ' + ' '.join('%d/%d/%d' % (vbase + i, tbase + i, nbase + i) for i in order))
                elif m['n']:
                    lines.append('f ' + ' '.join('%d//%d' % (vbase + i, nbase + i) for i in order))
                elif m['uv']:
                    lines.append('f ' + ' '.join('%d/%d' % (vbase + i, tbase + i) for i in order))
                else:
                    lines.append('f ' + ' '.join('%d' % (vbase + i) for i in order))
                stats['tris'] += 1
            elif m['prim'] == 2:
                lines.append('l %d %d' % (vbase + pr[0], vbase + pr[1]))
                stats['lines'] += 1
            else:
                lines.append('p %d' % (vbase + pr[0]))
                stats['points'] += 1
        vbase += m['nv']
        if m['uv']:
            tbase += m['nv']
        if m['n']:
            nbase += m['nv']
        stats['meshes'] += 1
        stats['verts'] += m['nv']
    with open(obj_path, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    ml = ['# materials for %s' % os.path.basename(obj_path)]
    for key, (mname, m) in mats.items():
        a, dfs, s = m['ambient'], m['diffuse'], m['specular']
        ml += ['', 'newmtl %s' % mname,
               'Ka %.4f %.4f %.4f' % a[:3], 'Kd %.4f %.4f %.4f' % dfs[:3], 'Ks %.4f %.4f %.4f' % s[:3],
               'Ns %.1f' % 20.0, 'd %.4f' % dfs[3], 'illum 2']
        if m['tex'] is not None:
            tn = cf.textures[m['tex']]
            if texdir:
                tp = os.path.join(texdir, tn)
                tn = os.path.relpath(tp, os.path.dirname(os.path.abspath(obj_path))).replace('\\', '/')
            ml.append('map_Kd %s' % tn)
    with open(mtl_path, 'w', newline='\n') as f:
        f.write('\n'.join(ml) + '\n')
    return stats


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    src, dst = argv[1], argv[2]
    lods, args, raw, info, texdir, swap = {0}, {}, False, False, None, False
    i = 3
    while i < len(argv):
        a = argv[i]
        if a == '--lod':
            lods = {int(argv[i + 1])}; i += 1
        elif a == '--all-lods':
            lods = None
        elif a == '--arg':
            k, v = argv[i + 1].split('='); args[int(k)] = float(v); i += 1
        elif a == '--gear-down':
            args.update({0: 1.0, 3: 1.0, 5: 1.0})
        elif a == '--raw':
            raw = True
        elif a == '--info':
            info = True
        elif a == '--texdir':
            texdir = argv[i + 1]; i += 1
        elif a == '--swap-yz':
            swap = True
        else:
            print('unknown option', a); return 2
        i += 1
    cf = CmdFile(src)
    items = collect(cf, args, lods, raw=raw, log=print if info else None)
    st = write_obj(cf, items, dst, texdir=texdir, swap_yz=swap, multi_lod=lods is None)
    print('%s: %d meshes, %d vertices, %d triangles, %d lines, %d points -> %s' % (
        os.path.basename(src), st['meshes'], st['verts'], st['tris'], st['lines'], st['points'], dst))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
