"""Downloads the pinned HarfBuzz release into <folder>/harfbuzz, checked and unpacked once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_harfbuzz.py <folder>. HarfBuzz is
the shaping tests' oracle, built from its one-file source as a library only the tests link; the browser never uses it
(docs/research/SHAPING.md).
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# The one place the version lives. The checksum is the one GitHub publishes for the release asset. Old MIT licence.
VERSION = "15.2.0"
SHA256 = "e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb"
URL = f"https://github.com/harfbuzz/harfbuzz/releases/download/{VERSION}/harfbuzz-{VERSION}.tar.xz"


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_harfbuzz.py")
    if folder is None:
        return 2
    return fetch.fetch("HarfBuzz", VERSION, URL, SHA256, folder / "harfbuzz", fetch.unpack_tar)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
