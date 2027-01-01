import codecs
import itertools
import json
import os
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

from screen import Screen

if os.name == "nt":
    from pty_windows import Pty, modes
else:
    from pty_posix import Pty, modes

SECONDS = 60
NUMBERS = itertools.count(1)
MOUSE = {1000, 1002, 1003, 1006, 1015}


class Terminal:
    def __init__(self, command, folder, env, stdin="terminal", stdout="terminal", width=124, height=36, stay=""):
        name = f"{folder.name}.{next(NUMBERS)}"
        self.report = folder.with_name(name + ".report.json")
        self.report.unlink(missing_ok=True)
        self.out = folder.with_name(name + ".out")
        self.screen = Screen(width, height)
        self.changed = threading.Condition()
        self.pty = Pty([sys.executable, "-B", __file__, str(self.report), str(folder), stdin, stdout, str(self.out),
                        str(stay), *map(str, command)], env, width, height)
        self.reader = threading.Thread(target=self.follow, daemon=True)
        self.reader.start()

    def follow(self):
        decoder = codecs.getincrementaldecoder("utf-8")("replace")
        for data in iter(self.pty.read, b""):
            with self.changed:
                answers = self.screen.feed(decoder.decode(data))
                self.changed.notify_all()
            for answer in answers if os.name != "nt" else []:
                self.pty.write(answer)

    def until(self, ready, wanted):
        with self.changed:
            if not self.changed.wait_for(ready, SECONDS):
                sys.exit(f"after {SECONDS} s the screen does not show {wanted}:\n{self.screen.text()}\n"
                         f"{self.screen.looks()}")

    def shows(self, *texts):
        for text in texts:
            self.until(lambda: text in self.screen.text(), text)

    def says(self, line):
        self.until(lambda: self.screen.x == 0 and self.screen.text().split("\n")[self.screen.y - 1].endswith(line),
                   f"the whole line {line}")

    def lacks(self, text):
        self.until(lambda: text not in self.screen.text(), f"a screen without {text}")

    def send(self, keys):
        self.pty.write(keys.encode())

    def resize(self, width, height):
        with self.changed:
            self.screen.resize(width, height)
        self.pty.resize(width, height)

    def mouse(self):
        return sorted(mode for mode in MOUSE if self.screen.modes.get(mode))

    def running(self):
        return json.loads(self.report.read_text())["pid"]

    def exited(self):
        waited("pickygit to end", lambda: '"exit"' in self.report.read_text())

    def ended(self):
        timer = threading.Timer(SECONDS, self.pty.kill)
        timer.start()
        self.pty.wait()
        timer.cancel()
        self.reader.join(SECONDS)
        ran = json.loads(self.report.read_text())
        same("the terminal's modes", ran.get("after"), ran["before"])
        same("the alternate screen, the cursor and wrapping",
             [self.screen.modes.get(mode, at_first) for mode, at_first in ((1049, False), (25, True), (7, True))],
             [False, True, True])
        same("mouse modes", self.mouse(), [])
        return ran["exit"]


def waited(what, ready):
    for _ in range(SECONDS * 20):
        if ready():
            return
        time.sleep(0.05)
    sys.exit(f"after {SECONDS} s still waiting for {what}")


def same(what, got, want):
    if got != want:
        sys.exit(f"{what}\n  got:  {got}\n  want: {want}")


def inside(report, folder, stdin, stdout, out, stay, *command):
    for name in {"SIGINT", "SIGQUIT", "SIGBREAK"} & {*dir(signal)}:
        signal.signal(getattr(signal, name), lambda *_: None)
    print("ready", flush=True)
    before = modes()
    with open(out, "wb") as file:
        run = subprocess.Popen(command, cwd=folder, stdin=None if stdin == "terminal" else subprocess.DEVNULL,
                               stdout=None if stdout == "terminal" else file)
        Path(report).write_text(json.dumps({"pid": run.pid, "before": before}))
        code = run.wait()
    Path(report).write_text(json.dumps({"exit": code, "before": before, "after": modes()}))
    if stay:
        waited(stay, Path(stay).exists)


if __name__ == "__main__":
    inside(*sys.argv[1:])
