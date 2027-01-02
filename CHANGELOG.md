# Changelog

## 0.3.1

Better plans, in any language.

- pickygit no longer knows any programming language. It used to read the imports of TypeScript, C++,
  Rust, Python and Go files and called everything else "not code". Now a file waits for the one that
  brings a name it uses, and a file that loses a name waits for those that stop using it. The names
  come from the text, so the order follows the same rule in every language.
- Files are grouped by every word in their changed lines, with no list of keywords, and files that
  carry the same edit go together.
- A test goes with the file it is named after. Tests are found by the word `test` in their path, or
  by the word the repository uses itself, such as `spec`.
- A file whose changes have nothing to do with each other is cut into several commits. It stays
  whole when that isn't clear.
- A draft title says what the changed lines say most, not only which file changed. A file name that
  stands in four or more folders says little, so the title takes the folder's name instead. Such
  names are learned from your last commits; the fixed list (`index`, `mod`, `lib`, `main`,
  `__init__`) is gone.
- Up to 16 files that wait for each other in a loop share one commit. In a larger loop pickygit
  gives up the waits that name a file least clearly, where it used to put all of them into one
  commit. `[1] Status` counts these as warnings, and the JSON lists them in `warnings`. They don't
  change the exit code and don't stop an apply, but such a commit may not build by itself.
- Small changes open faster, because nothing is parsed any more. Very large ones take longer,
  because every word is compared: about a second more for a thousand files.

Changed in the order of commits:

- Config files and assets no longer come first. They take their place like any other file, and still
  come before code that names them. Commits that only add files come before those that edit when
  nothing else decides.
- In an asset folder only binary files and links share a commit. A text file there gets its own.
- A commit's place follows its first file that isn't a test.
- A file that only a new migration uses no longer moves forward. It still comes before that
  migration.
- A deleted migration goes by its file name, like the others.
- A test that only moved or changed its mode goes with the changed file its text names best.
- The note says "needs #1" instead of "imports #1", and "2 later commits need it" counts the commits
  that must come after this one.

## 0.3.0

Apply: `m` on the review screen now writes the planned commits to your branch.

- A popup shows the work before anything is written. Your `commit-msg` hook checks every title. If
  you set a build command with `git config pickygit.check "<command>"`, it runs on every planned
  commit, in a folder outside the repository. The popup lists what the hook turns down and what
  doesn't build, with the last lines each printed, and nothing can be written until that is fixed.
- The commits together must give exactly your files, or none of them is written. pickygit never
  changes your files, and what you left out of the plan stays as it was.
- All commits reach your branch in one step. The commit you were on before is kept as
  `refs/pickygit/backup/<n>`, and the screen names it. The README says how to go back to it.
- If pickygit is stopped in the middle, your branch is either as it was or has all the commits. In
  the second case the next `pickygit` finishes the rest and says so. If you staged something in
  between, it can't: run `git reset` then, which leaves your files as they are.
- Commits are signed when `commit.gpgSign` is on, and git can ask for your passphrase.
- `pickygit apply` opens the review screen with the popup already open. Without a terminal it is a
  dry run for scripts and agents, which never applies. It prints one line of JSON, and exits with 0
  if an apply would succeed, with 1 when there are problems, and with 3 when your files, your branch
  or the plan changed meanwhile.
- pickygit now refuses a repository in the middle of a `git am` or a `git bisect`, with exit code 2.

Fixed:

- Asking for more context with `}` on a file that was only renamed or only got a new mode closed
  pickygit with a "bug" line and exit code 4.
- A test file that was only renamed or only got a new mode could land in the first commit, beside
  something unrelated, when it and its file import each other. It now goes with a file it imports or
  with one that imports it.
- On Windows, a program without a terminal, such as a git filter, could draw over the screen.

## 0.2.0

The review: in a terminal, `pickygit` now opens a screen where you read and change the plan.

- The screen is laid out and keyed like lazygit: `[1] Status`, `[2] Files`, `[3] Plan`,
  `[4] Commits`, and a main view with each commit's note and patch.
- You can mark a commit reviewed with `x`, move hunks or lines, squash, reorder, reword, leave
  changes out and comment. `z` undoes and `Z` redoes.
- Every edit is saved at once in `<git dir>/pickygit/`. Nothing is written to git: applying the
  plan comes in 0.3.0.
- Each commit has a draft title in the style of the repository's own commits, and a note with
  facts pickygit can prove.
- Files that change for one reason are grouped by their content.
- When stdin or stdout is not a terminal, or `TERM` is `dumb`, the plan is printed as one line of
  JSON, now schema 2, with titles, notes and problems. It exits with 1 when there are problems,
  and with 0 otherwise.
- Opening a Go change is faster than in 0.1.0: Kubernetes v1.20.0 to v1.30.0 without vendor
  (20,696 files) went from 52.6 to 29.9 s on Windows and from 27.3 to 17.9 s on Linux, both on
  GitHub's machines.
- Python, TypeScript and C++ changes open 11 to 20% slower than in 0.1.0: Django 5.0 to 5.1
  (1,140 files) went from 6.9 to 8.0 s on Windows and from 3.5 to 3.9 s on Linux.
- The release archives now carry the notice for FTXUI, which draws the screen.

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
