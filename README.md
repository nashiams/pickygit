# pickygit

pickygit is a terminal tool that splits a huge diff into small, ordered commits. You review them one
at a time, change what you don't like, and pickygit writes them to your branch. It is written in
C++23 and runs the git you already have.

Run `pickygit` with no arguments in a git repository and it plans your uncommitted change. It
orders the changed files into commits by fixed rules: a file that uses a new name comes after the
file that brings it, in any language. Files that change for one reason are grouped by their content,
and a file that clearly changes for two reasons is cut into two commits. Each commit has a draft
title in the style of the repository's own commits, and a note that says how much it changes and
which commits it needs. Your branches get no commit until you apply the plan.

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
| `m` | apply: write the planned commits |
| `?` | list and run what works here |
| `q`, `ctrl+c` | quit |

When stdin or stdout is not a terminal, or `TERM` is `dumb`, `pickygit` prints the plan as one line of JSON, schema 2,
with the titles, notes and problems. It exits with 1 when there are problems, such as a commit
that uses a name a later commit brings, and with 0 otherwise.

### What a plan can't tell

The plan is a proposal made from the text of your change, so read it before you apply it.

- A draft title says what changed and where, not why. Press `r` to write the reason yourself.
- In a large change, a commit may use something that a later commit brings. `[1] Status` counts the
  waits that the plan gave up, and a build command in `pickygit.check` builds every commit before
  any is written.
- A file that changed for two reasons stays whole when the two parts share words or a section. Move
  lines between commits yourself then.
- A cut can separate two places that only a very common word ties together, such as a function's new
  parameter and the line that calls it, when the function's name stands all over the file. The plan
  can't see that, so nothing counts it. The same build command finds it.
- A test whose path doesn't say so, such as a fuzz file beside the code, counts as code.

## Apply

`m` on the review screen opens the apply popup. Once it is ready, `enter` there writes the planned
commits. In a terminal, `pickygit apply` opens the review screen with that popup already open.
Anywhere else it is a dry run, for scripts and agents: it says what an apply would do and never
applies.

A dry run gives every title to the repository's `commit-msg` hook, builds the tree of every commit
and checks that the last one is the same as your files. If you set a build command with
`git config pickygit.check "<command>"`, it also runs that on every commit, in a folder outside the
repository, where submodules are empty. Your files, branches, staged changes and plan stay as they
are. git stores temporary commits for this, which belong to no branch and go away with git's own
cleanup. The answer is one line of JSON, shown here over several lines:

```json
{
  "schema": 2,
  "dry_run": true,
  "writes": 3,
  "tree_matches": true,
  "problems": [
    {"n": 1, "kind": "hook", "lines": ["the title needs a scope"], "log": "/work/app/.git/pickygit/apply/logs/title-1.log"},
    {"n": 2, "kind": "build", "lines": ["src/cart.ts:12: error"], "log": "/work/app/.git/pickygit/apply/logs/build-2.log"}
  ],
  "warnings": [],
  "check": {"cmd": "npm run build", "passed": 2, "failed": 1},
  "next": "a person applies it from the terminal UI"
}
```

- `writes` is the number of planned commits.
- `check` counts the commits that build and the ones that don't. It is `null` without a command.
- `tree_matches` is `true` once the last commit has proved to be the same as your files. When the
  plan itself has problems (`order`, `left_out`, `unplaced` or `no_commits`), nothing is run:
  `tree_matches` and `check` are `null`.
- `problems` is empty when an apply would succeed. `n` is the number of the commit:

| `kind` | Means | Also has |
| --- | --- | --- |
| `order` | the commit uses a name a later commit brings | `needs`, that commit's number |
| `left_out` | the commit needs a change that is left out | `hunk` |
| `unplaced` | a change is in no commit; there is no `n` | `hunk` |
| `no_commits` | there is nothing to write; there is no `n` | |
| `hook` | the hook turned the title down, or left the message empty | `lines`, `log` |
| `build` | the build command failed | `lines`, `log` |

- `warnings` lists the waits that the plan gave up in a loop of more than 16 files, with the same
  fields as `order`. They don't change the exit code.

`lines` are the last lines the program printed, at most five. If it printed nothing, they say how it
ended, such as `exit 3`. `log` is the file with everything it printed, which stays until the next
apply or dry run.

| Exit code | Means |
| --- | --- |
| 0 | an apply would succeed |
| 1 | there are problems, and the JSON lists them |
| 2 | wrong use, a repository pickygit can't work in, another pickygit is preparing an apply, or git refuses to commit, for example without a user name and email |
| 3 | the repository or the plan changed during the dry run; run it again |
| 4 | the planned commits don't add up to your files, which is a bug in pickygit |

With 2, 3 and 4 there is no JSON, and stderr says why. A run that is ended by ctrl+c or a signal
ends by that signal and prints nothing.

The folder for the builds stays in your cache folder for the next run, and `git worktree list` shows
it as another entry. The cache folder is `$XDG_CACHE_HOME/pickygit`, or `~/.cache/pickygit` if that
isn't set, and `%LOCALAPPDATA%\pickygit` on Windows. A commit whose files have already passed the
same command isn't built again, even if something outside the repository has changed. To build every
commit again, delete `<git dir>/pickygit/checks`.

Hooks and builds can't ask you anything, and pickygit sets no time limit. On Windows a program that
opens the console itself (`CON`) waits for an answer nobody can give, and the dry run waits with
it. End `pickygit` then: the hook or build ends with it.

### Undo an apply

An apply keeps the commit you were on before as `refs/pickygit/backup/<n>`, with a new number each
time. The screen names it: `23 commits written · before: refs/pickygit/backup/1`. Later you can list
them, the newest first:

```sh
git for-each-ref --sort=-version:refname refs/pickygit/backup
```

Then, on the branch you applied on, go back to the one you want, usually the first in the list:

```sh
git reset refs/pickygit/backup/<n>
```

Your files stay as they are. Their changes are uncommitted again and nothing is staged. This works
on a branch and on a detached HEAD. Commits you made after the apply are taken back too. The first
commits of a repository have no backup, because there was no commit before them.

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

### When planning rules disagree

Each planning rule reads only the changed files and says what it wants: these files belong together,
or this file waits for that one. No rule sees another's answer. `src/core/plan` and `src/core/order`
settle them in this order:

1. Files that belong together stay in one commit: by path, asset folder or content, and a test with
   the one changed file that has its name. A test that only moved or changed its mode goes with the
   changed file its text names best.
2. A file waits for the files whose new names it uses, and a file that loses a name waits for the
   files that stop using it. If such waits close a loop, the loop becomes one commit.
   In a loop of more than 16 files, the waits that name a file least clearly are given up first.

A file is a test when a word of its path is `test` or `tests`. If fewer than three files say so, the
word is learned from the repository: `spec`, when `spec/` holds three names such as `cart_spec` and
there is a file for each `cart`.

Names come from the text, so the rule is the same in every language. A file waits for another when a
word on its changed lines is new in the other file, and its text names that file. It also waits for
a new file that its changed lines name. A path such as `../lib/date` or `lib::date` names a file most
clearly, then the file's name without its ending, then the name of a folder it lies in. Only the
files named most clearly count, and a file named in turn just as clearly only if both are named by a
path. Four kinds of names tie nothing: a word of fewer than three letters, a word that more than one
in sixteen sampled files of the old tree hold, a word that more than 256 changed files gain, and a
name that more than 32 changed files go by. When a file's changed lines come to more than 1 MiB,
nothing on them is compared, not even a path, and the file is never cut. Only its own path counts:
files that name it come after it when it is new, and before it when it is deleted.

A migration that stays waits for nothing. Among the commits that could come next, migrations go last,
by file name. Then the folder of the commit before, the number of files that depend on it, new files
before edits, and the path decide.

Last, a file can be cut. A part of its change gets a commit of its own, right after the file's
commit, when nothing ties that part to the rest. The rule reads only words and indentation, so it is
the same in every language. A section is a line with the deeper-indented lines under it. Two changed
places stay together when one section holds both, when they carry the same edit, when their changed
lines share a word, or when a changed word of one stands in the other's section. A part that shares
a word or an edit with another file of its commit stays in that commit; if no part does, the first
one stays. Three kinds of words tie nothing here: a word of one letter, a word that more than half of
the sampled files hold, and a word that stands on more than a tenth of the old file's lines and on
more than three. A longer word that is new to the file always ties.

The file stays whole when it isn't clear: when a part changes nothing inside a section, only a
section's first line, or only space, case or punctuation. It also stays whole when more than six
parts would leave it, or when it changed in more than 64 places. A wait holds files together too:
when one file of a commit waits for another, no file of that commit is cut. When a plan can't keep a
wait, no file is cut from the commit of the file that waits up to the commit of the file it waits
for. So a cut never adds a problem to a plan. After this step only you or your agent move lines
between commits.

### Calls of git that can run a hook

They write their errors to a file, not to a pipe. A program that a hook leaves running can hold a
pipe open, and on Windows a hook's shell can't write to the socket that stands in for the pipe.

## Download

Each release has archives for Windows x64, Linux x64 and macOS on Apple silicon. The Windows build
needs no runtime installed, the Linux build needs glibc 2.39 or newer, and the macOS build needs
macOS 14 or newer. Every system needs git 2.36 or newer.

## License

MIT, see [LICENSE](LICENSE).
