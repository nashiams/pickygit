import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

from terminal import Terminal, same

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import corpus

BASE, TIP = "602ee7762c7fe2e1152a64ab963fdd38f190c0a7", "92a154668f305fb7b1ad1e18b5e50339faa931b6"
PICKYGIT, PROBE, CACHE, WORK = (Path(word).resolve() for word in sys.argv[1:5])
CONFIG = WORK / "config"
ENV = {key: value for key, value in os.environ.items() if key not in ("COLORTERM", "NO_COLOR", "TERM_PROGRAM")}
ENV |= {"TERM": "xterm-256color", "XDG_CONFIG_HOME": str(CONFIG), "APPDATA": str(CONFIG), "GIT_CONFIG_NOSYSTEM": "1",
        "MallocNanoZone": "0", "XDG_CACHE_HOME": str(WORK / "cache"), "LOCALAPPDATA": str(WORK / "cache")}


def change(name, tip=TIP):
    folder = WORK / name / "hono"
    folder.parent.mkdir(parents=True, exist_ok=True)
    corpus.checked_out(CACHE / "hono.git", folder, BASE, tip)
    return folder


def pair(name):
    folder = change(name, BASE)
    corpus.git(folder, "restore", "--source", TIP, "package.json", "src/jsx/utils.ts")
    piped(folder)
    files = [[hunk.split(":")[0] for hunk in commit["hunks"]] for commit in saved(folder)["commits"]]
    same("the plan", files, [["package.json"] * 2, ["src/jsx/utils.ts"] * 2])
    return folder


def piped(folder):
    ran = subprocess.run([PICKYGIT], cwd=folder, env=ENV, stdin=subprocess.DEVNULL, capture_output=True,
                         encoding="utf-8")
    same("stderr of a piped run", ran.stderr, "")
    return ran.stdout


def saved(folder):
    return json.loads((folder / ".git/pickygit/plan.json").read_text(encoding="utf-8"))


def state(folder):
    return [corpus.git(folder, *words) for words in
            (("for-each-ref",), ("symbolic-ref", "HEAD"), ("write-tree",), ("status", "--porcelain"), ("diff",))]


def edits_with(folder, act):
    words = [Path(sys.executable), Path(__file__).with_name("editor.py"), folder.with_name("editor.json")]
    return {"GIT_EDITOR": " ".join(f'"{word.as_posix()}"' for word in words) + f" {act}"}


def opened(folder, **how):
    terminal = Terminal([PICKYGIT], folder, ENV | how.pop("env", {}), **how)
    terminal.shows("─[1]-Status─", "All: ?")
    same("the mouse is left to the terminal", terminal.mouse(), [])
    return terminal


def closed(terminal, keys="q", left="ready"):
    terminal.send(keys)
    same("exit code", terminal.ended(), 0)
    same("the screen after it closed", terminal.screen.text().strip(), left)


def run(cases):
    shutil.rmtree(CONFIG, ignore_errors=True)
    WORK.mkdir(parents=True, exist_ok=True)
    for case in cases:
        print(case.__name__, flush=True)
        case()
