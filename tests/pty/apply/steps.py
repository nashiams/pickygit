import json
import os
import shlex
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from hono import BASE, ENV, PROBE, TIP, WORK, change, corpus, opened, piped, run
from terminal import Terminal, same, waited


def begun(name, tip=TIP):
    folder = change(name, tip)
    corpus.git(folder, "checkout", "-q", "-B", "work")
    for key, value in (("user.name", "Pickygit"), ("user.email", "pickygit@example.com"), ("commit.gpgsign", "false"),
                       ("pickygit.check", "true")):
        corpus.git(folder, "config", key, value)
    return folder


def small(name):
    folder = begun(name, BASE)
    for path in ("package.json", "README.md", "src/hono.ts"):
        with (folder / path).open("a", encoding="utf-8", newline="\n") as file:
            file.write("\n")
    return folder


def planned(folder):
    return [commit["title"] for commit in json.loads(piped(folder))["commits"]]


def script(path, *lines):
    path.parent.mkdir(exist_ok=True)
    path.write_text("\n".join(("#!/bin/sh", *lines, "")), encoding="utf-8", newline="\n")
    path.chmod(0o755)


def hooked(folder, *lines):
    script(folder / ".git/hooks/commit-msg", *lines)


def state(folder):
    return [corpus.git(folder, *words) for words in
            (("for-each-ref",), ("symbolic-ref", "HEAD"), ("write-tree",), ("status", "--porcelain"))]


def asked(terminal, titles):
    terminal.send("m")
    terminal.shows("─Apply plan─", f"Writes {len(titles)} commits on work")


def stays(terminal, text):
    terminal.shows(text)
    time.sleep(0.5)
    terminal.shows(text)


HOLD = ("import pathlib, sys, time; step = pathlib.Path(sys.argv[1]); step.touch(); "
        "[time.sleep(0.05) for _ in iter(step.with_suffix('.go').exists, True)]")


def unheard():
    for step in ("problem", "ready", "written"):
        (WORK / step).unlink(missing_ok=True)
        (WORK / f"{step}.go").unlink(missing_ok=True)

    def during(step, keys):
        waited(step, (WORK / step).exists)
        terminal.send(keys)
        time.sleep(1)
        (WORK / f"{step}.go").touch()

    terminal = Terminal([PROBE, sys.executable, "-c", HOLD], WORK, ENV)
    terminal.shows("nothing written yet · apply: m")
    terminal.send("m")
    terminal.shows("checking the titles: 1 of 2")
    said = len(terminal.screen.said)
    waited("the turns that change nothing", (WORK / "problem").exists)
    same("less than ten screens are drawn in them", len(terminal.screen.said) - said < 10 * 124 * 36, True)
    during("problem", "\r")
    stays(terminal, "✗ #1 the title")
    terminal.send("\x1b")
    terminal.shows("nothing was written")
    terminal.send("m")
    during("ready", "\r")
    terminal.lacks("not ready yet")
    stays(terminal, "Apply 2 commits")
    terminal.send("\r\x1b")
    terminal.shows("writing 2 commits…")
    during("written", "\r" + "j" * 300 + "\x1b")
    stays(terminal, "2 commits written · before: refs/a/1")
    terminal.send("j")
    terminal.lacks("2 commits written")
    terminal.send("q")
    same("exit code", terminal.ended(), 0)


def written(folder, terminal, titles, asks=()):
    terminal.shows(f"build and tests pass on {len(titles)} of {len(titles)} commits")
    terminal.send("\r")
    if asks:
        terminal.shows(asks[0])
        terminal.send(asks[1] + "\r")
    terminal.shows(f"{len(titles)} commits written · before: refs/pickygit/backup/1", "no uncommitted changes",
                   "nothing to apply", "no commits to create")
    terminal.lacks("nothing written yet")
    for line in corpus.git(folder, "log", "-3", "--format=%h %s", "work").splitlines():
        terminal.shows(line[:24])
    same("how often the screen was left", terminal.screen.left, 1 if asks else 0)
    terminal.send("q")
    same("exit code", terminal.ended(), 0)
    same("the screen after it closed", terminal.screen.text().split(), ["ready", *asks[:1]])
    same("the commit before", corpus.git(folder, "rev-parse", "refs/pickygit/backup/1").strip(), BASE)
    same("the titles", corpus.git(folder, "log", "--reverse", "--format=%s", BASE + "..work").splitlines(), titles)
    same("what is left", corpus.git(folder, "status", "--porcelain"), "")


def applied():
    folder = begun("applied")
    titles = planned(folder)
    terminal = opened(folder)
    asked(terminal, titles)
    written(folder, terminal, titles)
    if os.name != "nt":
        same("the stage between titles and builds", "putting the commits together" in terminal.screen.said, True)
    same("the last commit", corpus.git(folder, "diff", "--stat", TIP, "work"), "")


def signed():
    folder = small("signed")
    gpg, asked_once = folder.with_name("gpg"), folder.with_name("asked")
    asked_once.unlink(missing_ok=True)
    script(gpg, "cat > /dev/null", f'if [ ! -e "{asked_once}" ]; then', "  stty -echo < /dev/tty",
           "  printf 'passphrase: ' > /dev/tty", "  read -r words < /dev/tty",
           f'  [ "$words" = open ] && touch "{asked_once}" || exit 1', "fi", "echo 'a signature'",
           "echo '[GNUPG:] SIG_CREATED ' >&2")
    for key, value in (("commit.gpgsign", "true"), ("gpg.program", str(gpg)), ("user.signingkey", "pickygit")):
        corpus.git(folder, "config", key, value)
    titles = planned(folder)
    terminal = opened(folder)
    asked(terminal, titles)
    written(folder, terminal, titles, ("passphrase:", "open"))
    for commit in corpus.git(folder, "rev-list", BASE + "..work").split():
        same("a signature", "gpgsig a signature\n" in corpus.git(folder, "cat-file", "commit", commit), True)


def refused():
    folder = small("refused")
    titles = planned(folder)
    hooked(folder, f'if grep -qF {shlex.quote(titles[0])} "$1"; then echo "say why"; exit 1; fi')
    corpus.git(folder, "config", "pickygit.check", "echo no such name && false")
    before = state(folder)
    terminal = opened(folder)
    terminal.send("m")
    terminal.shows("Nothing can be written.", "✗ #1 the commit-msg hook refuses the title", "say why",
                   f"✗ #{len(titles)} the build fails", "no such name", "│   all of it: ")
    problems = 1 + len(titles)
    rows = 3 * problems + 4
    terminal.shows(f"─{rows} of {rows}─╯")
    terminal.send("\r")
    terminal.shows("nothing was written")
    same("the repo", state(folder), before)
    hooked(folder, "exit 0")
    corpus.git(folder, "config", "pickygit.check", "true")
    asked(terminal, titles)
    written(folder, terminal, titles)


def outdated():
    folder = small("outdated")
    titles = planned(folder)
    terminal = opened(folder)
    asked(terminal, titles)
    terminal.shows(f"build and tests pass on {len(titles)} of {len(titles)} commits")
    with (folder / "README.md").open("a", encoding="utf-8", newline="\n") as file:
        file.write("more\n")
    before = state(folder)
    terminal.send("\r\r")
    stays(terminal, "the repo changed since the plan; run pickygit again")
    same("the repo", state(folder), before)
    terminal.send("q")
    same("exit code", terminal.ended(), 0)


def slowed(folder, moment):
    marks = [folder.with_name(mark) for mark in ("started", "go", "done")]
    for mark in marks:
        mark.unlink(missing_ok=True)
    script = Path(__file__).resolve().parents[1] / "slow.py"
    words = " ".join(f'"{word.as_posix()}"' for word in (Path(sys.executable), script, *marks))
    if moment == "checking the titles":
        hooked(folder, f"{words} < /dev/null")
    elif moment == "building each commit":
        corpus.git(folder, "config", "pickygit.check", f"{words} < /dev/null")
    else:
        corpus.git(folder, "config", "filter.slow.smudge", words)
        (folder / ".git/info/attributes").write_text("package.json filter=slow\n")
    return marks


def stopped():
    for name, moment in (("title", "checking the titles"), ("build", "building each commit"),
                         ("move", "moving the build folder")):
        print(moment, flush=True)
        folder = small(name)
        titles = planned(folder)
        started, go, done = slowed(folder, moment)
        before = state(folder)
        terminal = opened(folder)
        for key in ("\x1b", "\x03"):
            asked(terminal, titles)
            waited(moment, started.exists)
            terminal.shows("checking the titles: 0 of" if name == "title" else "building each commit: 0 of")
            terminal.send(key)
            if key == "\x1b":
                terminal.shows("nothing was written")
                terminal.lacks("─Apply plan─")
            else:
                same("exit code", terminal.ended(), 0)
            go.touch()
            time.sleep(0.3)
            same("what ran went on", done.exists(), False)
            same("the repo", state(folder), before)
            go.unlink()
            started.unlink()
        go.touch()
        terminal = opened(folder)
        asked(terminal, titles)
        written(folder, terminal, titles)


def elsewhere():
    folder = small("elsewhere")
    titles = planned(folder)
    started, go, _ = slowed(folder, "building each commit")
    first = opened(folder)
    asked(first, titles)
    waited("the first build", started.exists)
    second = opened(folder)
    second.send("m")
    second.shows("another pickygit is preparing to apply; wait for it")
    second.lacks("─Apply plan─")
    first.send("\x1b")
    first.shows("nothing was written")
    go.touch()
    asked(second, titles)
    written(folder, second, titles)
    first.send("\x03")
    same("exit code", first.ended(), 0)


CASES = {"keys": [unheard], "writes": [applied, refused, outdated] + ([] if os.name == "nt" else [signed]),
         "stops": [stopped, elsewhere]}
run(CASES[sys.argv[5]])
