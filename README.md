# Ocelot

Ocelot is a web browser written from scratch in C++23: its own HTML, CSS, layout, painting, networking and JavaScript engine. Fast and capable, with a built-in ad blocker and plugins written in JavaScript.

- [ROADMAP.md](ROADMAP.md): what is built and what comes next
- [docs/research/BROWSER_PLAN.md](docs/research/BROWSER_PLAN.md): how it is designed and why
- [docs/INDEX.md](docs/INDEX.md): every doc

Status: planned; no code yet.

## Requirements

Windows with **MSYS2** (UCRT64): GCC with C++23, CMake, Ninja, SDL3. Linux support is planned.

## After cloning

Switch on the git hooks, which refuse a commit holding personal details (home folders, email addresses):

```
git config core.hooksPath tools/githooks
```

Words of your own to refuse too, such as your username, go one per line in `~/.ocelot-private.txt`, outside the repo ([docs/architecture/personal-check.md](docs/architecture/personal-check.md)).
