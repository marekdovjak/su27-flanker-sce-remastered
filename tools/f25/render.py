#!/usr/bin/env python3
"""Tiny pure-python software rasterizer for previewing the OBJ exported by cmd2obj.py.

usage: python -I render.py <model.obj> <out_prefix> [--size W H] [--ss N] [--notex]
Writes <out_prefix>_front.png, _side.png, _top.png, _34.png (orthographic views).
Reads the .mtl and its map_Kd textures (BMP 24-bit, TGA 24/32-bit uncompressed).
Axes assumed: +X nose, +Y up, +Z right wing.
"""
import math
import os
import struct
import sys
import zlib


def load_bmp(path):
    d = open(path, 'rb').read()
    off = struct.unpack_from('<I', d, 10)[0]
    w, h = struct.unpack_from('<ii', d, 18)
    bpp = struct.unpack_from('<H', d, 28)[0]
    if bpp != 24:
        raise ValueError('only 24-bit BMP supported: %s' % path)
    stride = (w * 3 + 3) & ~3
    rows = []
    for y in range(abs(h)):
        r = d[off + y * stride: off + y * stride + w * 3]
        rows.append([(r[3 * x + 2], r[3 * x + 1], r[3 * x], 255) for x in range(w)])
    if h > 0:          # stored bottom-up -> make rows[0] the bottom row
        pass
    else:
        rows.reverse()
    return w, abs(h), rows   # rows[0] = bottom row (OBJ v = 0)


def load_tga(path):
    d = open(path, 'rb').read()
    idl, cmt, itype = d[0], d[1], d[2]
    w, h, bpp, desc = struct.unpack_from('<HHBB', d, 12)
    if itype != 2 or bpp not in (24, 32):
        raise ValueError('only uncompressed true-colour TGA supported: %s' % path)
    p = 18 + idl
    n = bpp // 8
    rows = []
    for y in range(h):
        r = d[p + y * w * n: p + (y + 1) * w * n]
        rows.append([(r[n * x + 2], r[n * x + 1], r[n * x], r[n * x + 3] if n == 4 else 255) for x in range(w)])
    if desc & 0x20:    # top-left origin
        rows.reverse()
    return w, h, rows


def load_tex(path):
    try:
        if path.lower().endswith('.bmp'):
            return load_bmp(path)
        if path.lower().endswith('.tga'):
            return load_tga(path)
    except (OSError, ValueError) as e:
        print('texture skipped:', e)
    return None


def load_obj(path):
    V, VT, VN, faces, lines = [], [], [], [], []
    mats, cur = {}, None
    base = os.path.dirname(path)
    for ln in open(path):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'mtllib':
            mats = load_mtl(os.path.join(base, p[1]))
        elif p[0] == 'v':
            V.append(tuple(map(float, p[1:4])))
        elif p[0] == 'vt':
            VT.append(tuple(map(float, p[1:3])))
        elif p[0] == 'vn':
            VN.append(tuple(map(float, p[1:4])))
        elif p[0] == 'usemtl':
            cur = p[1]
        elif p[0] == 'f':
            vs = []
            for t in p[1:]:
                a = t.split('/')
                vs.append((int(a[0]) - 1, int(a[1]) - 1 if len(a) > 1 and a[1] else None,
                           int(a[2]) - 1 if len(a) > 2 and a[2] else None))
            for i in range(1, len(vs) - 1):
                faces.append((vs[0], vs[i], vs[i + 1], cur))
        elif p[0] == 'l':
            lines.append((int(p[1]) - 1, int(p[2]) - 1, cur))
    return V, VT, VN, faces, lines, mats


def load_mtl(path):
    mats, cur = {}, None
    base = os.path.dirname(path)
    for ln in open(path):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'newmtl':
            cur = mats.setdefault(p[1], {'Kd': (0.8, 0.8, 0.8), 'd': 1.0, 'tex': None})
        elif p[0] == 'Kd':
            cur['Kd'] = tuple(map(float, p[1:4]))
        elif p[0] == 'd':
            cur['d'] = float(p[1])
        elif p[0] == 'map_Kd':
            cur['tex'] = load_tex(os.path.normpath(os.path.join(base, ' '.join(p[1:]))))
    return mats


def write_png(path, w, h, pix):
    raw = b''.join(b'\0' + bytes(pix[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    def chunk(t, data):
        c = struct.pack('>I', len(data)) + t + data
        return c + struct.pack('>I', zlib.crc32(t + data) & 0xffffffff)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    open(path, 'wb').write(png)


def view_matrix(yaw, pitch):
    """Rows = screen right, screen up, towards viewer (camera looks along -forward)."""
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    # camera direction (from model to camera)
    back = (cp * cy, sp, cp * sy)
    up0 = (0.0, 1.0, 0.0) if abs(sp) < 0.99 else (cy, 0.0, sy)   # top/bottom: nose up
    right = (up0[1] * back[2] - up0[2] * back[1], up0[2] * back[0] - up0[0] * back[2],
             up0[0] * back[1] - up0[1] * back[0])
    ln = math.sqrt(sum(c * c for c in right))
    right = tuple(c / ln for c in right)
    up = (back[1] * right[2] - back[2] * right[1], back[2] * right[0] - back[0] * right[2],
          back[0] * right[1] - back[1] * right[0])
    return right, up, back


def render(model, out, yaw, pitch, W, H, ss, use_tex, title):
    V, VT, VN, faces, lines, mats = model
    right, up, back = view_matrix(yaw, pitch)
    P = [(sum(v[i] * right[i] for i in range(3)), sum(v[i] * up[i] for i in range(3)),
          sum(v[i] * back[i] for i in range(3))) for v in V]
    xs = [p[0] for p in P]; ys = [p[1] for p in P]
    w, h = W * ss, H * ss
    scale = 0.92 * min(w / (max(xs) - min(xs)), h / (max(ys) - min(ys)))
    cx, cy = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    S = [(w / 2 + (p[0] - cx) * scale, h / 2 - (p[1] - cy) * scale, p[2]) for p in P]
    zb = [-1e30] * (w * h)
    col = [None] * (w * h)
    # light from the upper front-left of the camera (view-relative, so every view is lit)
    light = tuple(0.75 * back[i] + 0.55 * up[i] - 0.35 * right[i] for i in range(3))
    ln = math.sqrt(sum(c * c for c in light)); light = tuple(c / ln for c in light)
    opaque = [f for f in faces if mats.get(f[3], {}).get('d', 1.0) > 0.99]
    trans = [f for f in faces if mats.get(f[3], {}).get('d', 1.0) <= 0.99]
    for group, blend in ((opaque, False), (trans, True)):
        for (a, b, c, mn) in group:
            m = mats.get(mn, {'Kd': (0.8, 0.8, 0.8), 'd': 1.0, 'tex': None})
            tex = m['tex'] if use_tex else None
            pa, pb, pc = S[a[0]], S[b[0]], S[c[0]]
            area = (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0])
            if area == 0:
                continue
            # flat shading from the geometric normal (two-sided)
            va, vb, vc = V[a[0]], V[b[0]], V[c[0]]
            e1 = [vb[i] - va[i] for i in range(3)]; e2 = [vc[i] - va[i] for i in range(3)]
            n = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
            nl = math.sqrt(sum(x * x for x in n)) or 1
            n = tuple(x / nl for x in n)
            if sum(n[i] * back[i] for i in range(3)) < 0:
                n = tuple(-x for x in n)
            shade = 0.35 + 0.65 * max(0.0, sum(n[i] * light[i] for i in range(3)))
            kd = m['Kd']
            uvs = (VT[a[1]], VT[b[1]], VT[c[1]]) if tex and a[1] is not None else None
            x0 = max(0, int(min(pa[0], pb[0], pc[0]))); x1 = min(w - 1, int(max(pa[0], pb[0], pc[0])) + 1)
            y0 = max(0, int(min(pa[1], pb[1], pc[1]))); y1 = min(h - 1, int(max(pa[1], pb[1], pc[1])) + 1)
            inv = 1.0 / area
            alpha = m['d']
            for y in range(y0, y1 + 1):
                py = y + 0.5
                for x in range(x0, x1 + 1):
                    px = x + 0.5
                    w0 = ((pb[0] - px) * (pc[1] - py) - (pb[1] - py) * (pc[0] - px)) * inv
                    w1 = ((pc[0] - px) * (pa[1] - py) - (pc[1] - py) * (pa[0] - px)) * inv
                    w2 = 1.0 - w0 - w1
                    if w0 < 0 or w1 < 0 or w2 < 0:
                        continue
                    z = w0 * pa[2] + w1 * pb[2] + w2 * pc[2]
                    k = y * w + x
                    if z <= zb[k]:
                        continue
                    if uvs:
                        u = w0 * uvs[0][0] + w1 * uvs[1][0] + w2 * uvs[2][0]
                        v = w0 * uvs[0][1] + w1 * uvs[1][1] + w2 * uvs[2][1]
                        tw, th, rows = tex
                        t = rows[int((v % 1.0) * th) % th][int((u % 1.0) * tw) % tw]
                        r, g, bl = t[0] * shade, t[1] * shade, t[2] * shade
                        ta = t[3] / 255.0
                        if ta < 0.5 and not blend:
                            continue
                    else:
                        r, g, bl = kd[0] * 255 * shade, kd[1] * 255 * shade, kd[2] * 255 * shade
                    if blend:
                        old = col[k] or (235, 235, 240)
                        r = old[0] * (1 - alpha) + r * alpha
                        g = old[1] * (1 - alpha) + g * alpha
                        bl = old[2] * (1 - alpha) + bl * alpha
                        col[k] = (r, g, bl)
                        continue
                    zb[k] = z
                    col[k] = (r, g, bl)
    # lines (wires / chute ropes)
    for (a, b, mn) in lines:
        kd = mats.get(mn, {'Kd': (0.2, 0.2, 0.2)})['Kd']
        pa, pb = S[a], S[b]
        nstep = int(max(abs(pb[0] - pa[0]), abs(pb[1] - pa[1]))) + 1
        for i in range(nstep + 1):
            t = i / nstep
            x, y, z = int(pa[0] + (pb[0] - pa[0]) * t), int(pa[1] + (pb[1] - pa[1]) * t), pa[2] + (pb[2] - pa[2]) * t
            if 0 <= x < w and 0 <= y < h and z >= zb[y * w + x] - 0.05:
                col[y * w + x] = (kd[0] * 200, kd[1] * 200, kd[2] * 200)
    # downsample
    pix = bytearray(W * H * 3)
    bg = (235, 235, 240)
    for y in range(H):
        for x in range(W):
            r = g = b = 0
            for sy in range(ss):
                row = (y * ss + sy) * w
                for sx in range(ss):
                    c = col[row + x * ss + sx] or bg
                    r += c[0]; g += c[1]; b += c[2]
            n = ss * ss
            o = (y * W + x) * 3
            pix[o] = min(255, int(r / n)); pix[o + 1] = min(255, int(g / n)); pix[o + 2] = min(255, int(b / n))
    write_png(out, W, H, pix)
    print('wrote', out)


def main(argv):
    src, prefix = argv[1], argv[2]
    W, H, ss, use_tex = 1000, 640, 2, True
    views = None
    i = 3
    while i < len(argv):
        if argv[i] == '--size':
            W, H = int(argv[i + 1]), int(argv[i + 2]); i += 2
        elif argv[i] == '--ss':
            ss = int(argv[i + 1]); i += 1
        elif argv[i] == '--notex':
            use_tex = False
        elif argv[i] == '--views':
            views = argv[i + 1].split(','); i += 1
        i += 1
    model = load_obj(src)
    allv = {
        'front': (0.0, 0.0),                                  # looking from the nose
        'side': (math.radians(-90), 0.0),                     # from the left (port) side
        'top': (0.0, math.radians(89.9)),                     # from above
        '34': (math.radians(-35), math.radians(25)),          # front-left, above
        'rear34': (math.radians(-150), math.radians(20)),     # rear-left, above
        'bottom': (0.0, math.radians(-89.9)),
    }
    for name in (views or ['front', 'side', 'top', '34']):
        yaw, pitch = allv[name]
        render(model, '%s_%s.png' % (prefix, name), yaw, pitch, W, H, ss, use_tex, name)


if __name__ == '__main__':
    main(sys.argv)
