"""Downloads html5lib-tests, the shared tests of HTML parsers (encoding sniffing, tokenizer, tree construction), into
<folder>/html5lib-tests, checked and unpacked once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_html5lib_tests.py <folder>.
Data only, read by the C++ tests: docs/research/ENCODING.md, "Tests".
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# A commit (2026-11-05), as the project tags no releases. GitHub publishes no checksum for its archives: this one is
# from our first download. MIT licence.
VERSION = "c5495c539ca8a79c3c5107f5f14010bcff9a35d5"
SHA256 = "b900a3c3c4b942498a8d272aebef3c113b81b2f5c4ba36eb0333a642e937f622"
URL = f"https://github.com/html5lib/html5lib-tests/archive/{VERSION}.tar.gz"


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_html5lib_tests.py")
    if folder is None:
        return 2
    return fetch.fetch("html5lib-tests", VERSION, URL, SHA256, folder / "html5lib-tests", fetch.unpack_tar)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
