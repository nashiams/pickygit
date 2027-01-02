import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path.cwd()
sys.path[:0] = [str(ROOT / "tests/pty"), str(ROOT / "tools")]
import corpus
from terminal import Terminal

PICKYGIT, CACHE, WORK = (Path(word).resolve() for word in sys.argv[1:4])
BASE, TIP = "db3ddb5cf4", "c8289c1030"
WORKFLOW = ".github/workflows/test.yml:47"
ENV = {key: value for key, value in os.environ.items() if key not in ("COLORTERM", "NO_COLOR", "TERM_PROGRAM")}
ENV |= {"TERM": "xterm-256color", "XDG_CONFIG_HOME": str(WORK / "config"), "APPDATA": str(WORK / "config"),
        "GIT_CONFIG_NOSYSTEM": "1", "GIT_AUTHOR_NAME": "Pickygit", "GIT_AUTHOR_EMAIL": "pickygit@example.com",
        "GIT_COMMITTER_NAME": "Pickygit", "GIT_COMMITTER_EMAIL": "pickygit@example.com", "XDG_CACHE_HOME": str(WORK / "cache"), "LOCALAPPDATA": str(WORK / "cache")}


def change(name, called="cobra"):
    folder = WORK / name / called
    folder.parent.mkdir(parents=True, exist_ok=True)
    corpus.checked_out(CACHE / "cobra.git", folder, BASE, TIP)
    return folder


def start(folder, *words):
    return subprocess.Popen([PICKYGIT, *words], cwd=folder, env=ENV, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, encoding="utf-8", errors="backslashreplace")


def say(folder, *words, most=900):
    ran = start(folder, *words)
    out, err = ran.communicate(timeout=120)
    print("$ pickygit", *(json.dumps(word, ensure_ascii=False) if " " in word or not word else word for word in words))
    print(out if len(out) <= most else out[:most] + f"... {len(out)} bytes\n", end="")
    print(err, end="")
    print(f"[exit {ran.returncode}]\n", flush=True)
    return out


def session():
    print("=== the session\n")
    folder = change("session", "café and tea")
    say(folder, "show", most=4000)
    say(folder, "show", "3", most=3000)
    say(folder, "move", WORKFLOW, "--to", "2")
    say(folder, "msg", "4", "docs: on the wrong commit")
    say(folder, "show", most=300)
    say(folder, "msg", "1", "ci: move to golangci-lint 2", "The action and its settings file go together.")
    say(folder, "note", "1", "! The settings file changes format. Older linters can't read it.")
    say(folder, "move", ".golangci.yml:12/3-4", "--to", "2")
    say(folder, "undo")
    say(folder, "move", ".golangci.yml:12/3-4", "--to", "new")
    say(folder, "show", most=300)
    say(folder, "undo")
    say(folder, "show", "1", most=3000)
    say(folder, "show", most=4000)
    say(folder, "apply")


def mistakes():
    print("=== what an agent gets wrong\n")
    folder = change("mistakes")
    say(folder, "note", "1", "before a look")
    say(folder, "show", most=300)
    say(folder, "undo")
    say(folder, "move", "completions.go:376", "--to", "1")
    say(folder, "move", "completions.go:375\ncompletions.go:773", "--to", "1")
    say(folder, "show", "7")
    say(folder, "msg", "0", "fix: nowhere")
    say(folder, "msg", "4", "")
    say(folder, "msg", "4", "fix: two\nlines")
    say(folder, "msg", "4")
    say(folder, "--help")
    terminal = Terminal([PICKYGIT], folder, ENV)
    terminal.shows("─[1]-Status─", "All: ?")
    terminal.send("r")
    terminal.shows("─Reword #1─")
    terminal.send(" by hand\r")
    terminal.shows("#1 reworded")
    terminal.send("q")
    terminal.ended()
    say(folder, "undo")
    say(folder, "show", most=300)
    say(folder, "undo")
    say(folder, "msg", "1", "fix: over the person's title")
    say(folder, "move", WORKFLOW, "--to", "2")
    say(folder, "show", "1", most=3000)
    say(folder, "msg", "4", "fix: naïve „café“")
    (folder / "naïve.txt").write_text("one\n", encoding="utf-8")
    say(folder, "note", "1", "a file changed meanwhile")
    say(folder, "show", most=300)
    say(folder, "move", "naïve.txt:0", "--to", "1")
    say(folder, "show", "1", most=3000)


def together():
    print("=== two commands at the same time, 30 rounds\n")
    folder = change("together")
    say(folder, "show", most=300)
    tally = {}
    for turn in range(30):
        both = [start(folder, "note", "1", f"round {turn}"), start(folder, "msg", "2", f"fix: round {turn}")]
        said = [ran.communicate(timeout=120) for ran in both]
        for ran, (out, err) in zip(both, said):
            key = (ran.returncode, err.strip())
            tally[key] = tally.get(key, 0) + 1
    for key, times in tally.items():
        print(times, "times", key)
    steps = [json.loads(line) for line in (folder / ".git/pickygit/ops.jsonl").read_text(encoding="utf-8").splitlines()[1:]]
    done = sum(times for (code, _), times in tally.items() if code == 0)
    print("commands that said 0:", done, "steps in the log:", len(steps), "versions in one line:",
          [step["after"] for step in steps] == list(range(2, len(steps) + 2)))
    plan = json.loads(start(folder, "show").communicate()[0])
    print("plan version", plan["plan"], plan["commits"][0].get("note"), "|", plan["commits"][1]["title"], "\n", flush=True)
    if done != len(steps):
        raise ValueError("a command's exit code and the log disagree")


def beside():
    print("=== a command while the screen is open\n")
    folder = change("beside", "café and tea")
    terminal = Terminal([PICKYGIT], folder, ENV)
    terminal.shows("─[1]-Status─", "All: ?")
    say(folder, "show", most=300)
    say(folder, "msg", "1", "ci: told by the agent")
    say(folder, "note", "1", "! Look at this one first.")
    print("before a key:\n" + terminal.screen.text())
    terminal.send("\x1b[B")
    terminal.shows("ci: told by the agent")
    print("after an arrow:\n" + terminal.screen.text())
    terminal.send("q")
    terminal.ended()


failed = []
for part in (session, mistakes, together, beside):
    try:
        part()
    except BaseException as error:
        failed.append(part.__name__)
        print(f"{part.__name__} stopped: {type(error).__name__}: {error}", flush=True)
print("parts that stopped:", failed or "none")
sys.exit(len(failed))
