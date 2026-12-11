#!/usr/bin/env python3
"""Keeps or drops groups of an OBJ (e.g. the landing gear, for a model with the gear up).

usage: python -I objgroups.py <in.obj> <out.obj> (--drop | --keep) <regex> [<regex> ...]

A group is matched by its name ("g <name>"). Vertices stay (indices do not change), only the
faces and lines of the dropped groups go. mtllib and everything else is copied.
"""
import re
import sys


def main():
    src, dst, mode, *patterns = sys.argv[1:]
    if mode not in ('--drop', '--keep') or not patterns:
        sys.exit(__doc__)
    rx = [re.compile(p) for p in patterns]
    keep = True
    out, dropped = [], set()
    for line in open(src):
        if line.startswith('g '):
            name = line[2:].strip()
            hit = any(r.search(name) for r in rx)
            keep = not hit if mode == '--drop' else hit
            if not keep:
                dropped.add(name)
        elif not keep and line[:2] in ('f ', 'l '):
            continue
        out.append(line)
    open(dst, 'w').write(''.join(out))
    print('%s: %d groups without faces: %s' % (dst, len(dropped), ' '.join(sorted(dropped))))


if __name__ == '__main__':
    main()
