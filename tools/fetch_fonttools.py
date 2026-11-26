"""Downloads the pinned fontTools into <folder>/fonttools, checked and unpacked once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_fonttools.py <folder>. fontTools
reads fonts for tools/dump_font.py, whose dumps the C++ font tests compare against; the browser never uses it
(docs/research/FONTS.md). Its own folder, not pip, so every build reads the same version whatever the machine has.
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# The one place the version lives. The pure-Python wheel (a zip, no compiled code): its SHA-256 is the one PyPI
# publishes for it. MIT licence.
VERSION = "4.69.1"
SHA256 = "20e9dfac71694d9eeae48bb53c877bdf43b914794d69a769940728a1929cc835"
URL = f"https://files.pythonhosted.org/packages/py3/f/fonttools/fonttools-{VERSION}-py3-none-any.whl"


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_fonttools.py")
    if folder is None:
        return 2
    return fetch.fetch("fontTools", VERSION, URL, SHA256, folder / "fonttools", fetch.unpack_zip)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
