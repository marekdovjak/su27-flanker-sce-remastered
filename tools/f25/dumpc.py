import struct, sys
d = open(sys.argv[1], 'rb').read(); B = 0x38
for a in sys.argv[2:]:
    o = int(a, 16); ln = 0x2a0
    print(f'--- @{o:x}')
    for i in range(0, ln, 16):
        w = struct.unpack_from('<4I', d, B+o+i)
        def fmt(x):
            f = struct.unpack('<f', struct.pack('<I', x))[0]
            return f'{x:08x}' + (f'({f:.4g})' if 1e-4 < abs(f) < 1e6 else '')
        print(f'{o+i:6x}: ' + ' '.join(fmt(x) for x in w))
