---
name: compact-docs
description: Use when a doc, CLAUDE.md, rule or skill is over its budget, has grown hard to read, or the user asks to shorten docs. Shrinks them without losing a fact.
---

# Compact docs without losing meaning

Budgets and homes: root `CLAUDE.md`, "Where new information goes". The goal is the same facts in fewer words, each in its narrowest home.

**Meaning comes before size.** If a cut would drop or blur any meaning (a reason, a condition, a number, a nuance), do not make it: split the file instead. Two files that keep every meaning beat one file under budget.

## Order of cuts (cheapest loss first)

1. **Move, don't delete:** history, dates, measurements and "tried and dropped" go to `docs/BUILDLOG.md`; a plan's choices to its research doc; a folder's rule to `src/<folder>/CLAUDE.md`; a procedure to a skill.
2. **Duplicates become links:** keep the fact in its one home, link to it from the others.
3. **Split by topic:** an architecture file past its budget becomes two narrower files, each with its own `Covers:` line, both in `docs/INDEX.md`. Never split mid-topic just to fit. Prefer this to step 5 whenever rewording would lose meaning.
4. **Rules a tool can check become the tool:** move the rule into `tools/docs_check.py`, a hook or a test, and delete the prose.
5. **Then wording:** prose into bullets and tables, filler cut ("in order to" to "to"), one idea per bullet. Keep every name, number with its unit, link and reason.
6. **Delete only** what is no longer true (check the code first) or a duplicate whose home is named.

## Check and report

- `python -I tools/docs_check.py` passes (budgets, paths, index, repeated text).
- Before the commit the `commands` hook lists facts (backticked names, links, numbers with units) gone from every doc. For each one: moved (say where), stale (say why), or restore it.
- Tell the user in the reply what was dropped and why. Never compact and change meaning in the same commit.
