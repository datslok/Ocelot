---
paths:
  - "**/*.md"
  - "docs/**"
---

# Where new information goes

Pick the narrowest home. One home per fact; elsewhere, link to it.

| Kind | Home |
|---|---|
| A step, planned or done: one short line, its branch, the doc with its plan | `ROADMAP.md` |
| How it works now | `docs/architecture/<system>.md`, its `Covers:` line naming its folders |
| Why, what was tried and measured (at most 10 bullets a branch) | `docs/BUILDLOG.md` |
| Research and sources | `docs/research/<TOPIC>.md`, listed in `docs/INDEX.md` |
| Features, controls | `README.md` |
| A rule for almost every task | root `CLAUDE.md` |
| A rule for one folder | `src/<folder>/CLAUDE.md` |
| A rule across folders | `.claude/rules/<name>.md` with `paths:` |
| A procedure | `.claude/skills/<name>/SKILL.md` |
| A check a tool can make | a test or a hook, not a rule |

- **Written for a reader:** short paragraphs of one idea, headings, bullets with a bold lead-in, tables where data is tabular. In files Claude reads as rules, no paragraph past four sentences.
- Dense: no history or dates outside `BUILDLOG.md` and `ROADMAP.md`. When behaviour changes, rewrite its section; do not append.
- **Budgets** (`tools/docs_check.py` fails past them): root `CLAUDE.md` 8 KB; each folder `CLAUDE.md`, rule and skill 4 KB; `README.md` 20 KB; each architecture or research file 20 KB; a `ROADMAP.md` step 120 characters of prose. Long logs split into 30 KB parts listed by their index.
- **Compact, never lose meaning:** every fact, number, reason and source survives, moved to its home when over budget; if trimming would lose meaning, split the file instead. How: `compact-docs` skill. Before each commit the hook names facts gone from every doc; tell the user what was dropped and why.
- Each feature branch: its `BUILDLOG.md` entry, its architecture section, and `README.md` if users see it.
