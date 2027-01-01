import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from hono import ENV, PROBE, WORK, run
from terminal import Terminal, same, waited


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


run([unheard])
