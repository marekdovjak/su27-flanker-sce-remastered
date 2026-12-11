#!/usr/bin/env python3
"""A 3D model of the game (an aircraft: a tree of parts) -> Wavefront OBJ + MTL + parts.json.

usage: python -I tree2obj.py <dump dir> <tree_*.txt> <out.obj> [--units metres|game] [--lines]

Input is written by the shim with [Debug] TraceModels=1 (docs/f25-models.md):
  game\\models\\dump\\tree_<root>.txt   the nearest aircraft's tree as drawn: for every part its
                                     matrix and origin relative to the camera, the colours of its
                                     paint scheme, the palette
  game\\models\\dump\\<signature>.obj   each part's vertices, levels of detail and faces

Output, in the root's axes: +X nose, +Y up, +Z right wing.
  - one OBJ group per drawn part: "p<NN>_<signature>", "_m" if it is a mirrored copy
  - materials "c<colour>": <colour> is the game's 16-bit colour (low 5 bits: colour ramp, 0x0F00:
    intensity, 0x4000: lit by the sun, 0x0010: not shaded); Kd is a mid shade of its ramp
  - parts.json: for every group the part's matrix and origin in the root's axes (game units),
    its parent and depth, so that a changed model can be split back into the game's parts
Units: game units (about 63 per metre) or metres.
"""
import json
import math
import os
import re
import sys


def parse_tree(path):
    tree = {'parts': []}
    for line in open(path):
        w = line.split()
        if not w:
            continue
        if w[0] == 'palette':
            tree['palette'] = [int(x, 16) for x in w[1:]]
        elif w[0] == 'global':
            tree['global'] = [int(x, 16) for x in w[1:]]
        elif w[0] == 'ramps':
            tree['ramps'] = [int(x) for x in w[1:]]
        elif w[0] == 'base':
            tree['base'] = int(w[1])
        elif w[0] == 'colours':
            tree['colours'] = [int(x, 16) for x in w[1:]]
        elif w[0] == 'part':
            i = w.index('r')
            j = w.index('t')
            tree['parts'].append({'depth': int(w[1]), 'sig': w[2], 'shift': int(w[3]),
                                  'r': [int(x) for x in w[i + 1:j]], 't': [int(x) for x in w[j + 1:j + 4]]})
    return tree


def parse_model(path):
    m = {'v': [], 'lods': [], 'records': []}
    for line in open(path):
        if line.startswith('v '):
            m['v'].append(tuple(int(x) for x in line.split()[1:4]))
        elif line.startswith('# lod '):
            d, flags, faces, verts = (int(x) for x in line.split()[2:6])
            m['lods'].append((d, flags, faces, verts))
        elif line.startswith('# face '):
            head, _, tail = line[7:].partition(':')
            h = [int(x) for x in head.split()]
            t = tail.split()
            rec = {'kind': 'face', 'type': h[0], 'idx': h[1:], 'words': [int(x, 16) for x in t[:4]]}
            if 'normal' in t:
                k = t.index('normal')
                rec['normal'] = [int(x) for x in t[k + 1:k + 4]]
            m['records'].append(rec)
        elif line.startswith('# part ') or line.startswith('# record '):
            m['records'].append({'kind': 'other'})
    return m


def matrix(r):
    # camera x = (r0*x + r3*y + r6*z) / 16384 ...
    return [[r[0] / 16384, r[3] / 16384, r[6] / 16384],
            [r[1] / 16384, r[4] / 16384, r[7] / 16384],
            [r[2] / 16384, r[5] / 16384, r[8] / 16384]]


def mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def transpose(a):
    return [[a[j][i] for j in range(3)] for i in range(3)]


def apply(m, v):
    return [sum(m[i][k] * v[k] for k in range(3)) for i in range(3)]


def det(m):
    return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
            m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))


def skewed(m):
    """True for the shadow: the game flattens the model onto the ground, its axes are not square."""
    c = [[m[i][j] for i in range(3)] for j in range(3)]
    ln = [math.sqrt(sum(x * x for x in v)) or 1e-9 for v in c]
    return any(abs(sum(c[a][k] * c[b][k] for k in range(3))) / (ln[a] * ln[b]) > 0.1 for a, b in ((0, 1), (0, 2), (1, 2)))


def resolve(raw, tree):
    """The game's colour of a face (as 0x44E65C does), None if not drawn."""
    if raw == 0xFFFF:
        return None
    if raw & 0x8000:
        table = tree['global'] if raw & 0x4000 else tree['colours']
        i = raw & 0x3FFF
        raw = table[i] if i < len(table) else 0xFFFF
        if raw == 0xFFFF:
            return None
    return raw


def rgb(colour, tree):
    """A mid shade of the colour, from the palette (FUN_00434860 / FUN_00434920)."""
    pal, base = tree['palette'], tree['base']
    v = tree['ramps'][colour & 0x1F]
    lit = colour & 0x4000
    if (colour & 0x10) or (not (colour & 0xF00) and not lit):
        index = base + v
    else:
        ramp = 7 if v == 0xE else (0 if (v & 7) == 7 else v & 7)
        b = 190
        index = base + ((b >> 3) + 0x10 if ramp == 0 else (b >> 4) + (ramp + 2) * 0x10)
    c = pal[index & 0xFF]
    return ((c >> 16) & 255) / 255, ((c >> 8) & 255) / 255, (c & 255) / 255


def main():
    args = sys.argv[1:]
    units = 'game'
    lines = '--lines' in args
    if lines:
        args.remove('--lines')
    if '--units' in args:
        k = args.index('--units')
        units = args[k + 1]
        del args[k:k + 2]
    dump, tree_path, out = args
    tree = parse_tree(tree_path)
    # The tree may hold more than one pass of the root (the shadow): take the largest.
    passes, cur = [], None
    for p in tree['parts']:
        if p['depth'] == 0:
            cur = []
            passes.append(cur)
        if cur is not None:
            cur.append(p)
    parts = max(passes, key=len)
    root = parts[0]
    m0 = matrix(root['r'])
    m0t = transpose(m0)
    t0 = root['t']
    radius = None
    scale = 1 / 63 if units == 'metres' else 1
    models = {}
    obj, mtl, info = [], {}, []
    obj.append('# the game\'s %s, exported by tree2obj.py; axes +X nose, +Y up, +Z right wing; units: %s'
               % (root['sig'], 'metres (63 game units = 1 m)' if units == 'metres' else 'game units (about 63 per metre)'))
    obj.append('mtllib %s' % (os.path.splitext(os.path.basename(out))[0] + '.mtl'))
    nv = 0
    stack = []
    skip_below = None  # depth of a shadow being skipped, with all its parts
    for n, p in enumerate(parts):
        if skip_below is not None:
            if p['depth'] > skip_below:
                continue
            skip_below = None
        if p['sig'] not in models:
            models[p['sig']] = parse_model(os.path.join(dump, p['sig'] + '.obj'))
        m = models[p['sig']]
        mp = matrix(p['r'])
        local = mul(m0t, mp)  # the part's axes in the root's
        origin = apply(m0t, [p['t'][i] - t0[i] for i in range(3)])
        if n == 0:
            radius = max(math.sqrt(sum(c * c for c in v)) for v in m['v']) if m['v'] else 1000
        # (only right under the root: a part deeper down may be stretched, a gear strut)
        if n and ((p['depth'] == 1 and skewed(mp)) or math.sqrt(sum(c * c for c in origin)) > 4 * radius):
            skip_below = p['depth']  # the shadow on the ground
            continue
        while stack and stack[-1][1] >= p['depth']:
            stack.pop()
        parent = stack[-1][0] if stack else None
        name = 'p%02d_%s%s' % (n, p['sig'], '_m' if det(local) < 0 else '')
        stack.append((name, p['depth']))
        info.append({'group': name, 'signature': p['sig'], 'depth': p['depth'], 'parent': parent,
                     'matrix': local, 'origin': origin, 'mirrored': det(local) < 0, 'shift': p['shift']})
        lod = m['lods'][-1] if m['lods'] else (0, 6, len(m['records']), len(m['v']))
        flags, count = lod[1], lod[2]
        sh = 1 << p['shift']
        verts = [[(apply(local, [c * sh for c in v])[i] + origin[i]) for i in range(3)] for v in m['v']]
        obj.append('g %s' % name)
        for v in verts:
            obj.append('v %.3f %.3f %.3f' % tuple(c * scale for c in v))
        flip = det(local) < 0
        for rec in m['records'][:count]:
            if rec['kind'] != 'face':
                continue
            ty, idx = rec['type'], rec['idx']
            if any(i >= len(verts) for i in idx):
                continue
            if ty in (0, 1):
                if not (lines and flags & 2):
                    continue
                col = resolve(rec['words'][0], tree)
                if col is None:
                    continue
                mtl.setdefault(col, rgb(col, tree))
                obj.append('usemtl c%04x' % col)
                obj.append('l ' + ' '.join(str(nv + i + 1) for i in idx))
                continue
            if ty == 4 and not flags & 1:
                continue
            if ty not in (2, 3, 4) or len(idx) < 3:
                continue
            front = resolve(rec['words'][0], tree)
            back = resolve(rec['words'][1], tree) if ty in (2, 4) else None
            order = list(idx)
            if 'normal' in rec:
                # turn it to face where its normal points
                a, b, c = (m['v'][i] for i in order[:3])
                e1 = [b[k] - a[k] for k in range(3)]
                e2 = [c[k] - a[k] for k in range(3)]
                cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
                if sum(cr[k] * rec['normal'][k] for k in range(3)) < 0:
                    order.reverse()
            if flip:
                order.reverse()
            for col, o in ((front, order), (back, order[::-1])):
                if col is None or (o is not order and col == front):
                    continue
                mtl.setdefault(col, rgb(col, tree))
                obj.append('usemtl c%04x' % col)
                obj.append('f ' + ' '.join(str(nv + i + 1) for i in o))
        nv += len(verts)
    open(out, 'w').write('\n'.join(obj) + '\n')
    with open(os.path.splitext(out)[0] + '.mtl', 'w') as f:
        for col, (r, g, b) in sorted(mtl.items()):
            f.write('newmtl c%04x\nKd %.4f %.4f %.4f\nKa %.4f %.4f %.4f\nd 1\nillum 1\n\n' % (col, r, g, b, r, g, b))
    with open(os.path.splitext(out)[0] + '.parts.json', 'w') as f:
        json.dump({'root': root['sig'], 'units': units, 'parts': info}, f, indent=1)
    print('%s: %d parts, %d vertices, %d faces, %d colours' %
          (out, len(info), nv, sum(1 for l in obj if l.startswith('f ')), len(mtl)))


if __name__ == '__main__':
    main()
