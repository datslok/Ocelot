---
name: docs-review
description: Use at the end of a roadmap phase, after a large feature, or when the user asks to review the docs.
---

# Docs review

Homes and budgets: `.claude/rules/docs.md`. Shrinking: `compact-docs` skill.

1. **Placement:** read every `CLAUDE.md`, `.claude/rules/*`, skill and `docs/INDEX.md`. Move each item to its narrowest home; merge duplicates into one with links to it.
2. **Truth:** check each rule and named file or function against the code; fix or delete what is stale (deletions listed for the user first). Start from `python -I tools/docs_check.py --report`: a date or measurement moves to the build log, a name the code lacks is fixed.
3. **Roadmap:** in the finished phase, keep every step's line with its checkbox and branch names, and cut the detail under it (its substeps); add "(done)" to the phase's heading; mark the current phase in the status line and its heading.
4. **Architecture:** each file describes the code as it is now; history and measurements belong in `docs/BUILDLOG.md`. Split any file over its budget into narrower topics.
5. **`README.md`:** features and controls current, within its budget.
6. **Memory:** project rules out of Claude's memory (they live in `CLAUDE.md`, rules or skills); duplicates merged; stale entries deleted.
7. `python -I tools/docs_check.py` passes; the hook's vanished facts are each explained to the user.
