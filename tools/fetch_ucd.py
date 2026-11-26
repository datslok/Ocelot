"""Downloads the pinned Unicode Character Database into <folder>/UCD, checked and unpacked once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_ucd.py <folder>. Why Ocelot makes
its own Unicode tables from the UCD: docs/research/UNICODE.md.
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# The one place the version lives. Unicode publishes no checksum: this one was taken from the first download, whose
# size (5657953 bytes) matched a separate download and whose ReadMe says "final data files for version 18.0.0".
VERSION = "18.0.0"
SHA256 = "7b3e555514060b92290d154f53655c5eb0fa62b16eb04c03434ff72d1a66a0d8"
URL = f"https://www.unicode.org/Public/{VERSION}/ucd/UCD.zip"


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_ucd.py")
    if folder is None:
        return 2
    return fetch.fetch("UCD", VERSION, URL, SHA256, folder / "UCD", fetch.unpack_zip)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
