"""Downloading others' pinned releases, checking them and unpacking them once for every build folder.

Used by tools/fetch_sdl.py, fetch_ucd.py, fetch_fonttools.py, fetch_fonts.py, fetch_break_machines.py,
fetch_harfbuzz.py, fetch_encoding.py, fetch_html5lib_tests.py, fetch_wpt_tree_tests.py and fetch_css_parsing_tests.py, which CMake runs at configure time
(third_party/CMakeLists.txt).
Each release lands in its folder with a stamp naming its version; a later run with the same version does nothing.
Downloads are untrusted until their SHA-256 matches the pinned one (docs/architecture/build.md).
"""

import hashlib
import shutil
import sys
import tarfile
import urllib.request
import zipfile
from dataclasses import dataclass
from pathlib import Path, PurePosixPath

STAMP = "ocelot-version.txt"


class FetchError(Exception):
    pass


def check_sha256(archive, expected):
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != expected:
        raise FetchError(f"{archive.name}: SHA-256 is {digest}, expected {expected}")


def is_current(target, version):
    stamp = target / STAMP
    return stamp.is_file() and stamp.read_text(encoding="utf-8").strip() == version


def write_stamp(target, version):
    (target / STAMP).write_text(version + "\n", encoding="utf-8")


def top_folder(names):
    """The one folder every name in the archive sits in."""
    tops = {name.split("/", 1)[0] for name in names}
    if len(tops) != 1:
        raise FetchError(f"expected one top folder, found {sorted(tops)}")
    return tops.pop()


def unpack_tar(archive, target, version):
    """Unpacks a tar's top folder as target (SDL's and HarfBuzz's releases hold one), its compression (.gz, .xz) read
    from the file. The stamp is written last, so a run that fails half-way leaves none and the next run starts again.
    Straight into target, no folder renamed: Windows refuses to rename one while the virus scanner still reads the new
    files."""
    if target.exists():
        shutil.rmtree(target)
    with tarfile.open(archive, "r:*") as tar:
        members = tar.getmembers()
        top = top_folder(member.name for member in members)
        inside = [member for member in members if member.name != top]
        for member in inside:
            member.name = member.name.split("/", 1)[1]
        # The "data" filter refuses names outside the folder, links leaving it and device files.
        try:
            tar.extractall(target, members=inside, filter="data")
        except tarfile.FilterError as error:
            raise FetchError(f"{archive.name}: {error}") from error
    write_stamp(target, version)


def is_safe_member(name):
    """A zip name that stays inside the folder it is unpacked into: relative, no "..", no drive. Backslashes need no
    care: Python's zipfile turns them into slashes when it reads a zip on Windows, and elsewhere they are ordinary
    characters in a file name."""
    path = PurePosixPath(name)
    return not path.is_absolute() and ".." not in path.parts and ":" not in name


def unpack_zip(archive, target, version):
    """Unpacks a .zip's files as they are into target (the UCD's zip has no top folder), refusing any name that
    would leave it; the stamp last, as unpack_tar."""
    if target.exists():
        shutil.rmtree(target)
    with zipfile.ZipFile(archive) as zipped:
        names = zipped.namelist()
        unsafe = [name for name in names if not is_safe_member(name)]
        if unsafe:
            raise FetchError(f"{archive.name}: names outside the folder: {unsafe[:3]}")
        zipped.extractall(target)
    write_stamp(target, version)


def unpack_file(archive, target, version):
    """For a download that is no archive (a single font): copies it into target under its own name; the stamp last,
    as unpack_tar."""
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    shutil.copyfile(archive, target / archive.name)
    write_stamp(target, version)


def download(url, path):
    with urllib.request.urlopen(url, timeout=60) as response, open(path, "wb") as file:
        shutil.copyfileobj(response, file)


def fetch(name, version, url, sha256, target, unpack):
    """Downloads url beside target, checks it, unpacks it with unpack(archive, target, version) and deletes the
    archive. The exit code for main: 0 done or already current, 1 failed."""
    if is_current(target, version):
        return 0
    target.parent.mkdir(parents=True, exist_ok=True)
    archive = target.parent / PurePosixPath(url).name
    try:
        print(f"Downloading {name} {version}")
        download(url, archive)
        check_sha256(archive, sha256)
        unpack(archive, target, version)
    except (OSError, FetchError, zipfile.BadZipFile) as error:
        print(f"{name}: {error}", file=sys.stderr)
        return 1
    finally:
        archive.unlink(missing_ok=True)
    return 0


def fetch_files(name, version, base_url, files, target, download=download):
    """Downloads each of files ({file name: SHA-256}) from base_url/<file name> into the one folder target (WPT's 62
    tree tests, a folder too big to download whole), checking each; the stamp last, as unpack_tar. download is
    replaced by the tests. The exit code for main, as fetch."""
    if is_current(target, version):
        return 0
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    print(f"Downloading {name} {version}")
    try:
        for file_name, sha256 in files.items():
            download(f"{base_url}/{file_name}", target / file_name)
            check_sha256(target / file_name, sha256)
    except (OSError, FetchError) as error:
        print(f"{name}: {error}", file=sys.stderr)
        return 1
    write_stamp(target, version)
    return 0


@dataclass(frozen=True)
class Download:
    """One pinned file of a list (fetch_fonts.py, fetch_break_machines.py): folder is its own, under the list's."""
    name: str
    version: str
    url: str
    sha256: str
    folder: str
    unpack: object


def fetch_all(downloads, folder):
    """Each download into folder / its folder; the exit code for main, 1 if any failed."""
    return max(fetch(download.name, download.version, download.url, download.sha256, folder / download.folder,
                     download.unpack) for download in downloads)


def folder_argument(arguments, script):
    """The one argument every fetch script takes: the folder others' code lands in."""
    if len(arguments) != 1:
        print(f"usage: {script} <folder>", file=sys.stderr)
        return None
    return Path(arguments[0])
