# Menus, accelerators and string table of a PE file (e.g. the editor's SU27.EXE): which command
# number each menu item, key and tooltip has.
#   python -I tools\res.py game\SU27.EXE [menu|accel|string ...]
import struct, sys
sys.path.insert(0, __import__('os').path.dirname(__file__))
from pe import PE

RT = {4: 'menu', 9: 'accel', 6: 'string'}


def walk(p):
    pe_off = struct.unpack_from('<I', p.d, 0x3c)[0]
    rsrc_rva = struct.unpack_from('<I', p.d, pe_off + 24 + 96 + 2 * 8)[0]
    base = p.off(rsrc_rva)

    def entries(o):
        nn, ni = struct.unpack_from('<HH', p.d, o + 12)
        for i in range(nn + ni):
            name, off = struct.unpack_from('<II', p.d, o + 16 + 8 * i)
            yield name, off

    for t, o1 in entries(base):
        for n, o2 in entries(base + (o1 & 0x7fffffff)):
            for _, o3 in entries(base + (o2 & 0x7fffffff)):
                rva, size = struct.unpack_from('<II', p.d, base + o3)
                yield t, n, p.d[p.off(rva):p.off(rva) + size]


def wstr(b, o):
    e = o
    while b[e:e + 2] != b'\0\0':
        e += 2
    return b[o:e].decode('utf-16le'), e + 2


def menu(b):
    o, depth = 4, 0
    while o < len(b):
        flags = struct.unpack_from('<H', b, o)[0]; o += 2
        if flags & 0x10:  # MF_POPUP
            s, o = wstr(b, o)
            print('  ' * depth + '[%s]' % s)
            depth += 1
        else:
            cid = struct.unpack_from('<H', b, o)[0]; o += 2
            s, o = wstr(b, o)
            print('  ' * depth + '%5d 0x%04x %s' % (cid, cid, s or '----'))
        if flags & 0x80:  # MF_END
            depth -= 1
            if depth < 0:
                break


def accel(b):
    for o in range(0, len(b), 8):
        f, key, cid = struct.unpack_from('<HHH', b, o)
        print('  flags 0x%02x key 0x%02x %r -> %d 0x%04x' % (f, key, chr(key) if 32 < key < 127 else '', cid, cid))


def string(b, n):
    o = 0
    for i in range(16):
        ln = struct.unpack_from('<H', b, o)[0]; o += 2
        if ln:
            cid = (n - 1) * 16 + i
            print('  %5d 0x%04x %s' % (cid, cid, b[o:o + 2 * ln].decode('utf-16le').replace('\n', ' | ')))
        o += 2 * ln


p = PE(sys.argv[1])
want = sys.argv[2:] or list(RT.values())
for t, n, b in walk(p):
    if RT.get(t) not in want:
        continue
    if t != 6:
        print('== %s %s' % (RT[t], n))
    {4: lambda: menu(b), 9: lambda: accel(b), 6: lambda: string(b, n)}[t]()
