"""Downloads the fonts the font parser's tests read into <folder>/fonts, each checked and unpacked once
(tools/fetch.py).

CMake runs it at configure time (third_party/CMakeLists.txt): python -I tools/fetch_fonts.py <folder>. Why these
fonts: docs/research/FONTS.md, "Fonts to test with".
"""

import sys
from dataclasses import dataclass
from pathlib import Path

# -I leaves the script's own folder off the import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402


@dataclass(frozen=True)
class Font:
    name: str
    version: str
    url: str
    sha256: str
    folder: str
    unpack: object


# Ahem lives in the web-platform-tests repo, not in releases: pinned by the commit it was taken at.
WPT_COMMIT = "d260702993a0c4ba6284272a102cda1a5ce11160"

# The one place each version lives. Neither project publishes a checksum: each is from our first download, whose
# size matched the release's (Ahem 21768 bytes from GitHub's listing, DejaVu's zip 417746 from its release page).
FONTS = (
    # Public domain (CC0 where that is not recognised).
    Font(name="Ahem", version=WPT_COMMIT,
         url=f"https://raw.githubusercontent.com/web-platform-tests/wpt/{WPT_COMMIT}/fonts/Ahem.ttf",
         sha256="b719ecb31c5b21fc573c03f6421c74ac63c271a5a3ff841e34f9705fb94b8448", folder="Ahem",
         unpack=fetch.unpack_file),
    # The Bitstream Vera licence, free like the OFL.
    Font(name="DejaVu Sans", version="2.37",
         url="https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-sans-ttf-2.37.zip",
         sha256="5c6e497a2f36552cb5ffb112c413a6af39c0f3c47653662b90b4fa6499822fd7", folder="DejaVu",
         unpack=fetch.unpack_zip),
)


def main(arguments):
    folder = fetch.folder_argument(arguments, "fetch_fonts.py")
    if folder is None:
        return 2
    results = [fetch.fetch(font.name, font.version, font.url, font.sha256, folder / "fonts" / font.folder,
                           font.unpack) for font in FONTS]
    return max(results)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
