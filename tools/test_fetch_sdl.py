"""Tests of tools/fetch_sdl.py, which downloads the pinned SDL release, checks it and unpacks it.

Run from the repo root: python -I tools/test_fetch_sdl.py (docs/architecture/build.md)
"""

import hashlib
import io
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

TOOLS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS_FOLDER))

import fetch_sdl  # noqa: E402


def make_archive(path, members):
    """A .tar.gz at path holding {name: bytes}."""
    with tarfile.open(path, "w:gz") as archive:
        for name, data in members.items():
            info = tarfile.TarInfo(name)
            info.size = len(data)
            archive.addfile(info, io.BytesIO(data))


class Checksum(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.archive = self.folder / "a.tar.gz"
        self.archive.write_bytes(b"some bytes")

    # The right SHA-256 passes; any other is refused before anything is unpacked.
    def test_checksum(self):
        right = hashlib.sha256(b"some bytes").hexdigest()
        fetch_sdl.check_sha256(self.archive, right)
        with self.assertRaises(fetch_sdl.FetchError):
            fetch_sdl.check_sha256(self.archive, "0" * 64)


class Unpack(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.archive = self.folder / "a.tar.gz"
        self.target = self.folder / "SDL"

    # The archive's one top folder becomes the target, with a stamp naming the version.
    def test_unpacks_into_target(self):
        make_archive(self.archive, {"SDL3-9.9.9/CMakeLists.txt": b"x", "SDL3-9.9.9/src/a.c": b"y"})
        fetch_sdl.unpack(self.archive, self.target, "9.9.9")
        self.assertEqual((self.target / "src/a.c").read_bytes(), b"y")
        self.assertTrue(fetch_sdl.is_current(self.target, "9.9.9"))
        self.assertFalse(fetch_sdl.is_current(self.target, "9.9.10"))

    # A downloaded archive is untrusted: a name reaching outside the target is refused.
    def test_refuses_escaping_names(self):
        make_archive(self.archive, {"SDL3-9.9.9/../../escaped.txt": b"x"})
        with self.assertRaises(fetch_sdl.FetchError):
            fetch_sdl.unpack(self.archive, self.target, "9.9.9")
        self.assertFalse((self.folder.parent / "escaped.txt").exists())

    # More than one top folder is not an SDL release.
    def test_refuses_two_top_folders(self):
        make_archive(self.archive, {"SDL3-9.9.9/a.c": b"x", "other/b.c": b"y"})
        with self.assertRaises(fetch_sdl.FetchError):
            fetch_sdl.unpack(self.archive, self.target, "9.9.9")


if __name__ == "__main__":
    unittest.main()
