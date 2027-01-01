import json
import os
import shutil
import signal
import subprocess
import sys
from pathlib import Path

from terminal import Terminal, same, waited

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import corpus

BASE, TIP = "602ee7762c7fe2e1152a64ab963fdd38f190c0a7", "92a154668f305fb7b1ad1e18b5e50339faa931b6"
PICKYGIT, PROBE, CACHE, WORK = (Path(word).resolve() for word in sys.argv[1:5])
CONFIG = WORK / "config"
ENV = {key: value for key, value in os.environ.items() if key not in ("COLORTERM", "NO_COLOR", "TERM_PROGRAM")}
ENV |= {"TERM": "xterm-256color", "XDG_CONFIG_HOME": str(CONFIG), "APPDATA": str(CONFIG), "GIT_CONFIG_NOSYSTEM": "1",
        "MallocNanoZone": "0"}

CTRL_BREAK = "\x1b[3;70;3;1;8;1_\x1b[3;70;3;0;8;1_"
KEYS = {"SIGINT": "\x03"} | ({"SIGBREAK": CTRL_BREAK} if os.name == "nt" else {"SIGQUIT": "\x1c"})
ENDED_BY = {name: 0xC000013A if os.name == "nt" else -getattr(signal, name) for name in KEYS}
COLOURS = {
    "hono → ": "       ",
    "nothing written": "mmmmmmm mmmmmmm",
    " package.json ": " bbbbbbbbbbbb ",
    "#1   chore": "##########",
    "@@ -351": "cc cccc",
    "M handler.ts": "y           ",
    '-    "vite-plus": "1.0.0"': "r    rrrrrrrrrrrr rrrRrrr",
    '+    "vite-plus": "1.12.0"': "g    gggggggggggg gggGGggg",
}


def change(name, tip=TIP):
    folder = WORK / name / "hono"
    folder.parent.mkdir(parents=True, exist_ok=True)
    corpus.checked_out(CACHE / "hono.git", folder, BASE, tip)
    return folder


def piped(folder):
    ran = subprocess.run([PICKYGIT], cwd=folder, env=ENV, stdin=subprocess.DEVNULL, capture_output=True,
                         encoding="utf-8")
    same("stderr of a piped run", ran.stderr, "")
    return ran.stdout


def saved(folder):
    return json.loads((folder / ".git/pickygit/plan.json").read_text(encoding="utf-8"))


def opened(folder, **how):
    terminal = Terminal([PICKYGIT], folder, ENV | how.pop("env", {}), **how)
    terminal.shows("nothing written; apply is in 0.3.0", "All: ?")
    same("the mouse is left to the terminal", terminal.mouse(), [])
    return terminal


def closed(terminal, keys="q", left="ready"):
    terminal.send(keys)
    same("exit code", terminal.ended(), 0)
    same("the screen after it closed", terminal.screen.text().strip(), left)


def session():
    folder = change("session")
    piped(folder)
    want = saved(folder)
    terminal = opened(folder)
    same("the colours", {text: terminal.screen.look_of(text) for text in COLOURS}, COLOURS)
    terminal.send("x")
    terminal.shows("planned · 1 reviewed")
    terminal.send("\r")
    terminal.shows("hunk 1 of")
    terminal.send(" ")
    terminal.shows("1 hunk selected")
    terminal.send("\x10")
    terminal.shows("Patch options")
    terminal.send("\r")
    terminal.shows("Moved 1 hunk to")
    terminal.send("z")
    terminal.shows("undone")
    closed(terminal, "qx")
    want["version"] += 3
    want["commits"][0]["reviewed"] = True
    same("plan.json", saved(folder), want)
    same("the hint counts", (CONFIG / "pickygit/hints").read_text(), "ctrl+p 1\nenter 1\nq 1\nspace 1\nx 1\nz 1\n")



def keys():
    folder = change("keys")
    (CONFIG / "pickygit").mkdir(parents=True, exist_ok=True)
    (CONFIG / "pickygit/hints").write_text("x 2\n")
    terminal = opened(folder)
    terminal.shows("Reviewed: x", "│hono → ", "│602ee776 chore(adapters): release", "1 of 300")
    steps = (("\x0b", "#1 moved up to #2"), ("\n", "#2 moved down to #1"), ("\x1b[A", "─Note #2─"),
             ("\x1b[B", "─Note #1─"), ("\r", "hunk 1 of"), ("\x17", "whitespace changes hidden"),
             ("}", '"@types/jsdom": "^21.1.7"'), ("\x1b", "Hunk in the wrong place"), ("\x13", "─Show─"),
             ("\x1b", "Hunk in the wrong place"), ("/", "─Search"), ("fiz", "fiz"), ("\x7fx\r", "match 1 of"),
             ("\t", "Go to the plan: 3"))
    for sent, shown in steps:
        terminal.lacks(shown)
        terminal.send(sent)
        terminal.shows(shown)
    closed(terminal)
    terminal = opened(folder)
    terminal.send("c")
    terminal.shows("─Comment on #1─")
    terminal.send("one \x01")
    if os.name != "nt":
        terminal.pty.write(b"\xed\xb0\x80")
    terminal.send("two \U0001f600\r")
    terminal.shows("commented on #1")
    closed(terminal)
    same("the comment", [comment["text"] for comment in saved(folder)["commits"][0]["comments"]], ["one two \U0001f600"])


def disk():
    folder = change("disk")
    terminal = opened(folder)
    before = saved(folder)
    plan = folder / ".git/pickygit/plan.json"
    plan.unlink()
    plan.mkdir()
    terminal.send("x")
    terminal.shows("cannot write .git/pickygit/plan.json: ", "planned · 0 reviewed")
    plan.rmdir()
    terminal.send("x")
    terminal.shows("planned · 1 reviewed")
    closed(terminal, "\x03")
    same("the plan's version", saved(folder)["version"], before["version"] + 1)
    terminal = opened(folder)
    objects = folder / ".git/objects/info/alternates"
    kept = objects.rename(objects.with_name("kept"))
    terminal.send("\r}")
    terminal.shows("git cat-file failed: ")
    kept.rename(objects)
    terminal.lacks('"@types/jsdom": "^21.1.7"')
    terminal.send("}")
    terminal.shows('"@types/jsdom": "^21.1.7"', "4 lines of context")
    closed(terminal)



def slowed(folder):
    marks = [folder.with_name(mark) for mark in ("started", "go", "done")]
    for mark in marks:
        mark.unlink(missing_ok=True)
    words = [Path(sys.executable), Path(__file__).with_name("slow.py"), *marks]
    corpus.git(folder, "config", "filter.slow.clean", " ".join(f'"{word.as_posix()}"' for word in words))
    (folder / ".git/info/attributes").write_text("package.json filter=slow\n")
    return marks


def stops(name, stop, code, lives):
    folder = change(name)
    started, go, done = slowed(folder)
    first = Terminal([PICKYGIT], folder, ENV, stay=done if lives else go)
    waited("git to run its filter", started.exists)
    second = Terminal([PICKYGIT], folder, ENV)
    same("a second pickygit's exit code", second.ended(), 2)
    same("what it says", second.screen.text().strip(),
         "ready\npickygit: cannot write .git/pickygit/plan.lock: another pickygit is writing; try again when it's done")
    stop(first)
    first.exited()
    corpus.git(folder, "config", "--unset", "filter.slow.clean")
    third = opened(folder)
    same("the filter's end", done.exists(), False)
    go.touch()
    same("the exit code", first.ended(), code)
    if lives:
        same("the git it left behind went on", done.exists(), True)
    third.send("x")
    third.shows("planned · 1 reviewed")
    closed(third)
    same("reviewed", saved(folder)["commits"][0]["reviewed"], True)


def killed():
    code, kill = (signal.SIGTERM, signal.SIGTERM) if os.name == "nt" else (-signal.SIGKILL, signal.SIGKILL)
    stops("killed", lambda terminal: os.kill(terminal.running(), kill), code, True)


def interrupted():
    stops("interrupted", lambda terminal: terminal.send("\x03"), ENDED_BY["SIGINT"], False)


def overtaken():
    folder = change("overtaken")
    first, second = opened(folder), opened(folder)
    second.send("x")
    second.shows("planned · 1 reviewed")
    closed(second)
    corpus.git(folder, "-c", "user.name=Pickygit", "-c", "user.email=pickygit@example.com", "-c",
               "commit.gpgsign=false", "commit", "-q", "--allow-empty", "-m", "fix: outside")
    first.send("x")
    first.shows("the plan changed in another pickygit", "fix: outside", "planned · 0 reviewed")
    closed(first)


def editing(folder, act, keys):
    words = [Path(sys.executable), Path(__file__).with_name("editor.py"), folder.with_name("editor.json")]
    terminal = opened(folder, env={"GIT_EDITOR": " ".join(f'"{word.as_posix()}"' for word in words) + f" {act}"})
    if keys == "e":
        terminal.send("\r")
        terminal.shows("hunk 1 of")
    terminal.send(keys)
    return terminal


def edits(folder, act, keys, *shown):
    terminal = editing(folder, act, keys)
    left = "ready"
    if act == "append" or act in KEYS:
        terminal.says("editor asks")
        left += "\neditor asks"
    if act in KEYS:
        terminal.send(KEYS[act])
        terminal.says("editor goes on")
        left += "\n" + ("" if os.name == "nt" else {"SIGINT": "^C", "SIGQUIT": "^\\"}[act]) + "editor goes on"
    if act == "append" or act in KEYS:
        terminal.send("a new line\r")
        left += "\na new line"
    if act == "replace":
        terminal.shows("3 problems")
        terminal.send("2")
    terminal.shows(*shown)
    closed(terminal, left=left)
    seen = json.loads(folder.with_name("editor.json").read_text(encoding="utf-8"))
    same("the editor's input and output are the terminal", seen["terminal"], [True, True])
    return seen["text"]


def messages():
    folder = change("messages")
    terminal = editing(folder, "append", "kR")
    terminal.says("editor asks")
    plan = folder / ".git/pickygit/plan.json"
    kept = plan.rename(folder.with_name("plan.json"))
    plan.mkdir()
    terminal.send("a new line\r")
    terminal.shows("cannot write .git/pickygit/plan.json: ")
    plan.rmdir()
    kept.rename(plan)
    closed(terminal, left="ready\neditor asks\na new line")
    terminal = editing(folder, "append", "kR")
    terminal.says("editor asks")
    started, *_ = slowed(folder)
    terminal.send("a new line\r")
    terminal.shows("#2 reworded · undo: z")
    same("a reword reads the change again", started.exists(), False)
    corpus.git(folder, "config", "--unset", "filter.slow.clean")
    terminal.send("z")
    terminal.shows("undone")
    closed(terminal, left="ready\neditor asks\na new line")
    title = json.loads(piped(folder))["commits"][1]["title"]
    edits(folder, "latin", "kR", "the message is not UTF-8")
    edits(folder, "empty", "kR", "\ntitle unchanged\n")
    same("the log", (folder / ".git/pickygit/ops.jsonl").read_text().count("\n"), 3)
    offered = edits(folder, "title", "kR", "fix: only a title")
    same("the first message offered", offered, title + "\n")
    same("the body", saved(folder)["commits"][1].get("body"), None)
    offered = edits(folder, "reword", "kR", "fix: a new title")
    same("the second message offered", offered, "fix: only a title\n")
    offered = edits(folder, "keep", "kR", "\ntitle unchanged\n")
    same("the third message offered", offered, "fix: a new title\n\nwhy it changed\nand how\n")
    for act, said in (("SIGINT", "fix: kept after an interrupt"), ("SIGQUIT", "fix: kept after a quit")):
        if act in KEYS:
            edits(folder, act, "kR", said)
    edits(folder, "empty", "kR", "#2 reworded · undo: z")
    same("the title", json.loads(piped(folder))["commits"][1]["title"], title)


def finished():
    folder = change("finished")
    piped(folder)
    me = ("-c", "user.name=Pickygit", "-c", "user.email=pickygit@example.com")
    staged = corpus.git(folder, "write-tree").strip()
    tip = corpus.git(folder, *me, "commit-tree", "-p", "HEAD", "-m", "all", saved(folder)["tree"]).strip()
    with open(folder / ".git/pickygit/ops.jsonl", "a", newline="\n") as log:
        log.write(json.dumps({"who": "user", "edit": "apply", "tip": tip, "index": staged}) + "\n")
    corpus.git(folder, "update-ref", "--no-deref", "HEAD", tip)
    terminal = opened(folder)
    terminal.shows("finished an apply that was broken off; your files are untouched")
    closed(terminal)
    terminal = opened(folder)
    terminal.lacks("finished an apply")
    closed(terminal)


def editor():
    folder = change("editor")
    edits(folder, "reword", "R", "fix: a new title")
    edits(folder, "append", "e", "1 problem", "fix: a new title")
    plan = saved(folder)
    same("the plan carried over", [plan["commits"][0]["title"], len(plan["unplaced"])], ["fix: a new title", 1])
    edits(folder, "replace", "e", '+    "vitest": "5.1.3"')
    edits(folder, "fail", "e", "the editor ended with exit 3")


def bug():
    terminal = Terminal([PROBE], WORK, ENV, width=400)
    terminal.shows("nothing written; apply is in 0.3.0")
    terminal.send("q")
    same("exit code", terminal.ended(), 4)
    rows = terminal.screen.text().split("\n")
    same("the first row", rows[0], "ready")
    line = json.loads("".join(rows[1:]))
    same("the failed assert", [line["error"], line["expr"], Path(line["file"]).name],
         ["bug", "state.plan.size() == 1", "review_probe.cpp"])


def given_back():
    folder = change("given_back")
    for name, key in KEYS.items():
        terminal = editing(folder, "append", "e")
        terminal.says("editor asks")
        started, *_ = slowed(folder)
        terminal.send("a new line\r")
        waited("git to run its filter", started.exists)
        terminal.send(key)
        same("exit code", terminal.ended(), ENDED_BY[name])
        corpus.git(folder, "config", "--unset", "filter.slow.clean")


def crashed():
    terminal = Terminal([PROBE], WORK, ENV)
    terminal.shows("nothing written; apply is in 0.3.0")
    terminal.send("z")
    same("exit code", terminal.ended(), 3 if os.name == "nt" else -signal.SIGABRT)
    same("the screen after it closed", terminal.screen.text().strip(), "ready")


def stopped():
    terminal = opened(change("stopped", BASE))
    if os.name == "nt":
        terminal.send(CTRL_BREAK)
    else:
        os.kill(terminal.running(), signal.SIGTERM)
    same("exit code", terminal.ended(), 3 if os.name == "nt" else -signal.SIGTERM)
    same("the screen after it closed", terminal.screen.text().strip(), "ready")


def plain():
    folder = change("plain", BASE)
    want = piped(folder).strip()
    for name, how in (("dumb", {"env": ENV | {"TERM": "dumb"}}), ("no input", {"stdin": "nothing"})):
        terminal = Terminal([PICKYGIT], folder, **({"env": ENV} | how))
        same(f"{name}: exit code", terminal.ended(), 0)
        same(f"{name}: the terminal", terminal.screen.text().replace("\n", ""), "ready" + want)
        same(f"{name}: the alternate screen", 1049 in terminal.screen.modes, False)
    terminal = Terminal([PICKYGIT], folder, ENV, stdout="file")
    same("no output: exit code", terminal.ended(), 0)
    same("no output: the terminal", terminal.screen.text().strip(), "ready")
    same("no output: the file", terminal.out.read_text(encoding="utf-8").strip(), want)
    terminal = Terminal([PICKYGIT], WORK, ENV | {"GIT_CEILING_DIRECTORIES": str(WORK.parent)})
    same("outside a repo: exit code", terminal.ended(), 2)
    same("outside a repo: the terminal", " ".join(terminal.screen.text().split()),
         "ready pickygit: not inside a git repository")
    same("outside a repo: the alternate screen", 1049 in terminal.screen.modes, False)
    terminal = opened(folder)
    terminal.shows("no uncommitted changes", "hono → detached HEAD")
    closed(terminal)


def resized():
    terminal = opened(change("resized", BASE))
    terminal.resize(50, 12)
    terminal.shows("make the window bigger")
    terminal.resize(160, 45)
    terminal.shows("no uncommitted changes")
    terminal.until(lambda: terminal.screen.text().split("\n")[-1], "its last row")
    closed(terminal)


CASES = {
    "session": [session, keys],
    "saves": [disk, overtaken],
    "lock": [killed, interrupted],
    "messages": [messages, finished],
    "editor": [editor],
    "ends": [bug, resized, given_back, crashed, stopped],
    "plain": [plain],
}
shutil.rmtree(CONFIG, ignore_errors=True)
WORK.mkdir(parents=True, exist_ok=True)
for case in CASES[sys.argv[5]]:
    print(case.__name__, flush=True)
    case()
