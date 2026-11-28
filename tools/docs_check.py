"""Checks that keep the docs true and small (docs/architecture/docs-check.md).

Run from the repo root: python -I tools/docs_check.py. Prints each problem and exits 1 if there are any.
The limits are the ones .claude/rules/docs.md states; each is named once, here.
"""

import re
import sys
from pathlib import Path

KILOBYTE = 1024

# What loads into every session stays small; a reference file past its budget splits into narrower topics.
ROOT_CLAUDE_KILOBYTES = 8
RULE_FILE_KILOBYTES = 4
README_KILOBYTES = 20
REFERENCE_FILE_KILOBYTES = 20
LOG_PART_KILOBYTES = 30

# Longer than about four sentences is a wall of prose in a file Claude reads as rules. Table rows are exempt.
LONGEST_RULE_LINE = 400

# A roadmap step is one short line; code and link targets do not count, so long branch names cost nothing.
LONGEST_ROADMAP_STEP = 120

# Folders that hold no docs of ours: build output and git's own.
SKIPPED_FOLDERS = {"build", ".git"}

# Files that are code or docs: a bare name with one of these is looked for in the repo.
CODE_EXTENSIONS = (".md", ".h", ".cpp", ".py", ".ps1")

# Build outputs a doc may name: they need not exist.
UNVERSIONED_PREFIXES = ("build/",)

# Characters no repo path holds: placeholders (<name>), wildcards, commands, Windows paths, links, assignments, home
# folders (~/).
NOT_IN_PATHS = set(' <>*{}\\:$="~')

# Twelve identical words in a row are almost never a coincidence, while shorter runs catch stock phrases.
REPEATED_RUN_WORDS = 12

# Where every code file needs an architecture file's Covers: line, and whose names docs may mention.
COVERED_FOLDERS = ("src", "tests", "tools", "benchmarks", "third_party")

# Build files at the root whose names docs may mention, besides the code in COVERED_FOLDERS.
ROOT_CODE_FILES = ("CMakeLists.txt", "CMakePresets.json", ".clang-format")

# A date as the docs write them ("2026-11-25", "Nov 25"): history, which belongs in the build log or roadmap.
DATE = re.compile(r"\b(19|20)\d\d-\d\d-\d\d\b|\b(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)[a-z]* \d{1,2}\b")

# A timing ("16 ms", "60 fps"): measured, it belongs in the build log; a budget may stay.
MEASUREMENT = re.compile(r"\b\d+(\.\d+)? ?(ms|us|fps|FPS)\b")

# The one src/ folder that may include OS, SDL and GPU headers.
OS_FOLDER = "platform"

# Headers of the OS, SDL and the GPU, lowercase (Windows file names ignore case). Windows: the API, sockets, COM and
# shell, the C runtime's own extras, Direct3D. POSIX beyond the C library: unistd, threads, dynamic loading, and the
# sys/, net and arpa folders. C and C++ standard headers are not here, so they pass everywhere.
OS_HEADER = re.compile(
    r"(win[a-z0-9_]*|ws2[a-z0-9_]*|shlobj|shellapi|objbase|combaseapi|dwmapi|io|direct|conio|process|tchar"
    r"|d3d[a-z0-9_]*|dxgi[a-z0-9_]*"
    r"|unistd|fcntl|pthread|dlfcn|dirent|poll|termios|sched|semaphore|spawn|syslog|pwd|grp)\.h$"
    r"|(sys|netinet|arpa|net|sdl2|sdl3|vulkan|gl)/|sdl\.h$")

# The files that hold the real clock, the only ones outside platform/ that may read the OS's.
CLOCK_FILES = ("src/core/clock.h", "src/core/clock.cpp")

# Ways C++ reads the OS's time: the standard library's clocks, C's time() and clock(), Windows' and POSIX's own. A
# name that only contains such a word (timeout(, runtime(, x.clock()) is not one.
OS_CLOCK = re.compile(
    r"\b(steady_clock|system_clock|high_resolution_clock|GetTickCount(64)?|QueryPerformanceCounter|GetSystemTime\w*"
    r"|timeGetTime|clock_gettime|gettimeofday)\b"
    r"|(?<![\w.:>])(std::)?(time|clock)\s*\(\s*(nullptr|NULL|0)?\s*\)")


def relative(root, file):
    return file.relative_to(root).as_posix()


def is_skipped(root, file):
    return bool(SKIPPED_FOLDERS.intersection(file.relative_to(root).parts))


def markdown_files(root):
    return [file for file in sorted(root.rglob("*.md")) if not is_skipped(root, file)]


# The files Claude reads as instructions: CLAUDE.md files, rules and skills.
def is_rule_file(path):
    return bool(path == "CLAUDE.md" or path.endswith("/CLAUDE.md") or re.fullmatch(r"\.claude/rules/[^/]+\.md", path)
                or re.fullmatch(r"\.claude/skills/[^/]+/SKILL\.md", path))


# A file's budget in kilobytes, or None when it has none.
def budget_of(path):
    if path == "CLAUDE.md":
        return ROOT_CLAUDE_KILOBYTES
    if is_rule_file(path):
        return RULE_FILE_KILOBYTES
    if path == "README.md":
        return README_KILOBYTES
    if re.fullmatch(r"docs/(architecture|research)/[^/]+\.md", path):
        return REFERENCE_FILE_KILOBYTES
    # The build log's index and each of its parts.
    if path == "docs/BUILDLOG.md" or re.fullmatch(r"docs/buildlog/[^/]+\.md", path):
        return LOG_PART_KILOBYTES
    return None


# A doc's lines with their numbers, leaving out fenced code blocks: commands and examples there are not prose.
def prose_lines(text):
    lines = []
    in_code = False
    for number, line in enumerate(text.split("\n"), start=1):
        if line.lstrip().startswith("```"):
            in_code = not in_code
            continue
        if not in_code:
            lines.append((number, line))
    return lines


def backticked(line):
    return re.findall(r"`([^`]+)`", line)


# ---- Sizes ----


def check_budgets(root):
    problems = []
    for file in markdown_files(root):
        path = relative(root, file)
        budget = budget_of(path)
        size = file.stat().st_size
        if budget is not None and size > budget * KILOBYTE:
            problems.append(f"{path}: {size / KILOBYTE:.1f} KB, over its budget of {budget} KB")
    return problems


def check_rule_lines(root):
    problems = []
    for file in markdown_files(root):
        path = relative(root, file)
        if not is_rule_file(path):
            continue
        for number, line in prose_lines(file.read_text(encoding="utf-8")):
            if len(line) > LONGEST_RULE_LINE and not line.lstrip().startswith("|"):
                problems.append(f"{path}:{number}: a line of {len(line)} characters (at most {LONGEST_RULE_LINE})")
    return problems


# A step's prose: the text after its checkbox, without `code` spans and without link targets.
def step_prose(text):
    text = re.sub(r"`[^`]*`", "", text)
    return re.sub(r"\]\([^)]*\)", "]", text)


def check_roadmap_steps(root):
    roadmap = root / "ROADMAP.md"
    if not roadmap.exists():
        return []
    problems = []
    for number, line in prose_lines(roadmap.read_text(encoding="utf-8")):
        step = re.match(r"\s*- \[[ x]\] (.*)", line)
        if step is None:
            continue
        length = len(step_prose(step.group(1)))
        if length > LONGEST_ROADMAP_STEP:
            problems.append(f"ROADMAP.md:{number}: a step of {length} characters of prose "
                            f"(at most {LONGEST_ROADMAP_STEP})")
    return problems


# ---- Paths named in docs ----


# Docs saying how things are now. The roadmap, build log and research may name what is planned or gone.
def is_current_doc(path):
    return bool(is_rule_file(path) or path in ("README.md", "docs/INDEX.md", "docs/LAYOUT.md")
                or re.fullmatch(r"docs/architecture/[^/]+\.md", path))


# Whether a code span names a file or folder of the repo, rather than a command, a placeholder or another name.
def is_repo_path(span):
    if NOT_IN_PATHS.intersection(span) or span.startswith("-"):
        return False
    if "/" not in span and (span.startswith(".") or not span.endswith(CODE_EXTENSIONS)):
        return False
    return not span.startswith(UNVERSIONED_PREFIXES)


def repo_file_names(root):
    return {file.name for file in root.rglob("*") if file.is_file() and not is_skipped(root, file)}


# A path is looked for from the repo root, src/ and the doc's own folder, with or without .h or .cpp (docs name a
# module by its stem: base/utf8).
def path_exists(root, span, doc):
    for base in (root, root / "src", doc.parent):
        for suffix in ("", ".h", ".cpp"):
            if (base / (span + suffix)).exists():
                return True
    return False


def check_paths(root):
    names = repo_file_names(root)
    # The layout table is the plan for src/: its folders may be named before they exist (rules name platform/).
    planned_folders = {f"{folder}/" for folder in layout_layers(root)}
    problems = []
    for file in markdown_files(root):
        path = relative(root, file)
        if not is_current_doc(path):
            continue
        for number, line in prose_lines(file.read_text(encoding="utf-8")):
            for span in backticked(line):
                if not is_repo_path(span) or span in planned_folders:
                    continue
                found = path_exists(root, span, file) if "/" in span else span in names
                if not found:
                    problems.append(f"{path}:{number}: `{span}` does not exist")
    return problems


# ---- The index ----


# Every doc under docs/ is listed in docs/INDEX.md, as a code span.
def check_index(root):
    index_file = root / "docs" / "INDEX.md"
    index = index_file.read_text(encoding="utf-8") if index_file.exists() else ""
    problems = []
    for file in markdown_files(root):
        path = relative(root, file)
        if path.startswith("docs/") and path != "docs/INDEX.md" and f"`{path}`" not in index:
            problems.append(f"{path} is missing from docs/INDEX.md")
    return problems


# ---- Coverage ----


# The prefixes architecture files claim on their "Covers:" line, each with the doc claiming it.
def covering_docs(root):
    docs = {}
    for file in sorted((root / "docs" / "architecture").glob("*.md")):
        for line in file.read_text(encoding="utf-8").split("\n"):
            if line.startswith("Covers:"):
                docs.update((prefix, relative(root, file)) for prefix in backticked(line))
                break
    return docs


# The prefixes architecture files claim on their "Covers:" line.
def covered_prefixes(root):
    return tuple(covering_docs(root))


# Every code file in src/, tests/ and tools/ is claimed by an architecture file's Covers: line, so each has one
# place that says how it works.
def check_coverage(root):
    prefixes = covered_prefixes(root)
    problems = []
    for folder in COVERED_FOLDERS:
        for file in sorted((root / folder).rglob("*")):
            path = relative(root, file)
            if file.is_file() and path.endswith(CODE_EXTENSIONS) and not path.startswith(prefixes):
                problems.append(f"{path} is on no docs/architecture file's Covers: line")
    return problems


# ---- Layers ----


# Each src/ folder's layer, from the table in docs/LAYOUT.md: rows like "| 0 | `base/` | Strings |".
def layout_layers(root):
    layout = root / "docs" / "LAYOUT.md"
    if not layout.exists():
        return {}
    layers = {}
    for line in layout.read_text(encoding="utf-8").split("\n"):
        row = re.match(r"\|\s*(\d+)\s*\|\s*`([^`/]+)/`\s*\|", line)
        if row is not None:
            layers[row.group(2)] = int(row.group(1))
    return layers


# Why an include breaks the layers (CLAUDE.md rule 6), or None when it keeps them.
def include_problem(target, folder, layers):
    if "/" not in target or target.startswith("."):
        return "includes are written from the src root with their folder, never ../"
    target_folder = target.split("/")[0]
    if target_folder == folder:
        return None
    if target_folder not in layers:
        return f"its folder {target_folder}/ is not in docs/LAYOUT.md"
    if layers[target_folder] >= layers[folder]:
        return f"layer {layers[target_folder]} from layer {layers[folder]}: only lower layers may be included"
    return None


# Each C++ file in src/, sorted: (the file, its repo path, its src/ folder).
def src_code_files(root):
    for file in sorted((root / "src").rglob("*")):
        if file.is_file() and file.suffix in (".h", ".cpp"):
            yield file, relative(root, file), file.relative_to(root / "src").parts[0]


# Each #include of a file: (its line number, the opening quote or bracket, the included name).
def includes_of(file):
    for number, line in enumerate(file.read_text(encoding="utf-8").split("\n"), start=1):
        include = re.match(r'\s*#\s*include\s*([<"])([^>"]+)[>"]', line)
        if include is not None:
            yield number, include.group(1), include.group(2)


# Every quoted #include in src/ comes from the file's own folder or a folder of a lower layer.
def check_layers(root):
    layers = layout_layers(root)
    problems = []
    for file, path, folder in src_code_files(root):
        if folder not in layers:
            problems.append(f"{path}: its folder src/{folder}/ is not in docs/LAYOUT.md")
            continue
        for number, opening, target in includes_of(file):
            reason = include_problem(target, folder, layers) if opening == '"' else None
            if reason is not None:
                problems.append(f"{path}:{number}: includes `{target}`: {reason}")
    return problems


def is_os_header(target):
    return OS_HEADER.match(target.lower()) is not None


# OS, SDL and GPU headers only in platform/ (CLAUDE.md rules 7 and 8), so the engine runs headless and ports by
# rewriting platform/ alone.
def check_os_headers(root):
    problems = []
    for file, path, folder in src_code_files(root):
        if folder == OS_FOLDER:
            continue
        for number, opening, target in includes_of(file):
            if opening == "<" and is_os_header(target):
                problems.append(f"{path}:{number}: includes `{target}`: OS, SDL and GPU headers only in "
                                f"src/{OS_FOLDER}/")
    return problems


# The OS's clock read in src/ outside the clock's own files and platform/ (CLAUDE.md rule 10): the engine reads time
# only through core::Clock, so a test can hand it a fake one. A line's // comment is not code.
def check_os_clock(root):
    problems = []
    for file, path, folder in src_code_files(root):
        if folder == OS_FOLDER or path in CLOCK_FILES:
            continue
        for number, line in enumerate(file.read_text(encoding="utf-8").split("\n"), start=1):
            found = OS_CLOCK.search(line.split("//")[0])
            if found is not None:
                problems.append(f"{path}:{number}: reads the OS clock (`{found.group(0).strip()}`): the engine reads "
                                f"time only through core::Clock (rule 10)")
    return problems


# ---- The README against the program ----

# Where the program names its launch options and settings keys: the list printed for a wrong option, and the test
# that keeps every key as it is. Read from there, so the check never keeps a list of its own.
OPTIONS_FILE = "src/app/launch_options.cpp"
KEYS_FILE = "tests/browser_settings_test.cpp"
KEYS_TEST = "theBrowserSettingsKeysAreKept"


def launch_options(root):
    file = root / OPTIONS_FILE
    if not file.is_file():
        return []
    found = re.search(r'"Options: ([^"]*)"', file.read_text(encoding="utf-8"))
    return re.findall(r"--[a-z][a-z-]*", found.group(1)) if found else []


def setting_keys(root):
    file = root / KEYS_FILE
    if not file.is_file():
        return set()
    text = file.read_text(encoding="utf-8")
    start = text.find(f"TEST({KEYS_TEST})")
    if start < 0:
        return set()
    body = text[start:text.find("\n}", start)]
    return set(re.findall(r"([a-z][A-Za-z0-9]*(?:\.[A-Za-z0-9]+)+)=", body))


# Dotted names in code spans whose first word is a settings group: settings.cfg or docs/INDEX.md are not keys.
def named_keys(span, groups):
    names = re.findall(r"(?<![\w./-])([a-z][A-Za-z0-9]*(?:\.[A-Za-z0-9]+)+)", span)
    return [name for name in names if name.split(".")[0] in groups]


# README.md names every launch option, in code, and only settings keys that exist, so a new or renamed option or
# setting cannot leave it behind. Names only: whether it describes them well is left to the docs review.
def check_readme(root):
    options = launch_options(root)
    keys = setting_keys(root)
    readme = root / "README.md"
    if not readme.is_file():
        return []
    spans = [(number, span) for number, line in prose_lines(readme.read_text(encoding="utf-8"))
             for span in backticked(line)]
    problems = []
    for option in options:
        mention = re.compile(rf"(?<![\w-]){re.escape(option)}(?![\w-])")
        if not any(mention.search(span) for _, span in spans):
            problems.append(f"README.md does not name the launch option `{option}` ({OPTIONS_FILE})")
    groups = {key.split(".")[0] for key in keys}
    for number, span in spans:
        for name in named_keys(span, groups):
            if name not in keys:
                problems.append(f"README.md:{number}: names the setting `{name}`, which does not exist (every key: "
                                f"{KEYS_FILE})")
    return problems


# ---- Repeated text ----


# A doc's prose as lowercase words: letters and digits, everything else a separator.
def doc_words(text):
    words = []
    for _, line in prose_lines(text):
        words.extend(re.findall(r"[a-z0-9]+", line.lower()))
    return words


# The same fact written in two places, found by shingling (Broder 1997, how search engines spot copied pages): every
# run of twelve words is looked up in a dictionary keyed by the run (Python hashes it), so the cost grows with the
# words read, not with pairs of docs. Reported once per pair of docs, with the first run they share.
def check_repeats(root):
    first_doc_of_run = {}
    pairs_reported = set()
    problems = []
    for file in markdown_files(root):
        path = relative(root, file)
        if not is_current_doc(path):
            continue
        words = doc_words(file.read_text(encoding="utf-8"))
        for first in range(len(words) - REPEATED_RUN_WORDS + 1):
            run = tuple(words[first:first + REPEATED_RUN_WORDS])
            seen = first_doc_of_run.setdefault(run, path)
            if seen == path or (seen, path) in pairs_reported:
                continue
            pairs_reported.add((seen, path))
            problems.append(f'{seen} and {path} repeat "{" ".join(run)}": keep it in one, link to it from the other')
    return problems


def all_problems(root):
    return (check_budgets(root) + check_rule_lines(root) + check_roadmap_steps(root) + check_paths(root)
            + check_index(root) + check_coverage(root) + check_layers(root) + check_os_headers(root)
            + check_os_clock(root) + check_readme(root)
            + check_repeats(root))


# ---- The docs report (warnings, never a failure) ----


# A line without its `code` spans: a path or command may hold digits that are not dates or timings.
def without_code(line):
    return re.sub(r"`[^`]*`", "", line)


# Every name in the code, its build files and its tools, in lowercase: the names a doc may put in backticks.
def code_identifiers(root):
    files = [root / name for name in ROOT_CODE_FILES if (root / name).exists()]
    for folder in COVERED_FOLDERS:
        files.extend(file for file in (root / folder).rglob("*") if file.is_file() and not is_skipped(root, file))
    # This check's own tests hold made-up names as data (`OldDecoder`): counted, every name would seem to exist.
    files = [file for file in files if relative(root, file) != "tools/test_docs_check.py"]
    names = set()
    for file in files:
        names.add(file.stem.lower())
        text = file.read_text(encoding="utf-8", errors="replace")
        names.update(name.lower() for name in re.findall(r"[A-Za-z0-9_]+", text))
    return names


# Whether the code has a name, in any case, whole or as underscore-separated parts of a longer one (`RUN_WORDS` in
# REPEATED_RUN_WORDS).
def code_has(identifiers, name):
    wanted = name.lower()
    if wanted in identifiers:
        return True
    pattern = re.compile(rf"(^|_){re.escape(wanted)}(_|$)")
    return any(pattern.search(identifier) for identifier in identifiers)


# The parts of a backticked span that name code: `Type`, `function()`, `Type::member`. Only spans that look like code
# (a capital past the first letter, an underscore, :: or a call) count, so plain words (`make`, `quit`) are not names.
def code_names(span):
    # Hex numbers in capitals (bytes like `BF` and `ED`) are values, not names.
    if re.fullmatch(r"[0-9A-F]+", span):
        return []
    looks_like_code = "(" in span or "::" in span
    parts = span.split("(")[0].split("::")
    for part in parts:
        if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", part):
            return []
        if "_" in part or any(character.isupper() for character in part[1:]):
            looks_like_code = True
    return parts if looks_like_code else []


# What the docs-review skill reads at the end of a phase: dates and measurements that belong in the build log or the
# roadmap, and backticked names the code no longer has. Warnings, not failures: a budget ("16 ms a frame") is a
# measurement-shaped fact that belongs where it is, and a rule may name what a later branch builds.
def docs_warnings(root):
    identifiers = code_identifiers(root)
    warnings = []
    for file in markdown_files(root):
        path = relative(root, file)
        if not is_current_doc(path):
            continue
        spans_warned = set()
        for number, line in prose_lines(file.read_text(encoding="utf-8")):
            where = f"{path}:{number}"
            prose = without_code(line)
            date = DATE.search(prose)
            if date is not None:
                warnings.append(f'{where} has a date ("{date.group()}"): history goes in the build log')
            measurement = MEASUREMENT.search(prose)
            if measurement is not None:
                warnings.append(f'{where} has a measurement ("{measurement.group()}"): if it was measured, '
                                f"not a budget, it goes in the build log")
            # Once per span in a doc, however many of its parts are missing (a type and its member both planned).
            for span in backticked(line):
                if span in spans_warned:
                    continue
                if any(not code_has(identifiers, name) for name in code_names(span)):
                    spans_warned.add(span)
                    warnings.append(f"{where} names `{span}`, which the code no longer has")
    return warnings


# tools/docs_check.py [--report]: the check fails on any problem; --report prints the warnings and never fails.
def main(arguments, root):
    if "--report" in arguments:
        warnings = docs_warnings(root)
        for warning in warnings:
            print(warning)
        print(f"{len(warnings)} docs warnings")
        return 0
    problems = all_problems(root)
    for problem in problems:
        print(f"docs: {problem}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:], Path.cwd()))
