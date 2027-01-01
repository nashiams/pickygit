import os
import signal
import subprocess
import sys
from pathlib import Path

from terminal import Pty, Terminal, same, waited

WINDOWS = os.name == "nt"
PROBE, WORK = (Path(word).resolve() for word in sys.argv[1:])
LOG = WORK / "log"
DRAW = [sys.executable, "-c", f"open({'CON' if WINDOWS else '/dev/tty'!r}, 'w').write('drawn')"]
STAY = [str(PROBE), str(LOG), sys.executable, "-c",
        "import os, time; print(os.getpid(), flush=True); time.sleep(300)"]
REFUSED = {"jobs": "The request is not supported.", "access": "Access is denied."}


def program():
    waited("the program to start", lambda: LOG.exists() and LOG.read_text().endswith("\n"))
    return int(LOG.read_text())


def gone(pid):
    try:
        LOG.unlink() if WINDOWS else os.kill(pid, 0)
    except PermissionError:
        return False
    except ProcessLookupError:
        return True
    return WINDOWS


def killed():
    run = subprocess.Popen(STAY)
    pid = program()
    if not WINDOWS:
        os.kill(os.getsid(pid), signal.SIGTERM)
    run.kill()
    run.wait()
    return pid


def terminal_closed():
    pty = Pty(STAY, dict(os.environ), 80, 24)
    pid = program()
    pty.close()
    return pid


WORK.mkdir(parents=True, exist_ok=True)
for command, drawn in ((DRAW, True), ([PROBE, LOG, *DRAW], False)):
    terminal = Terminal(command, WORK, dict(os.environ))
    same("exit code", terminal.ended(), 0)
    same("drawn on the terminal", "drawn" in terminal.screen.text(), drawn)
for end in (killed, terminal_closed):
    LOG.unlink(missing_ok=True)
    left = end()
    waited(f"the program to end with the one that started it ({end.__name__})", lambda: gone(left))
for how, why in REFUSED.items() if WINDOWS else ():
    refuse = [sys.executable, "-B", str(Path(__file__).parent / "programs/refused_windows.py"), how, *STAY]
    run = subprocess.run(refuse, cwd=WORK, stdout=subprocess.PIPE, text=True)
    same("what start said", (run.returncode, run.stdout), (2, f"cannot start {sys.executable} in .: {why}\n"))
    waited("the refused program to end", lambda: gone(0))
