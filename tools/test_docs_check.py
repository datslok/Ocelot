"""Tests of tools/docs_check.py, the checks that keep the docs true and small.

Run from the repo root: python -I tools/test_docs_check.py (docs/architecture/docs-check.md)
"""

import sys
import tempfile
import unittest
from pathlib import Path

TOOLS_FOLDER = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS_FOLDER))

import docs_check  # noqa: E402


# Each test builds a small repo of its own in a temporary folder: {relative path: text}.
class FakeRepo:
    def __init__(self, files):
        self.folder = tempfile.TemporaryDirectory()
        self.root = Path(self.folder.name)
        for path, text in files.items():
            self.write(path, text)

    def write(self, path, text):
        file = self.root / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(text, encoding="utf-8", newline="\n")

    def close(self):
        self.folder.cleanup()


class RepoTest(unittest.TestCase):
    def repo(self, files):
        repo = FakeRepo(files)
        self.addCleanup(repo.close)
        return repo.root

    def assertOneProblem(self, problems, *parts):
        self.assertEqual(len(problems), 1, problems)
        for part in parts:
            self.assertIn(part, problems[0])


class Budgets(RepoTest):
    def test_files_at_their_budget_pass(self):
        root = self.repo({
            "CLAUDE.md": "x" * 8 * 1024,
            ".claude/rules/docs.md": "x" * 4 * 1024,
            ".claude/skills/drive/SKILL.md": "x" * 4 * 1024,
            "src/html/CLAUDE.md": "x" * 4 * 1024,
            "README.md": "x" * 20 * 1024,
            "docs/architecture/base.md": "x" * 20 * 1024,
            "docs/research/PLAN.md": "x" * 20 * 1024,
            "docs/BUILDLOG.md": "x" * 30 * 1024,
        })
        self.assertEqual(docs_check.check_budgets(root), [])

    def test_each_kind_of_file_one_byte_over_is_named(self):
        cases = {
            "CLAUDE.md": 8,
            ".claude/rules/docs.md": 4,
            ".claude/skills/drive/SKILL.md": 4,
            "src/html/CLAUDE.md": 4,
            "README.md": 20,
            "docs/architecture/base.md": 20,
            "docs/research/PLAN.md": 20,
            "docs/BUILDLOG.md": 30,
        }
        for path, kilobytes in cases.items():
            with self.subTest(path=path):
                root = self.repo({path: "x" * (kilobytes * 1024 + 1)})
                self.assertOneProblem(docs_check.check_budgets(root), path, f"{kilobytes} KB")


class RuleLines(RepoTest):
    def test_a_wall_of_prose_in_a_rule_file_is_named_with_its_line(self):
        root = self.repo({".claude/rules/docs.md": "# Docs\n\n" + "word " * 81 + "\n"})
        self.assertOneProblem(docs_check.check_rule_lines(root), ".claude/rules/docs.md:3")

    def test_table_rows_and_code_blocks_may_be_long(self):
        long = "x" * 500
        root = self.repo({"CLAUDE.md": f"| {long} |\n```\n{long}\n```\n" + "short line\n"})
        self.assertEqual(docs_check.check_rule_lines(root), [])

    def test_only_files_claude_reads_as_rules_are_checked(self):
        root = self.repo({"docs/architecture/base.md": "word " * 100 + "\n"})
        self.assertEqual(docs_check.check_rule_lines(root), [])


class RoadmapSteps(RepoTest):
    def test_a_long_step_is_named_with_its_line(self):
        root = self.repo({"ROADMAP.md": "# Roadmap\n\n- [ ] " + "x" * 121 + "\n- [x] short\n"})
        self.assertOneProblem(docs_check.check_roadmap_steps(root), "ROADMAP.md:3", "121")

    def test_a_step_of_120_characters_passes(self):
        root = self.repo({"ROADMAP.md": "- [ ] " + "x" * 120 + "\n"})
        self.assertEqual(docs_check.check_roadmap_steps(root), [])

    def test_code_and_link_targets_do_not_count(self):
        step = "x" * 100 + " `" + "a" * 50 + "` [plan](" + "docs/" * 20 + ")"
        root = self.repo({"ROADMAP.md": "- [ ] " + step + "\n"})
        self.assertEqual(docs_check.check_roadmap_steps(root), [])

    def test_substeps_are_steps_too(self):
        root = self.repo({"ROADMAP.md": "- [ ] Step\n  - [ ] 1. " + "x" * 120 + "\n"})
        self.assertOneProblem(docs_check.check_roadmap_steps(root), "ROADMAP.md:2")

    def test_other_lines_are_not_steps(self):
        root = self.repo({"ROADMAP.md": "Milestone: " + "x" * 200 + "\n- plain bullet " + "x" * 200 + "\n"})
        self.assertEqual(docs_check.check_roadmap_steps(root), [])


class WholeRun(RepoTest):
    def test_a_clean_repo_has_no_problems(self):
        root = self.repo({"CLAUDE.md": "# Rules\n\nShort.\n", "ROADMAP.md": "- [ ] A step\n"})
        self.assertEqual(docs_check.all_problems(root), [])

    def test_problems_from_every_check_are_gathered(self):
        root = self.repo({"CLAUDE.md": "short line\n" * 900, "ROADMAP.md": "- [ ] " + "x" * 200 + "\n"})
        self.assertEqual(len(docs_check.all_problems(root)), 2)


if __name__ == "__main__":
    unittest.main()
