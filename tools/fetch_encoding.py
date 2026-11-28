"""Downloads the Encoding spec's data, its encodings and labels and its indexes, into <folder>/encoding, each file
checked and copied once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_encoding.py <folder>. Why our own
decoders, generated from this data: docs/research/ENCODING.md.
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# A commit of the Living Standard's repository (2026-11-20), so a change upstream is taken on purpose. GitHub
# publishes no checksum: these are from our first download, whose indexes.json matched the one the spec's site serves.
VERSION = "7d2e3e08e11f57ba1b080390b490d53648c6f69c"
BASE = f"https://raw.githubusercontent.com/whatwg/encoding/{VERSION}"


def data_file(name, sha256):
    """Its folder is the name without ".json": the download lands beside the folder under its own name."""
    return fetch.Download(name=name, version=VERSION, url=f"{BASE}/{name}", sha256=sha256, folder=Path(name).stem,
                          unpack=fetch.unpack_file)


# The spec's text is CC BY 4.0; data copied into source code is BSD 3-Clause, as the spec says.
FILES = (
    data_file("encodings.json", "078212b3697f60b81225b6671bd9da2604497abff0aa8e96e4d46605c02ac9e7"),
    data_file("indexes.json", "b7c8961095f0b4cae8f4a16a5011e7c84047a60c1277e28ee8df9e56074ee509"),
)


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_encoding.py")
    if folder is None:
        return 2
    return fetch.fetch_all(FILES, folder / "encoding")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
