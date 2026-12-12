"""Tests of tools/install.py (standard library only).

Usage: python -I tools\\test\\test_install.py

No CD is needed: the archive is replaced where a test needs one, and paths on a
drive that does not exist are only compared, never opened.
"""
import contextlib
import io
import os
import shutil
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import install  # noqa: E402


class Stop(Exception):
    """Ends main() once it got past the checks of its paths."""


def other_drive():
    """A drive letter that is not the one of the temporary folder."""
    here = os.path.splitdrive(tempfile.gettempdir())[0].upper()
    return "Q:" if here != "Q:" else "R:"


class InstallTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="flanker-install-test-")
        self.addCleanup(shutil.rmtree, self.tmp, ignore_errors=True)

    def main(self, *args):
        out = io.StringIO()
        with mock.patch.object(sys, "argv", ["install.py", *args]), contextlib.redirect_stdout(out):
            install.main()
        return out.getvalue()

    def test_source_on_another_drive(self):
        # The README's way: the CD (or a mounted ISO) is E:, the game goes to C:.
        source = other_drive() + "\\"
        dest = os.path.join(self.tmp, "game")
        with mock.patch.object(install, "extract_hd", side_effect=Stop) as extract:
            with self.assertRaises(Stop):
                self.main("--source", source, "--dest", dest)
        extract.assert_called_once_with(source, dest)

    def test_dest_on_another_drive_than_the_release(self):
        # CD copy and game on one drive, the unpacked release zip on another.
        release = os.path.join(self.tmp, "release")
        os.makedirs(release)
        for name in install.OURS:
            open(os.path.join(release, name), "wb").close()
        source, dest = other_drive() + "\\cd", other_drive() + "\\game"
        with mock.patch.object(install, "ROOT", release), \
                mock.patch.object(install, "extract_hd"), mock.patch.object(install, "copy_cd"), \
                mock.patch.object(install.os, "makedirs"), \
                mock.patch.object(install, "open", mock.mock_open(), create=True), \
                mock.patch.object(install, "sha256", lambda p: install.SUPPORTED[os.path.basename(p)]), \
                mock.patch.object(install.shutil, "copy2") as copy:
            out = self.main("--source", source, "--dest", dest)
        self.assertEqual(copy.call_count, len(install.OURS))
        self.assertIn("start: " + os.path.join(dest, "Flanker.exe"), out)

    def test_dest_inside_source_refused(self):
        source = os.path.join(self.tmp, "cd")
        os.makedirs(source)
        with self.assertRaises(SystemExit):
            self.main("--source", source, "--dest", os.path.join(source, "game"))
        self.assertFalse(os.path.exists(os.path.join(source, "game")))

    def test_force_keeps_a_source_inside_dest(self):
        # A copy of the CD inside the game folder: --force must not delete it.
        dest = os.path.join(self.tmp, "game")
        source = os.path.join(dest, "cdcopy")
        os.makedirs(os.path.join(source, "su27", "hd"))
        archive = os.path.join(source, "su27", "hd", "data.z")
        open(archive, "wb").close()
        with self.assertRaises(SystemExit):
            self.main("--source", source, "--dest", dest, "--force")
        self.assertTrue(os.path.isfile(archive))

    def extract(self, dname, name="X.TXT"):
        source, dest = os.path.join(self.tmp, "cd"), os.path.join(self.tmp, "game")
        os.makedirs(os.path.join(source, "su27", "hd"))
        open(os.path.join(source, "su27", "hd", "data.z"), "wb").close()
        os.makedirs(dest)
        entry = (dname, name, 1, 1, 0, 0, 0)
        with mock.patch.object(install.is3extract, "entries", return_value=[entry]), \
                mock.patch.object(install.is3extract, "blast", return_value=b"x"), \
                contextlib.redirect_stdout(io.StringIO()):
            install.extract_hd(source, dest)
        return dest

    def test_archive_entry_inside_dest(self):
        dest = self.extract("MISSION")
        self.assertTrue(os.path.isfile(os.path.join(dest, "MISSION", "X.TXT")))

    def test_archive_entry_going_up_refused(self):
        with self.assertRaises(ValueError):
            self.extract("..\\outside")
        self.assertFalse(os.path.exists(os.path.join(self.tmp, "outside")))

    def test_archive_entry_with_absolute_path_refused(self):
        outside = os.path.join(self.tmp, "absolute")
        with self.assertRaises(ValueError):
            self.extract(outside)
        self.assertFalse(os.path.exists(outside))


if __name__ == "__main__":
    unittest.main()
