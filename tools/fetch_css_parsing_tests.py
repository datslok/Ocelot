"""Downloads css-parsing-tests, the shared JSON tests of CSS Syntax parsers, into <folder>/css-parsing-tests, checked
and unpacked once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_css_parsing_tests.py <folder>.
Data only, read by the C++ tests through tools/convert_css_parsing_tests.py: docs/research/CSS_SYNTAX.md, "The tests".
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# A commit (2025-09-24), as the project tags no releases; the repository moved from SimonSapin's to CourtBouillon's.
# GitHub publishes no checksum for its archives: this one is from our first download. CC0.
VERSION = "203ce36bffd617db7f118c551e32794561fb273d"
SHA256 = "54592ac53f24afd4fe3dab113b5d04a84fc524975419ca0ef7eeededd66e6144"
URL = f"https://github.com/CourtBouillon/css-parsing-tests/archive/{VERSION}.tar.gz"


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_css_parsing_tests.py")
    if folder is None:
        return 2
    return fetch.fetch("css-parsing-tests", VERSION, URL, SHA256, folder / "css-parsing-tests", fetch.unpack_tar)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
