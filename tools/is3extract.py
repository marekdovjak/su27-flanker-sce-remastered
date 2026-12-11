"""Extract an InstallShield 3 archive (DATA.Z) - read-only on the source.

Usage: python -I is3extract.py <data.z> <output dir> [--list]

Format notes (worked out from the Su-27 Flanker SCE CD):
  header (255 bytes): u32 signature 0x8C655D13 at 0, u16 file count at 0x0C,
  u32 archive size at 0x12, u32 TOC offset at 0x29, u16 dir count at 0x31.
  TOC = dir entries, then file entries.
  dir entry:  u16 file_count, u16 entry_size, u16 name_len, name
  file entry: u8 ?, u16 dir_index, u32 size, u32 packed_size, u32 offset,
              u16 dos_date, u16 dos_time, u32 attrs, u16 entry_size,
              u32 ?, u8 name_len (0x1D), name (0x1E)
Each file is compressed with PKWARE Data Compression Library "implode",
decoded here by a port of zlib's contrib/blast/blast.c.
"""
import os
import struct
import sys


# ---------------------------------------------------------------- blast ---
class _Huff:
    def __init__(self, rep):
        # rep: run-length encoded code lengths, as in blast.c
        lengths = []
        for b in rep:
            ln = (b & 15) + 0
            cnt = (b >> 4) + 1
            lengths += [ln] * cnt
        self.count = [0] * 14
        for ln in lengths:
            self.count[ln] += 1
        offs = [0] * 14
        for i in range(1, 13):
            offs[i + 1] = offs[i] + self.count[i]
        self.symbol = [0] * len(lengths)
        for sym, ln in enumerate(lengths):
            if ln:
                self.symbol[offs[ln]] = sym
                offs[ln] += 1


_LITLEN = bytes([11, 124, 8, 7, 28, 7, 188, 13, 76, 4, 10, 8, 12, 10, 12, 10, 8, 23,
                 8, 9, 7, 6, 7, 8, 7, 6, 55, 8, 23, 24, 12, 11, 7, 9, 11, 12, 6, 7, 22,
                 5, 7, 24, 6, 11, 9, 6, 7, 22, 7, 11, 38, 7, 9, 8, 25, 11, 8, 11, 9, 12,
                 8, 12, 5, 38, 5, 38, 5, 11, 7, 5, 6, 21, 6, 10, 53, 8, 7, 24, 10, 27,
                 44, 253, 253, 253, 252, 252, 252, 13, 12, 45, 12, 45, 12, 61, 12, 45,
                 44, 173])
_LENLEN = bytes([2, 35, 36, 53, 38, 23])
_DISTLEN = bytes([2, 20, 53, 230, 247, 151, 248])
_BASE = [3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264]
_EXTRA = [0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8]

_litcode = _lencode = _distcode = None


def blast(src):
    global _litcode, _lencode, _distcode
    if _litcode is None:
        _litcode, _lencode, _distcode = _Huff(_LITLEN), _Huff(_LENLEN), _Huff(_DISTLEN)
    pos = 0
    bitbuf = 0
    bitcnt = 0

    def bits(need):
        nonlocal pos, bitbuf, bitcnt
        val = bitbuf
        while bitcnt < need:
            if pos >= len(src):
                raise ValueError("blast: out of input")
            val |= src[pos] << bitcnt
            pos += 1
            bitcnt += 8
        bitbuf = val >> need
        bitcnt -= need
        return val & ((1 << need) - 1)

    def decode(h):
        code = first = index = 0
        for ln in range(1, 14):
            code |= bits(1) ^ 1          # codes are stored inverted, bit-reversed
            count = h.count[ln]
            if code < first + count:
                return h.symbol[index + (code - first)]
            index += count
            first += count
            first <<= 1
            code <<= 1
        raise ValueError("blast: bad code")

    lit = bits(8)
    if lit > 1:
        raise ValueError("blast: bad literal flag")
    dictbits = bits(8)
    if not 4 <= dictbits <= 6:
        raise ValueError("blast: bad dictionary size")
    out = bytearray()
    while True:
        if bits(1):
            sym = decode(_lencode)
            length = _BASE[sym] + bits(_EXTRA[sym])
            if length == 519:
                break
            symbits = 2 if length == 2 else dictbits
            dist = (decode(_distcode) << symbits) + bits(symbits) + 1
            if dist > len(out):
                raise ValueError("blast: distance too far")
            start = len(out) - dist
            for i in range(length):
                out.append(out[start + i])
        else:
            out.append(decode(_litcode) if lit else bits(8))
    return bytes(out)


# ------------------------------------------------------------- archive ---
def entries(d):
    if struct.unpack_from("<I", d, 0)[0] != 0x8C655D13:
        raise ValueError("not an InstallShield 3 archive")
    nfiles = struct.unpack_from("<H", d, 0x0C)[0]
    toc = struct.unpack_from("<I", d, 0x29)[0]
    ndirs = struct.unpack_from("<H", d, 0x31)[0]
    o = toc
    dirs = []
    for _ in range(ndirs):
        _fc, es, nl = struct.unpack_from("<HHH", d, o)
        dirs.append(d[o + 6:o + 6 + nl].decode("latin1"))
        o += es
    for _ in range(nfiles):
        _u, di, size, psize, off, ddate, dtime, attr, es = struct.unpack_from("<BHIIIHHIH", d, o)
        nl = d[o + 0x1D]
        name = d[o + 0x1E:o + 0x1E + nl].decode("latin1")
        yield dirs[di], name, size, psize, off, ddate, dtime
        o += es


def main():
    src, dst = sys.argv[1], sys.argv[2]
    listing = "--list" in sys.argv
    d = open(src, "rb").read()
    total = 0
    for dname, name, size, psize, off, ddate, dtime in entries(d):
        rel = os.path.join(dname.replace("\\", os.sep), name)
        print(f"{size:>10} {psize:>10}  {rel}")
        total += size
        if listing:
            continue
        data = blast(d[off:off + psize])
        if len(data) != size:
            raise ValueError(f"{rel}: size {len(data)} != {size}")
        path = os.path.join(dst, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
        # restore the original DOS timestamp
        import time
        y, mo, dd = 1980 + (ddate >> 9), (ddate >> 5) & 15, ddate & 31
        h, mi, s = dtime >> 11, (dtime >> 5) & 63, (dtime & 31) * 2
        try:
            t = time.mktime((y, mo, dd, h, mi, s, 0, 0, -1))
            os.utime(path, (t, t))
        except (OverflowError, ValueError):
            pass
    print(f"total {total} bytes")


if __name__ == "__main__":
    main()
