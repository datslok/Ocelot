"""Downloads Unicode's state machines for breaking text into <folder>/break_machines, each file checked and copied
once (tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_break_machines.py <folder>. Why a
machine from Unicode rather than the rules by hand: docs/research/LINE_BREAKING.md.
"""

import sys
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402

# Public Review Issue #555's draft for Unicode 18.0 (2026-09-30), not yet under /Public/: a change there fails the
# checksum, and the tests then show what moved. Unicode publishes no checksum: these are from our first download,
# identical to the copies ICU4X took.
VERSION = "18.0.0"
BASE = f"https://www.unicode.org/review/pri555/{VERSION}"


def machine_file(name, sha256):
    return fetch.Download(name=name, version=VERSION, url=f"{BASE}/{name}.txt", sha256=sha256, folder=name,
                          unpack=fetch.unpack_file)


# Unicode's terms of use, as the UCD's.
MACHINES = (
    machine_file("LineBreakSymbols", "ef82472f0bc0c6d09836d25cbcef88972ba132f90c52138892f32f44b579cf51"),
    machine_file("LineBreakStates", "05837efcd4a5955097f0a8c3d65be47f181af9937c298b53c3c26476f1487489"),
    machine_file("LineBreakTransitions", "b39254e52109a566211b021c4a8a5ba799094ae72cfcffd101eab4ef0a7eb523"),
)


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_break_machines.py")
    if folder is None:
        return 2
    return fetch.fetch_all(MACHINES, folder / "break_machines")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
