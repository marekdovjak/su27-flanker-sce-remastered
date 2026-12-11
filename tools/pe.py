# Header, sections and imports of a PE file (EXE, DLL, the simulator's FSIM.LBB).
import struct,sys,re,datetime
class PE:
    def __init__(s,p):
        s.d=d=open(p,'rb').read(); o=struct.unpack_from('<I',d,0x3c)[0]
        s.sig=d[o:o+4]; n,s.ts=struct.unpack_from('<HI',d,o+6); osz=struct.unpack_from('<H',d,o+20)[0]; op=o+24
        s.entry=struct.unpack_from('<I',d,op+16)[0]; s.base=struct.unpack_from('<I',d,op+28)[0]; s.link=tuple(d[op+2:op+4]); s.subsys=struct.unpack_from('<H',d,op+68)[0]
        s.imp=struct.unpack_from('<I',d,op+104)[0]
        s.reloc=struct.unpack_from('<I',d,op+96+5*8)[0]
        s.sec=[]
        for i in range(n):
            q=op+osz+40*i; nm=d[q:q+8].rstrip(b'\0').decode('latin1'); vs,va,rs,ro=struct.unpack_from('<IIII',d,q+8); s.sec.append((nm,va,vs,ro,rs))
    def off(s,rva):
        for nm,va,vs,ro,rs in s.sec:
            if va<=rva<va+max(vs,rs): return rva-va+ro if rva-va<rs else None
    def z(s,o): return s.d[o:s.d.index(b'\0',o)].decode('latin1')
    def imports(s):
        r={}; o=s.off(s.imp)
        while True:
            a,_,_,nm,f=struct.unpack_from('<5I',s.d,o); o+=20
            if not nm: break
            t=s.off(a or f); L=[]
            while True:
                v=struct.unpack_from('<I',s.d,t)[0]; t+=4
                if not v: break
                L.append('#%d'%(v&0xffff) if v>>31 else s.z(s.off(v)+2))
            r[s.z(s.off(nm)).lower()]=L
        return r
