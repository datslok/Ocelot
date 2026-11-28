"""Tests of tools/docs_check.py, the checks that keep the docs true and small.

Run from the repo root: python -I tools/test_docs_check.py (docs/architecture/docs-check.md)
"""

import contextlib
import io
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
            "docs/buildlog/phase-01.md": "x" * 30 * 1024,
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
            "docs/buildlog/phase-01.md": 30,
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


class Paths(RepoTest):
    def test_paths_that_exist_pass(self):
        root = self.repo({
            "CLAUDE.md": "See `tools/check.py`, `src/base/`, `base/utf8.h`, `base/utf8` and `utf8.cpp`.\n",
            "tools/check.py": "",
            "src/base/utf8.h": "",
            "src/base/utf8.cpp": "",
        })
        self.assertEqual(docs_check.check_paths(root), [])

    def test_a_missing_path_is_named_with_its_doc(self):
        root = self.repo({"docs/architecture/a.md": "Covers: `src/a/`\n\nRead `tools/gone.py`.\n"})
        problems = docs_check.check_paths(root)
        self.assertEqual(len(problems), 2, problems)
        self.assertIn("docs/architecture/a.md:3: `tools/gone.py`", problems[1])

    def test_a_missing_bare_file_name_is_named(self):
        root = self.repo({"README.md": "Run `gone.ps1`.\n"})
        self.assertOneProblem(docs_check.check_paths(root), "README.md:1", "`gone.ps1`")

    # Placeholders, wildcards, commands, flags, Windows paths, links, build outputs and other names are not paths.
    def test_things_that_are_not_repo_paths_are_skipped(self):
        spans = ["docs/<name>.md", "*.md", "-Build", "tests.exe utf8", r"E:\Code", "https://a.org/b",
                 "build/release/tests.exe", "tests.exe", "test_times.txt", ".gitattributes", "std::u32string",
                 "~/.ocelot-private.txt"]
        root = self.repo({"CLAUDE.md": " ".join(f"`{span}`" for span in spans) + "\n"})
        self.assertEqual(docs_check.check_paths(root), [])

    def test_plans_history_and_research_may_name_what_does_not_exist_yet(self):
        root = self.repo({
            "ROADMAP.md": "- [ ] `src/html/tokenizer.cpp`\n",
            "docs/BUILDLOG.md": "`src/old.cpp` was dropped.\n",
            "docs/research/PLAN.md": "`src/js/` later.\n",
        })
        self.assertEqual(docs_check.check_paths(root), [])

    def test_code_blocks_are_skipped(self):
        root = self.repo({"CLAUDE.md": "```\n`src/example.cpp`\n```\n"})
        self.assertEqual(docs_check.check_paths(root), [])

    # The layout table is the plan for src/: its folders may be named before they exist, but not files in them.
    def test_a_planned_folder_of_the_layout_may_be_named(self):
        root = self.repo({
            "docs/LAYOUT.md": "| 9 | `platform/` | Window |\n",
            "CLAUDE.md": "OS headers only in `platform/`, as in `platform/window.h`.\n",
        })
        self.assertOneProblem(docs_check.check_paths(root), "CLAUDE.md:1", "`platform/window.h`")


class Index(RepoTest):
    def test_every_doc_listed_passes(self):
        root = self.repo({
            "docs/INDEX.md": "| `docs/architecture/base.md` | Base |\n| `docs/BUILDLOG.md` | Log |\n",
            "docs/architecture/base.md": "",
            "docs/BUILDLOG.md": "",
        })
        self.assertEqual(docs_check.check_index(root), [])

    def test_a_doc_missing_from_the_index_is_named(self):
        root = self.repo({"docs/INDEX.md": "# Docs index\n", "docs/architecture/base.md": ""})
        self.assertOneProblem(docs_check.check_index(root), "docs/architecture/base.md", "docs/INDEX.md")


class Coverage(RepoTest):
    def test_code_under_a_covers_prefix_passes(self):
        root = self.repo({
            "docs/architecture/base.md": "# Base\n\nCovers: `src/base/`, `tests/`, `tools/check.py`\n",
            "src/base/utf8.cpp": "",
            "tests/test.h": "",
            "tools/check.py": "",
        })
        self.assertEqual(docs_check.check_coverage(root), [])

    def test_code_no_covers_line_claims_is_named(self):
        root = self.repo({
            "docs/architecture/base.md": "Covers: `src/base/`\n",
            "src/base/utf8.cpp": "",
            "src/html/tokenizer.cpp": "",
            "tools/check.py": "",
        })
        problems = docs_check.check_coverage(root)
        self.assertEqual(len(problems), 2, problems)
        self.assertIn("src/html/tokenizer.cpp", problems[0])
        self.assertIn("tools/check.py", problems[1])

    # Each prefix with the doc claiming it, which the hooks' docs reminder names.
    def test_covering_docs(self):
        root = self.repo({
            "docs/architecture/base.md": "Covers: `src/base/`\n",
            "docs/architecture/hooks.md": "# Hooks\n\nCovers: `tools/hooks/`, `.claude/settings.json`\n",
        })
        self.assertEqual(docs_check.covering_docs(root), {"src/base/": "docs/architecture/base.md",
                                                          "tools/hooks/": "docs/architecture/hooks.md",
                                                          ".claude/settings.json": "docs/architecture/hooks.md"})

    def test_only_the_covers_line_claims(self):
        root = self.repo({"docs/architecture/base.md": "Covers: `src/base/`\n\nSee `src/html/`.\n",
                          "src/html/tokenizer.cpp": ""})
        self.assertOneProblem(docs_check.check_coverage(root), "src/html/tokenizer.cpp")


LAYOUT = """# Source layout

| Layer | Folder | Holds |
|---|---|---|
| 0 | `base/` | Strings |
| 1 | `core/` | Settings |
| 1 | `unicode/` | Character data |
| 2 | `text/` | Fonts |
| 9 | `platform/` | Window |
| 11 | `app/` | main |
"""


class LayeredTest(RepoTest):
    def layered_repo(self, files):
        return self.repo({"docs/LAYOUT.md": LAYOUT, **files})


class Layers(LayeredTest):
    def test_includes_from_lower_layers_and_the_own_folder_pass(self):
        root = self.layered_repo({
            "src/text/font.cpp": '#include "text/font.h"\n#include "core/settings.h"\n#include "base/utf8.h"\n',
            "src/core/settings.h": "#include <vector>\n",
            "src/app/main.cpp": '#include "text/font.h"\n',
        })
        self.assertEqual(docs_check.check_layers(root), [])

    def test_an_include_from_a_higher_layer_is_named_with_its_line(self):
        root = self.layered_repo({"src/base/utf8.cpp": '#include "base/utf8.h"\n#include "core/settings.h"\n'})
        self.assertOneProblem(docs_check.check_layers(root), "src/base/utf8.cpp:2", "`core/settings.h`")

    def test_an_include_from_another_folder_of_the_same_layer_is_named(self):
        root = self.layered_repo({"src/core/settings.cpp": '#include "unicode/data.h"\n'})
        self.assertOneProblem(docs_check.check_layers(root), "src/core/settings.cpp:1", "`unicode/data.h`")

    def test_includes_must_name_their_folder_from_the_src_root(self):
        root = self.layered_repo({"src/core/settings.cpp": '#include "settings.h"\n#include "../base/utf8.h"\n'})
        problems = docs_check.check_layers(root)
        self.assertEqual(len(problems), 2, problems)
        self.assertIn("src/core/settings.cpp:1", problems[0])
        self.assertIn("src/core/settings.cpp:2", problems[1])

    def test_folders_missing_from_the_layout_are_named(self):
        root = self.layered_repo({"src/mystery/a.cpp": "", "src/core/b.cpp": '#include "nowhere/x.h"\n'})
        problems = docs_check.check_layers(root)
        self.assertEqual(len(problems), 2, problems)
        self.assertIn("src/core/b.cpp:1", problems[0])
        self.assertIn("src/mystery", problems[1])

    def test_commented_out_includes_are_not_includes(self):
        root = self.layered_repo({"src/base/utf8.cpp": '// #include "core/settings.h"\n'})
        self.assertEqual(docs_check.check_layers(root), [])


class OsHeaders(LayeredTest):
    def test_os_sdl_and_gpu_headers_in_platform_pass(self):
        root = self.layered_repo({"src/platform/window.cpp": (
            "#include <windows.h>\n#include <unistd.h>\n#include <sys/mman.h>\n"
            "#include <SDL3/SDL.h>\n#include <vulkan/vulkan.h>\n")})
        self.assertEqual(docs_check.check_os_headers(root), [])

    def test_standard_headers_pass_everywhere(self):
        root = self.layered_repo({"src/base/utf8.cpp": (
            "#include <vector>\n#include <cstdio>\n#include <csignal>\n#include <string.h>\n")})
        self.assertEqual(docs_check.check_os_headers(root), [])

    def test_windows_h_outside_platform_is_named_with_its_line(self):
        root = self.layered_repo({"src/core/settings.cpp": '#include "core/settings.h"\n#include <windows.h>\n'})
        self.assertOneProblem(docs_check.check_os_headers(root), "src/core/settings.cpp:2", "`windows.h`",
                              "platform/")

    def test_each_kind_of_os_header_is_named(self):
        root = self.layered_repo({"src/text/font.cpp": (
            "#include <Windows.h>\n#include <winsock2.h>\n#include <unistd.h>\n#include <sys/mman.h>\n"
            "#include <pthread.h>\n#include <SDL3/SDL.h>\n#include <vulkan/vulkan.h>\n#include <d3d11.h>\n")})
        problems = docs_check.check_os_headers(root)
        self.assertEqual([problem.split(":")[1] for problem in problems], [str(line) for line in range(1, 9)])

    def test_commented_out_os_headers_are_not_includes(self):
        root = self.layered_repo({"src/base/utf8.cpp": "// #include <windows.h>\n"})
        self.assertEqual(docs_check.check_os_headers(root), [])


class OsClock(LayeredTest):
    def test_the_clocks_own_files_and_platform_may_read_the_os_clock(self):
        root = self.layered_repo({
            "src/core/clock.h": "std::chrono::steady_clock::time_point start;\n",
            "src/core/clock.cpp": "return std::chrono::system_clock::now();\n",
            "src/platform/command_pipe.cpp": "const ULONGLONG deadline = GetTickCount64();\n",
        })
        self.assertEqual(docs_check.check_os_clock(root), [])

    def test_each_way_of_reading_the_os_clock_elsewhere_is_named_with_its_line(self):
        root = self.layered_repo({"src/text/font.cpp": (
            "int a = 1;\n"
            "auto b = std::chrono::steady_clock::now();\n"
            "auto c = std::chrono::system_clock::now();\n"
            "auto d = std::chrono::high_resolution_clock::now();\n"
            "auto e = std::time(nullptr);\n"
            "auto f = time(NULL);\n"
            "auto g = GetTickCount64();\n"
            "QueryPerformanceCounter(&h);\n"
            "GetSystemTimeAsFileTime(&i);\n"
            "auto j = clock();\n")})
        problems = docs_check.check_os_clock(root)
        self.assertEqual([problem.split(":")[1] for problem in problems], [str(line) for line in range(2, 11)])
        self.assertIn("core::Clock", problems[0])

    def test_comments_and_names_that_only_contain_clock_words_pass(self):
        root = self.layered_repo({"src/core/settings.cpp": (
            "// Read through core::Clock, never steady_clock.\n"
            "int timeout(int ticks);\n"
            "int stopClock();\n"
            "double runtime(int x);\n"
            "double r = runtime();\n"
            "int c = timer.clock();\n"
            "int d = page->time(0);\n"
            "const Clock& clock = fake;\n")})
        self.assertEqual(docs_check.check_os_clock(root), [])


TWELVE = "one two three four five six seven eight nine ten eleven twelve"


class Repeats(RepoTest):
    def test_twelve_words_in_two_docs_are_named_with_both_docs(self):
        root = self.repo({"README.md": f"Intro. {TWELVE}.\n", "docs/architecture/a.md": f"{TWELVE} and more\n"})
        self.assertOneProblem(docs_check.check_repeats(root), "README.md", "docs/architecture/a.md", TWELVE)

    def test_eleven_shared_words_pass(self):
        eleven = TWELVE.rsplit(" ", 1)[0]
        root = self.repo({"README.md": f"{eleven} x\n", "docs/architecture/a.md": f"{eleven} y\n"})
        self.assertEqual(docs_check.check_repeats(root), [])

    def test_case_punctuation_and_line_breaks_do_not_hide_a_repeat(self):
        shouted = TWELVE.upper().replace(" ", ", ", 3).replace("SEVEN ", "SEVEN\n")
        root = self.repo({"README.md": f"{TWELVE}\n", "docs/architecture/a.md": f"{shouted}\n"})
        self.assertEqual(len(docs_check.check_repeats(root)), 1)

    def test_a_pair_of_docs_is_named_once(self):
        thirteen = f"{TWELVE} thirteen fourteen"
        root = self.repo({"README.md": f"{thirteen}\n", "docs/architecture/a.md": f"{thirteen}\n"})
        self.assertEqual(len(docs_check.check_repeats(root)), 1)

    def test_each_pair_sharing_a_run_is_named(self):
        root = self.repo({"README.md": TWELVE, "docs/architecture/a.md": TWELVE, "docs/architecture/b.md": TWELVE})
        self.assertEqual(len(docs_check.check_repeats(root)), 2)

    def test_a_repeat_within_one_doc_passes(self):
        root = self.repo({"README.md": f"{TWELVE}\n\n{TWELVE}\n"})
        self.assertEqual(docs_check.check_repeats(root), [])

    def test_plans_history_research_and_code_blocks_may_repeat(self):
        root = self.repo({
            "docs/architecture/a.md": f"{TWELVE}\n```\nsome code {TWELVE}\n```\n",
            "ROADMAP.md": TWELVE,
            "docs/BUILDLOG.md": TWELVE,
            "docs/research/PLAN.md": TWELVE,
            "README.md": f"```\n{TWELVE}\n```\n",
        })
        self.assertEqual(docs_check.check_repeats(root), [])


# A program whose README is checked: its option list and its settings-keys test, as the real files hold them.
class ReadmeTest(RepoTest):
    OPTIONS = 'constexpr const char* optionList = "Options: --pipe <name>, --hidden, --send <command...>";\n'
    KEYS = ('TEST(theBrowserSettingsKeysAreKept) {\n'
            '    const std::string expected = std::string("commands.pipe=\\"main\\" ") +\n'
            '                                 "window.width=1024 window.printInput=false ";\n'
            '}\n')

    def program(self, readme):
        return self.repo({"src/app/launch_options.cpp": self.OPTIONS,
                          "tests/browser_settings_test.cpp": self.KEYS, "README.md": readme})


class Readme(ReadmeTest):
    def test_every_option_and_real_keys_pass(self):
        root = self.program("| `ocelot.exe --pipe <name>` | a |\n| `ocelot.exe --hidden` | b |\n"
                            "`--send set window.printInput true` and `--set window.width=800`.\n")
        self.assertEqual(docs_check.check_readme(root), [])

    def test_an_option_missing_from_the_readme_is_named(self):
        root = self.program("`--pipe <name>`, `--send help`.\n")
        self.assertOneProblem(docs_check.check_readme(root), "--hidden", "src/app/launch_options.cpp")

    # An option named outside code, or as part of a longer one, does not count.
    def test_an_option_only_in_prose_or_inside_another_is_missing(self):
        root = self.program("Start it with --hidden. `--pipe x`, `--send-all`, `--send y`.\n")
        self.assertOneProblem(docs_check.check_readme(root), "--hidden")
        root = self.program("`--hiddenness`, `--pipe x`, `--send y`.\n")
        self.assertOneProblem(docs_check.check_readme(root), "--hidden")

    def test_a_key_that_does_not_exist_is_named_with_its_line(self):
        root = self.program("`--pipe a` `--hidden` `--send b`\n`--send set window.background.red 0`\n")
        self.assertOneProblem(docs_check.check_readme(root), "README.md:2", "window.background.red")

    # Files and other dotted names are not keys: only a known group's first word makes one.
    def test_names_outside_the_settings_groups_are_not_keys(self):
        root = self.program("`--pipe a` `--hidden` `--send b` `settings.cfg` `ocelot.exe` `docs/INDEX.md`\n")
        self.assertEqual(docs_check.check_readme(root), [])

    # Without the program's files (another repo's docs), there is nothing to compare with.
    def test_without_the_programs_files_nothing_is_checked(self):
        root = self.repo({"README.md": "`--anything` `window.nothing`\n"})
        self.assertEqual(docs_check.check_readme(root), [])


class Report(RepoTest):
    def test_dates_in_current_docs_are_warned_of(self):
        root = self.repo({"README.md": "Built 2026-11-25.\nFixed on Nov 25.\n"})
        warnings = docs_check.docs_warnings(root)
        self.assertEqual(len(warnings), 2, warnings)
        self.assertIn("README.md:1", warnings[0])
        self.assertIn("README.md:2", warnings[1])

    def test_measurements_are_warned_of(self):
        root = self.repo({"README.md": "A frame takes 16 ms.\n"})
        self.assertEqual(len(docs_check.docs_warnings(root)), 1)

    def test_dates_in_code_in_code_blocks_or_in_history_are_not(self):
        root = self.repo({
            "README.md": "Run `--since 2026-11-25`.\n```\nNov 25\n```\n",
            "docs/BUILDLOG.md": "## Nov 25\n",
        })
        self.assertEqual(docs_check.docs_warnings(root), [])

    def test_names_the_code_has_pass(self):
        root = self.repo({
            "src/base/utf8.h": "class Utf8Decoder {\n    void decode();\n};\nint REPEATED_RUN_WORDS = 12;\n",
            "README.md": "`Utf8Decoder`, `Utf8Decoder::decode`, `decode()`, `RUN_WORDS`, `utf8`, `quit`, `make`\n",
        })
        self.assertEqual(docs_check.docs_warnings(root), [])

    # Benchmarks and the build file for others' code are ours too: their targets and keywords are names.
    def test_names_in_benchmarks_and_third_party_pass(self):
        root = self.repo({
            "benchmarks/CMakeLists.txt": "add_executable(glyph_benchmark\n    glyph_benchmark.cpp\n)\n",
            "third_party/CMakeLists.txt": "add_library(harfbuzz STATIC EXCLUDE_FROM_ALL\n)\n",
            "README.md": "`glyph_benchmark` and `EXCLUDE_FROM_ALL`\n",
        })
        self.assertEqual(docs_check.docs_warnings(root), [])

    # And like src/, they need a doc claiming them.
    def test_benchmarks_no_covers_line_claims_are_named(self):
        root = self.repo({
            "docs/architecture/base.md": "Covers: `src/`\n",
            "benchmarks/glyph_benchmark.cpp": "",
        })
        problems = docs_check.check_coverage(root)
        self.assertEqual(len(problems), 1, problems)
        self.assertIn("benchmarks/glyph_benchmark.cpp", problems[0])

    def test_hex_numbers_are_not_names(self):
        root = self.repo({"README.md": "After `E0` the next byte is `A0`-`BF`; after `ED` it is `80`-`9F`.\n"})
        self.assertEqual(docs_check.docs_warnings(root), [])

    # The docs check's own tests hold made-up names as data; they are not code.
    def test_names_only_in_the_docs_checks_tests_are_missing(self):
        root = self.repo({"tools/test_docs_check.py": "OldDecoder = 1\n", "README.md": "`OldDecoder`\n"})
        self.assertEqual(len(docs_check.docs_warnings(root)), 1)

    def test_a_name_of_several_missing_parts_is_warned_of_once(self):
        root = self.repo({"README.md": "`CommandRegistry::execute`\n"})
        self.assertEqual(len(docs_check.docs_warnings(root)), 1)

    def test_a_name_the_code_no_longer_has_is_warned_of_once(self):
        root = self.repo({
            "src/base/utf8.h": "class Utf8Decoder {};\n",
            "README.md": "`OldDecoder` and `OldDecoder` and `Utf8Decoder::gone`\n",
        })
        warnings = docs_check.docs_warnings(root)
        self.assertEqual(len(warnings), 2, warnings)
        self.assertIn("`OldDecoder`", warnings[0])
        self.assertIn("`Utf8Decoder::gone`", warnings[1])

    def test_the_report_prints_warnings_and_never_fails(self):
        root = self.repo({"README.md": "Built 2026-11-25.\n", "CLAUDE.md": "x\n" * 5000})
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_check.main(["--report"], root)
        self.assertEqual(code, 0)
        self.assertIn("README.md:1", output.getvalue())
        self.assertIn("1 docs warnings", output.getvalue())

    def test_the_check_fails_on_problems_and_ignores_warnings(self):
        root = self.repo({"README.md": "Built 2026-11-25.\n", "CLAUDE.md": "x\n" * 5000})
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_check.main([], root)
        self.assertEqual(code, 1)
        self.assertIn("CLAUDE.md", output.getvalue())
        self.assertNotIn("2026-11-25", output.getvalue())


class WholeRun(RepoTest):
    def test_a_clean_repo_has_no_problems(self):
        root = self.repo({"CLAUDE.md": "# Rules\n\nShort.\n", "ROADMAP.md": "- [ ] A step\n"})
        self.assertEqual(docs_check.all_problems(root), [])

    def test_problems_from_every_check_are_gathered(self):
        root = self.repo({"CLAUDE.md": "short line\n" * 900, "ROADMAP.md": "- [ ] " + "x" * 200 + "\n"})
        self.assertEqual(len(docs_check.all_problems(root)), 2)


if __name__ == "__main__":
    # The report on stdout: PowerShell 5.1 wraps a program's stderr in error records, which clutter the suite's log.
    unittest.main(testRunner=unittest.TextTestRunner(stream=sys.stdout))
