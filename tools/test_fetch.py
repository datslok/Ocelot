"""Tests of tools/fetch.py, which checks and unpacks the pinned releases tools/fetch_sdl.py, fetch_ucd.py,
fetch_fonttools.py, fetch_fonts.py, fetch_break_machines.py, fetch_encoding.py, fetch_entities.py,
fetch_html5lib_tests.py and fetch_wpt_tree_tests.py download.

Run from the repo root: python -I tools/test_fetch.py (docs/architecture/build.md)
"""

import hashlib
import io
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

TOOLS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS_FOLDER))

import fetch  # noqa: E402
import fetch_break_machines  # noqa: E402
import fetch_encoding  # noqa: E402
import fetch_entities  # noqa: E402
import fetch_fonts  # noqa: E402
import fetch_fonttools  # noqa: E402
import fetch_harfbuzz  # noqa: E402
import fetch_html5lib_tests  # noqa: E402
import fetch_sdl  # noqa: E402
import fetch_ucd  # noqa: E402
import fetch_wpt_tree_tests  # noqa: E402


def make_tar(path, members, compression="gz"):
    """A .tar.gz at path holding {name: bytes}, or another compression tarfile writes ("xz")."""
    with tarfile.open(path, f"w:{compression}") as archive:
        for name, data in members.items():
            info = tarfile.TarInfo(name)
            info.size = len(data)
            archive.addfile(info, io.BytesIO(data))


def make_zip(path, members):
    """A .zip at path holding {name: bytes}, names written as given, unsafe ones included. The name is set after the
    ZipInfo is made: its constructor turns backslashes into slashes on Windows, which would hide a backslash name."""
    with zipfile.ZipFile(path, "w") as archive:
        for name, data in members.items():
            info = zipfile.ZipInfo("placeholder")
            info.filename = name
            archive.writestr(info, data)


# Each test works two folders deep in a temporary folder of its own, so a name escaping the target lands where the
# test can see it, and is deleted with the rest.
class FetchTest(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.folder = self.root / "build" / "third_party"
        self.folder.mkdir(parents=True)


class Checksum(FetchTest):
    # The right SHA-256 passes; any other is refused before anything is unpacked.
    def test_checksum(self):
        archive = self.folder / "a.tar.gz"
        archive.write_bytes(b"some bytes")
        fetch.check_sha256(archive, hashlib.sha256(b"some bytes").hexdigest())
        with self.assertRaises(fetch.FetchError):
            fetch.check_sha256(archive, "0" * 64)

    # Each script pins a version, a 64-digit checksum and the URL of that version; a list of downloads one of each a
    # download.
    def test_each_release_is_pinned(self):
        for script in (fetch_sdl, fetch_ucd, fetch_fonttools, fetch_harfbuzz, fetch_html5lib_tests, fetch_entities):
            self.assertEqual(len(script.SHA256), 64, script.__name__)
            self.assertIn(script.VERSION, script.URL, script.__name__)
        for download in fetch_fonts.FONTS + fetch_break_machines.MACHINES + fetch_encoding.FILES:
            self.assertEqual(len(download.sha256), 64, download.name)
            self.assertIn(download.version, download.url, download.name)

    # Each download of a list lands in a folder of its own, since each folder holds one stamp.
    def test_each_download_has_its_own_folder(self):
        for downloads in (fetch_fonts.FONTS, fetch_break_machines.MACHINES, fetch_encoding.FILES):
            folders = [download.folder for download in downloads]
            self.assertEqual(len(folders), len(set(folders)))

    # WPT's tree tests: all 62 files pinned, each with a 64-digit checksum, from the pinned commit.
    def test_wpt_tree_tests_are_pinned(self):
        self.assertEqual(len(fetch_wpt_tree_tests.FILES), 62)
        for name, sha256 in fetch_wpt_tree_tests.FILES.items():
            self.assertEqual(len(sha256), 64, name)
            self.assertTrue(name.endswith(".dat"), name)
        self.assertIn(fetch_wpt_tree_tests.VERSION, fetch_wpt_tree_tests.BASE)


class UnpackTar(FetchTest):
    def setUp(self):
        super().setUp()
        self.archive = self.folder / "a.tar.gz"
        self.target = self.folder / "SDL"

    # The archive's one top folder becomes the target, with a stamp naming the version.
    def test_unpacks_into_target(self):
        make_tar(self.archive, {"SDL3-9.9.9/CMakeLists.txt": b"x", "SDL3-9.9.9/src/a.c": b"y"})
        fetch.unpack_tar(self.archive, self.target, "9.9.9")
        self.assertEqual((self.target / "src/a.c").read_bytes(), b"y")
        self.assertTrue(fetch.is_current(self.target, "9.9.9"))
        self.assertFalse(fetch.is_current(self.target, "9.9.10"))

    # HarfBuzz's releases are .tar.xz: the compression is read from the file, not its name.
    def test_unpacks_xz(self):
        make_tar(self.archive, {"harfbuzz-9.9.9/src/hb.h": b"z"}, compression="xz")
        fetch.unpack_tar(self.archive, self.target, "9.9.9")
        self.assertEqual((self.target / "src/hb.h").read_bytes(), b"z")

    # A downloaded archive is untrusted: a name reaching outside the target is refused.
    def test_refuses_escaping_names(self):
        make_tar(self.archive, {"SDL3-9.9.9/../../escaped.txt": b"x"})
        with self.assertRaises(fetch.FetchError):
            fetch.unpack_tar(self.archive, self.target, "9.9.9")
        self.assertEqual(list(self.root.rglob("escaped.txt")), [])

    # More than one top folder is not an SDL release.
    def test_refuses_two_top_folders(self):
        make_tar(self.archive, {"SDL3-9.9.9/a.c": b"x", "other/b.c": b"y"})
        with self.assertRaises(fetch.FetchError):
            fetch.unpack_tar(self.archive, self.target, "9.9.9")


class UnpackZip(FetchTest):
    def setUp(self):
        super().setUp()
        self.archive = self.folder / "UCD.zip"
        self.target = self.folder / "UCD"

    # The UCD's zip has no top folder: its files land in the target as they are, with the stamp.
    def test_unpacks_into_target(self):
        make_zip(self.archive, {"LineBreak.txt": b"x", "auxiliary/LineBreakTest.txt": b"y"})
        fetch.unpack_zip(self.archive, self.target, "18.0.0")
        self.assertEqual((self.target / "auxiliary/LineBreakTest.txt").read_bytes(), b"y")
        self.assertTrue(fetch.is_current(self.target, "18.0.0"))

    # Up a folder, an absolute path, a drive: each refused before anything is written.
    def test_refuses_escaping_names(self):
        for name in ("../escaped.txt", "a/../../escaped.txt", "/escaped.txt", "C:/escaped.txt", "..\\escaped.txt"):
            make_zip(self.archive, {"LineBreak.txt": b"x", name: b"y"})
            with self.assertRaises(fetch.FetchError, msg=name):
                fetch.unpack_zip(self.archive, self.target, "18.0.0")
            self.assertFalse(self.target.exists(), name)
        self.assertEqual(list(self.root.rglob("escaped.txt")), [])


class UnpackFile(FetchTest):
    # A download that is no archive (Ahem.ttf) is copied into the target as it is, under its own name, with the stamp.
    def test_copies_into_target(self):
        archive = self.folder / "Ahem.ttf"
        archive.write_bytes(b"font bytes")
        target = self.folder / "fonts" / "Ahem"
        fetch.unpack_file(archive, target, "abc123")
        self.assertEqual((target / "Ahem.ttf").read_bytes(), b"font bytes")
        self.assertTrue(fetch.is_current(target, "abc123"))

    # A target left from an earlier version is replaced, not added to.
    def test_replaces_old_target(self):
        archive = self.folder / "Ahem.ttf"
        archive.write_bytes(b"new")
        target = self.folder / "Ahem"
        target.mkdir()
        (target / "old.ttf").write_bytes(b"old")
        fetch.unpack_file(archive, target, "abc123")
        self.assertEqual(sorted(path.name for path in target.iterdir()), ["Ahem.ttf", fetch.STAMP])


class FetchFiles(FetchTest):
    """fetch.fetch_files with a fake download that serves {url: bytes}, so no test reaches the network."""

    def serve(self, pages):
        def download(url, path):
            Path(path).write_bytes(pages[url])
        return download

    def files(self, contents):
        return {name: hashlib.sha256(data).hexdigest() for name, data in contents.items()}

    # Each file lands in the one target under its own name, with one stamp.
    def test_fetches_each_into_target(self):
        contents = {"a.dat": b"first", "b.dat": b"second"}
        pages = {f"https://x/{name}": data for name, data in contents.items()}
        target = self.folder / "wpt"
        result = fetch.fetch_files("wpt", "abc123", "https://x", self.files(contents), target, self.serve(pages))
        self.assertEqual(result, 0)
        self.assertEqual((target / "a.dat").read_bytes(), b"first")
        self.assertEqual((target / "b.dat").read_bytes(), b"second")
        self.assertTrue(fetch.is_current(target, "abc123"))

    # One file with the wrong checksum fails the run and leaves no stamp, so the next run starts again.
    def test_refuses_wrong_checksum(self):
        files = self.files({"a.dat": b"first", "b.dat": b"second"})
        pages = {"https://x/a.dat": b"first", "https://x/b.dat": b"changed"}
        target = self.folder / "wpt"
        result = fetch.fetch_files("wpt", "abc123", "https://x", files, target, self.serve(pages))
        self.assertEqual(result, 1)
        self.assertFalse(fetch.is_current(target, "abc123"))

    # A target already at this version is left alone: nothing is downloaded.
    def test_skips_current_target(self):
        target = self.folder / "wpt"
        target.mkdir()
        fetch.write_stamp(target, "abc123")
        result = fetch.fetch_files("wpt", "abc123", "https://x", {"a.dat": "0" * 64}, target, self.serve({}))
        self.assertEqual(result, 0)

    # A target left from an earlier version is replaced, not added to.
    def test_replaces_old_target(self):
        target = self.folder / "wpt"
        target.mkdir()
        (target / "old.dat").write_bytes(b"old")
        contents = {"a.dat": b"first"}
        fetch.fetch_files("wpt", "abc123", "https://x", self.files(contents), target,
                          self.serve({"https://x/a.dat": b"first"}))
        self.assertEqual(sorted(path.name for path in target.iterdir()), ["a.dat", fetch.STAMP])


if __name__ == "__main__":
    unittest.main()
