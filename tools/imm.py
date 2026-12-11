# every place in FSIM.LBB code where the dword V appears as immediate/address
import sys,struct,re
d=open('game/FSIM.LBB','rb').read(); t=d[0x400:0x400+0x5cef0]
for a in sys.argv[1:]:
    v=int(a,16); print(a,' '.join('%x'%(0x401000+m.start()) for m in re.finditer(re.escape(struct.pack('<I',v)),t)))
