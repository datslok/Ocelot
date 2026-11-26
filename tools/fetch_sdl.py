"""Downloads the pinned SDL release into <folder>/SDL, checked and unpacked once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_sdl.py <folder>. Why a pinned
release built from source: docs/research/WINDOW.md, "Getting SDL3".
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# The one place the version lives. The checksum is the one GitHub publishes for the release asset.
VERSION = "3.4.20"
SHA256 = "f3bb06f55bed9557227a700af2ea62e49497ebdf58037732a731a5fb3ef8581f"
URL = f"https://github.com/libsdl-org/SDL/releases/download/release-{VERSION}/SDL3-{VERSION}.tar.gz"


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_sdl.py")
    if folder is None:
        return 2
    return fetch.fetch("SDL", VERSION, URL, SHA256, folder / "SDL", fetch.unpack_tar)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
