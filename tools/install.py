"""Build the playable game folder (game/) from the original CD.

Replaces the 16-bit InstallShield 3 installer. The CD folder is only read.

Usage: python -I tools/install.py [--source <CD folder>] [--dest <game folder>] [--force]

Layout of the result:
  game/                 everything from su27\\hd\\DATA.Z (SU27.EXE, FSIM.LBB, data, missions)
  game/cd/su27/cd/...   the CD-only data (videos, help); the game addresses
                        these as "<CD drive>:\\su27\\cd\\..."
  game/INSTALL.txt      source, date and SHA-256 of the executables

Left out on purpose:
  OPENGL32.DLL, GLU32.DLL  1996 Microsoft software OpenGL; the system's
                           opengl32.dll (GPU driver) is used instead
  UNSETUP.EXE, UNSETUP.INS 16-bit uninstaller
  MFC42.DLL, MSVCRT.DLL    Windows 11 ships both in SysWOW64
"""
import argparse
import datetime
import hashlib
import os
import shutil
import stat
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import is3extract  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_SOURCE = os.path.join(os.path.dirname(ROOT), "Su27 Flanker Squadron Commanders Edition")
DEFAULT_DEST = os.path.join(ROOT, "game")
SKIP = {"OPENGL32.DLL", "GLU32.DLL", "UNSETUP.EXE", "UNSETUP.INS"}
HASHED = ["SU27.EXE", "FSIM.LBB"]


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def make_writable(path):
    os.chmod(path, os.stat(path).st_mode | stat.S_IWRITE)


def extract_hd(source, dest):
    archive = os.path.join(source, "su27", "hd", "data.z")
    d = open(archive, "rb").read()
    count = 0
    for dname, name, size, psize, off, _ddate, _dtime in is3extract.entries(d):
        if not dname and name.upper() in SKIP:
            print(f"  skip {name}")
            continue
        data = is3extract.blast(d[off:off + psize])
        if len(data) != size:
            raise ValueError(f"{dname}\\{name}: size {len(data)} != {size}")
        path = os.path.join(dest, dname.replace("\\", os.sep), name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
        count += 1
    print(f"  {count} files from data.z")


def copy_cd(source, dest):
    src = os.path.join(source, "su27", "cd")
    dst = os.path.join(dest, "cd", "su27", "cd")
    shutil.copytree(src, dst, dirs_exist_ok=True)
    for base, _dirs, files in os.walk(dst):
        for f in files:
            make_writable(os.path.join(base, f))
    print(f"  CD data -> {os.path.relpath(dst, dest)}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=DEFAULT_SOURCE)
    ap.add_argument("--dest", default=DEFAULT_DEST)
    ap.add_argument("--force", action="store_true", help="delete an existing game folder first")
    a = ap.parse_args()

    source, dest = os.path.abspath(a.source), os.path.abspath(a.dest)
    if os.path.commonpath([source, dest]) == source:
        sys.exit("destination must not be inside the (read-only) source folder")
    if os.path.exists(dest):
        if not a.force:
            sys.exit(f"{dest} exists; use --force to reinstall (saved missions there are lost)")
        shutil.rmtree(dest)
    os.makedirs(dest)

    print(f"source: {source}\ndest:   {dest}")
    extract_hd(source, dest)
    copy_cd(source, dest)

    lines = [f"Installed {datetime.datetime.now():%Y-%m-%d %H:%M} from {source}", ""]
    for name in HASHED:
        lines.append(f"{sha256(os.path.join(dest, name))}  {name}")
    with open(os.path.join(dest, "INSTALL.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines[2:]))


if __name__ == "__main__":
    main()
