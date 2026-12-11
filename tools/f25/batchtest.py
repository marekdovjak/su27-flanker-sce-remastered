import sys, os, glob, collections, traceback, struct
d0 = sys.argv[1]
sys.argv = ['x']
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cmd2obj.py')).read().replace("if __name__ == '__main__':", "if False:")
exec(src)
ok = 0; errs = collections.Counter(); ops = collections.Counter(); prims = collections.Counter(); first = {}
for p in sorted(glob.glob(os.path.join(d0, '*.cmd'))):
    try:
        cf = CmdFile(p)
        # walk raw (everything) and record ops
        orig_anim = CmdFile.anim
        def anim(self, o, _a=orig_anim):
            r = _a(self, o)
            for x in r: ops[x['op']] += 1
            return r
        cf.anim = anim.__get__(cf)
        items = collect(cf, {}, None, raw=False)
        items = collect(cf, {}, None, raw=True)
        for _, _, m, _ in items:
            prims[(m['prim'], m['fmt'])] += 1
            assert all(i < m['nv'] for pr in m['prims'] for i in pr), 'index out of range'
        ok += 1
    except Exception as e:
        k = repr(e)[:80]; errs[k] += 1; first.setdefault(k, os.path.basename(p))
print('ok', ok); print('errors', errs, first); print('ops', ops); print('prim,fmt', prims)
