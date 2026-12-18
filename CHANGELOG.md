# Changelog

## 0.1.0

The plan: run with no arguments in a git repository, `pickygit` now plans your uncommitted change.

- It makes a tree of your uncommitted files through a private index, so your staging stays as it
  is. Then it reads git's diff, with every output setting pinned on the command line. It runs the
  git you have, 2.36 or newer.
- It pulls the imports out of the changed TypeScript, C++, Rust, Python and Go files with
  tree-sitter, matches them to the changed files, and orders the change into commits by four fixed
  rules. There is no AI in this step, so the same change always gives the same plan.
- It prints the plan as one line of JSON with a schema number, in a terminal too, and keeps it in
  `<git dir>/pickygit/plan.json`. Commits have no titles yet: drafts arrive in 0.2.0.
- It writes no commit, moves no ref and never touches your files.
- When it can't plan, it prints one line on stderr, such as `pickygit: not inside a git repository`,
  and exits with 2. Anything but no arguments or `--version` prints `usage: pickygit [--version]`
  and exits with 2.
- On Windows, output now ends lines with `\n`, as on Linux and macOS.
- Nothing is vendored. The five grammars come through vcpkg overlay ports under `ports/`, each
  pinned to an upstream release commit and its SHA-512.
- CI gains four jobs. On every push, libFuzzer runs on the diff parser and the plan.json loader
  for 60 seconds each. On pull requests, the pull request's own pickygit plans it. Nightly,
  fuzzing and CodeQL run. Monthly, a job opens an issue when the vcpkg baseline is behind.
- The release archives carry notices for every library and grammar the binary now links.

0.0.1 was tagged but never published: its Windows build ended lines with `\r\n`.

## 0.0.1

The walking skeleton: no git features yet, only the build, the checks and the release around them.

- `pickygit --version` prints the version. If stdout can't be written, it says so on stderr and
  exits with 1. Anything else prints the usage and exits with 2.
- Exit codes 0 to 4, `std::expected` results, and `PICKYGIT_ASSERT`, which prints one JSON line
  and exits with 4.
- `cmake --workflow --preset check` runs every check: it builds with sanitizers and clang-tidy,
  runs the lint, and runs the tests.
- The lint fails the build on formatting, files over 400 lines, folders over 1,000 lines, folder
  budgets, comments, lint suppressions, any preprocessor use in `src/` or `tests/` but `#include`,
  `#pragma once` and `PICKYGIT_ASSERT`, an `#include` that leaves `src/` and `tests/`, reaches
  `tests/fixtures/` or names a file that is not C++, a line that ends in a backslash, tests that
  open files outside `tests/unit/fixture.cpp`, a path holding `vcpkg_installed`, which hides the
  file from clang-tidy, and a `;` in a file or folder name, which hides it from the lint.
- clang-tidy runs ten checks, with warnings as errors.
- CI runs the check on Windows with MSVC, Linux with GCC 14 and Clang 21, and macOS with Apple
  Clang. Every commit in a pull request must pass the check on its own and change at most 2,000
  lines.
- Actions are pinned by commit SHA, with Dependabot and OpenSSF Scorecard.
- A `v*` tag builds Windows x64, Linux x64 and macOS arm64 archives, writes SHA256SUMS, records
  build provenance and drafts a GitHub Release.
