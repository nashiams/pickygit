import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from hono import BASE, ENV, PICKYGIT, change, closed, corpus, piped, run
from terminal import Terminal, same


def command(folder, term="xterm-256color"):
    return Terminal([PICKYGIT, "apply"], folder, ENV | {"TERM": term}, width=200)


def asked():
    folder = change("asked")
    for key, value in (("user.name", "Pickygit"), ("user.email", "pickygit@example.com"), ("commit.gpgsign", "false")):
        corpus.git(folder, "config", key, value)
    planned = len(json.loads(piped(folder))["commits"])
    before = corpus.git(folder, "rev-parse", "HEAD")
    terminal = command(folder)
    terminal.shows("─Apply plan─", f"Writes {planned} commits on a detached HEAD",
                   f" Apply {planned} commits  ")
    terminal.send("\x1b")
    terminal.shows("nothing was written", "All: ?")
    terminal.lacks("─Apply plan─")
    closed(terminal)
    terminal = command(folder, "dumb")
    same("a dumb terminal: exit code", terminal.ended(), 0)
    same("a dumb terminal: the dry run", terminal.screen.text().replace("\n", ""),
         f'ready{{"schema":2,"dry_run":true,"writes":{planned},"tree_matches":true,"problems":[],"warnings":[],"check":null,'
         '"next":"a person applies it from the terminal UI"}')
    same("a dumb terminal: the alternate screen", 1049 in terminal.screen.modes, False)
    same("HEAD", corpus.git(folder, "rev-parse", "HEAD"), before)


def empty():
    terminal = command(change("empty", BASE))
    terminal.shows("no uncommitted changes")
    terminal.lacks("─Apply plan─")
    closed(terminal)


run([asked, empty])
