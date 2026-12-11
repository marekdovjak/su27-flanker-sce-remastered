# InstallShield 5/6 cabinet reader (after unshield). usage: iscab.py <data1.hdr> list|extract <outdir> [pattern]
import struct, sys, os, zlib, fnmatch
hdr_path = sys.argv[1]; base = os.path.dirname(hdr_path)
h = open(hdr_path, 'rb').read()
sig, version, volinfo, cdo, cds = struct.unpack_from('<5I', h, 0)
assert sig == 0x28635349, hex(sig)
if version >> 24 == 1: major = (version >> 12) & 0xf
elif version >> 24 in (2, 4): major = (version & 0xffff) // 100 if version & 0xffff else 0
else: major = 0
if major == 0: major = 6
ft_off, _, ft_size, ft_size2, dir_count = struct.unpack_from('<IIIII', h, cdo + 0xc)
file_count, ft_off2 = struct.unpack_from('<II', h, cdo + 0x28)
ft = cdo + ft_off
def cstr(o):
    e = h.index(b'\0', o); return h[o:e].decode('latin-1')
dirs = [cstr(ft + struct.unpack_from('<I', h, ft + 4 * i)[0]) for i in range(dir_count)]
files = []
for i in range(file_count):
    if major <= 5:
        fdo = ft + struct.unpack_from('<I', h, ft + 4 * (dir_count + i))[0]
        name_off, dir_idx, flags, exp, comp = struct.unpack_from('<IIHII', h, fdo)
        data_off = struct.unpack_from('<I', h, fdo + 0x22)[0]
        vol = 1
    else:
        fdo = ft + ft_off2 + i * 0x57
        flags, exp, comp, data_off = struct.unpack_from('<HQQQ', h, fdo)
        name_off, dir_idx = struct.unpack_from('<IH', h, fdo + 0x3a)
        vol = struct.unpack_from('<H', h, fdo + 0x55)[0]
    files.append(dict(i=i, name=cstr(ft + name_off) if name_off else '', dir=dirs[dir_idx] if dir_idx < len(dirs) else '?',
                      flags=flags, size=exp, comp=comp, off=data_off, vol=vol))
cmd = sys.argv[2]
if cmd == 'list':
    print('version', hex(version), 'major', major, 'dirs', dir_count, 'files', file_count)
    for f in files:
        if f['flags'] & 8: continue
        print(f"{f['vol']} {f['size']:>10} {f['flags']:>3} {f['dir']}\\{f['name']}")
else:
    out = sys.argv[3]; pat = sys.argv[4] if len(sys.argv) > 4 else '*'
    vols = {}
    for f in files:
        full = (f['dir'] + '\\' + f['name']).strip('\\')
        if f['flags'] & 8 or not f['name'] or not fnmatch.fnmatch(full.lower(), pat.lower()): continue
        if f['vol'] not in vols: vols[f['vol']] = open(os.path.join(base, f'data{f["vol"]}.cab'), 'rb')
        v = vols[f['vol']]; v.seek(f['off']); raw = v.read(f['comp'])
        if f['flags'] & 4:
            data = bytearray(); p = 0
            while p < len(raw) and len(data) < f['size']:
                n = struct.unpack_from('<H', raw, p)[0]; p += 2
                d = zlib.decompressobj(-15); data += d.decompress(raw[p:p + n]); p += n
        else: data = raw
        if len(data) != f['size']: print('SIZE MISMATCH', full, len(data), f['size'])
        dst = os.path.join(out, full.replace('<', '_').replace('>', '_')); os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, 'wb').write(bytes(data[:f['size']])); print('ok', full, f['size'])
