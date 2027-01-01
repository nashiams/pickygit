import json
import os
import signal
import sys
import time
from pathlib import Path

WRITTEN = {"title": "fix: only a title\n", "reword": "fix: a new title\n\nwhy it changed\nand how\n", "empty": "",
           "SIGINT": "fix: kept after an interrupt\n", "SIGQUIT": "fix: kept after a quit\n"}


def caught(number, _):
    signal.signal(number, signal.SIG_IGN)


def pressed(number):
    for _ in range(1200):
        if signal.getsignal(number) is not caught:
            return
        time.sleep(0.05)


def typed():
    if os.name != "nt":
        return input()
    import msvcrt
    from pty_windows import modes
    if modes()[0] & 7 != 7:
        sys.exit("the editor's console doesn't read and show whole lines")
    line = ""
    for _ in range(1000):
        while msvcrt.kbhit():
            key = msvcrt.getwch()
            if key == "\r":
                print(line, flush=True)
                return line
            line += key
        time.sleep(0.05)
    sys.exit("no whole line came")


def raw():
    if os.name == "nt":
        from pty_windows import STDIN, STDOUT, kernel
        for number in (STDIN, STDOUT):
            kernel.SetConsoleMode(kernel.GetStdHandle(number), 0)
    else:
        import tty
        tty.setraw(0)


report, act, *_, file = sys.argv[1:]
text = Path(file).read_text(encoding="utf-8")
Path(report).write_text(json.dumps({"terminal": [os.isatty(0), os.isatty(1)], "text": text}))
if act.startswith("SIG"):
    signal.signal(getattr(signal, act), caught)
    print("editor asks", flush=True)
    pressed(getattr(signal, act))
    print("editor goes on", flush=True)
    typed()
if act == "append":
    print("editor asks", flush=True)
    text += typed() + "\n"
    Path(file).write_text(text, encoding="utf-8", newline="\n")
if act == "replace":
    Path(file).write_text(text.replace("5.1.2", "5.1.3"), encoding="utf-8", newline="\n")
if act == "latin":
    Path(file).write_bytes(b"fix: caf\xe9\n")
if act in WRITTEN:
    Path(file).write_text(WRITTEN[act], encoding="utf-8", newline="\n")
if act == "fail":
    raw()
sys.exit(3 if act == "fail" else 0)
