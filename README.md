# pickygit

pickygit is a terminal tool that splits a huge diff or a messy branch history into small, ordered
commits you can review one at a time. It is written in C++23 and runs the git you already have.

Run `pickygit` with no arguments in a git repository and it plans your uncommitted change. It
orders the changed files into commits by fixed rules, using the imports in TypeScript, C++, Rust,
Python and Go files, and groups files that change for one reason by their content. Each commit has
a draft title in the style of the repository's own commits, and a note with facts pickygit can
prove. Nothing is written to git: applying the plan comes in 0.3.0.

## Review

In a terminal, `pickygit` opens the review screen, laid out and keyed like lazygit. It has four
panels, `[1] Status`, `[2] Files`, `[3] Plan` and `[4] Commits`, and a main view with the planned
commit's note and patch. You can move hunks or lines, squash, reorder, reword, leave changes out
and comment. Every edit is saved at once in `<git dir>/pickygit/`, and `z` undoes it.

When your files change, your edits stay with the lines they belong to, and new lines wait in no
commit until you place them. Lines that go away take their edits with them. So use `git stash -u`
if you run `pickygit` while your work is stashed: it keeps the plan, a plain `git stash` may not.
A new commit starts a new plan, without your edits. To start over yourself, close `pickygit` and
delete `<git dir>/pickygit/`; your files stay as they are.

The main keys; `?` lists the others:

| Key | Does |
| --- | --- |
| `1`-`4`, `tab` | go to a panel |
| `j` `k`, arrows | move |
| `enter`, `esc` | go in; clear the selection or go back |
| `space` | select a hunk or line |
| `a` | switch between whole hunks and single lines |
| `ctrl+p` | move the hunks or lines to another commit, or leave them out |
| `x` | mark as reviewed and go to the next one to read, or unmark |
| `s`, `f` | squash into the commit below; `f` keeps the lower title |
| `ctrl+j` `ctrl+k` | move the commit down, up |
| `r`, `R` | reword here, or in your editor |
| `d` `d` | leave out; it stays on disk |
| `c` | comment |
| `e` | open the file at this line in your editor |
| `/` | search; `/` then `enter` finds the next match |
| `ctrl+s` | filter the plan: unreviewed, flagged, changes existing code |
| `ctrl+w` | hide whitespace changes |
| `z` `Z` | undo, redo |
| `?` | list and run what works here |
| `q`, `ctrl+c` | quit |

When stdin or stdout is not a terminal, or `TERM` is `dumb`, `pickygit` prints the plan as one line of JSON, schema 2,
with the titles, notes and problems. It exits with 1 when there are problems, such as a commit
that imports something a later commit brings, and with 0 otherwise.

## Build and check

You need a C++23 compiler, CMake 3.29 or newer, Ninja, clang-format 21, clang-tidy 21, Python 3,
and [vcpkg](https://github.com/microsoft/vcpkg) with `VCPKG_ROOT` pointing at it. On Windows, run
from a Developer PowerShell for Visual Studio.

```sh
cmake --workflow --preset check
build/check/pickygit --version
```

The first command configures, builds and runs the quick tests. Every build also runs the lint and
clang-tidy, and the quick tests run under AddressSanitizer and UndefinedBehaviorSanitizer. Set
`CTEST_PARALLEL_LEVEL=4` to run the quick tests four at a time.
`cmake --workflow --preset heavy` makes a release build and runs, without sanitizers, the slow tests,
the ones with very large inputs, and the tests of the mutation gate in `tools/gate`.

The tests plan real changes from the repositories in `tests/corpus/repos.tsv`, each fetched once at
its pinned commit into `~/.cache/pickygit-corpus`. For each change in `tests/corpus/changes.tsv`
the printed plan and the saved plan must match their approved files in `tests/corpus/approved/`,
and how closely the plan's commits group the changed lines the way the authors' own commits did
must not fall below the repository's row in `tests/corpus/scores.tsv`, nor below the score of one
commit per file unless that row gives the reason. `python tools/corpus.py pick <folder>` picks the
changes again from the repositories fetched into that folder and writes `tests/corpus/changes.tsv`.

## Download

Each release has archives for Windows x64, Linux x64 and macOS on Apple silicon. The Windows build
needs no runtime installed, the Linux build needs glibc 2.39 or newer, and the macOS build needs
macOS 14 or newer. Every system needs git 2.36 or newer.

## License

MIT, see [LICENSE](LICENSE).
