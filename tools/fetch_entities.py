"""Downloads the HTML spec's named character references, entities.json, into <folder>/entities, checked and copied
once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_entities.py <folder>. Why a sorted
table generated from it: docs/research/HTML_TOKENIZER.md.
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# A commit of whatwg/html-build (2025-11-12), whose entities/out/entities.json the spec's site serves: our first
# download matched https://html.spec.whatwg.org/entities.json byte for byte. GitHub publishes no checksum: this one is
# from that download. The file last changed in 2016; the spec says the list will not grow. CC BY 4.0, portions in
# source code BSD 3-Clause, as the Encoding spec's data.
VERSION = "283a3531a61106d07d9a7d9fb3e6f3b9bfd33d70"
SHA256 = "d741d877ac77c4194c4ad526b5b4a19aef8dfe411ab840a466891cdbb9f362e6"
URL = f"https://raw.githubusercontent.com/whatwg/html-build/{VERSION}/entities/out/entities.json"


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_entities.py")
    if folder is None:
        return 2
    return fetch.fetch("entities", VERSION, URL, SHA256, folder / "entities", fetch.unpack_file)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
