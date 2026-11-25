"""Downloads the pinned SDL release, checks its SHA-256 and unpacks it, once for every build folder.

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_sdl.py <folder>. The source lands
in <folder>/SDL with a stamp naming its version; a later run with the same version does nothing. Why a pinned release
built from source: docs/research/WINDOW.md, "Getting SDL3".
"""

import hashlib
import shutil
import sys
import tarfile
import urllib.request
from pathlib import Path

# The one place the version lives. The checksum is the one GitHub publishes for the release asset.
VERSION = "3.4.20"
SHA256 = "f3bb06f55bed9557227a700af2ea62e49497ebdf58037732a731a5fb3ef8581f"
URL = f"https://github.com/libsdl-org/SDL/releases/download/release-{VERSION}/SDL3-{VERSION}.tar.gz"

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


def top_folder(names):
    """The one folder every name in the archive sits in."""
    tops = {name.split("/", 1)[0] for name in names}
    if len(tops) != 1:
        raise FetchError(f"expected one top folder, found {sorted(tops)}")
    return tops.pop()


def unpack(archive, target, version):
    """Unpacks the archive's top folder as target. The stamp is written last, so a run that fails half-way leaves
    none and the next run starts again. Straight into target, no folder renamed: Windows refuses to rename one while
    the virus scanner still reads the new files."""
    if target.exists():
        shutil.rmtree(target)
    with tarfile.open(archive, "r:gz") as tar:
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
    (target / STAMP).write_text(version + "\n", encoding="utf-8")


def download(url, path):
    with urllib.request.urlopen(url, timeout=60) as response, open(path, "wb") as file:
        shutil.copyfileobj(response, file)


def main(arguments):
    if len(arguments) != 1:
        print("usage: fetch_sdl.py <folder>", file=sys.stderr)
        return 2
    folder = Path(arguments[0])
    target = folder / "SDL"
    if is_current(target, VERSION):
        return 0
    folder.mkdir(parents=True, exist_ok=True)
    archive = folder / f"SDL3-{VERSION}.tar.gz"
    try:
        print(f"Downloading SDL {VERSION}")
        download(URL, archive)
        check_sha256(archive, SHA256)
        unpack(archive, target, VERSION)
    except (OSError, FetchError) as error:
        print(f"fetch_sdl.py: {error}", file=sys.stderr)
        return 1
    finally:
        archive.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
