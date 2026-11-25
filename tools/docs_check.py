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


def relative(root, file):
    return file.relative_to(root).as_posix()


def markdown_files(root):
    files = []
    for file in sorted(root.rglob("*.md")):
        if not SKIPPED_FOLDERS.intersection(file.relative_to(root).parts):
            files.append(file)
    return files


# The files Claude reads as instructions: CLAUDE.md files, rules and skills.
def is_rule_file(path):
    return (path == "CLAUDE.md" or path.endswith("/CLAUDE.md") or re.fullmatch(r"\.claude/rules/[^/]+\.md", path)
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
    if path == "docs/BUILDLOG.md":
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


def all_problems(root):
    return check_budgets(root) + check_rule_lines(root) + check_roadmap_steps(root)


def main():
    problems = all_problems(Path.cwd())
    for problem in problems:
        print(f"docs: {problem}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
