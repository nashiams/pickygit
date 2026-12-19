import json
import os
import re
import shutil
import stat
import subprocess
import sys

ACTIONLINT = ["import sys", "from pathlib import Path",
              "bad = [f for f in sys.argv[4:] if 'bad-expression' in Path(f).read_text()]",
              "if sys.argv[1:4] != ['-no-color', '-shellcheck=', '-pyflakes='] or not sys.argv[4:] or bad:",
              "    print(' '.join(sys.argv[1:]))", "    print(chr(10).join(f + ':1:1: bad expression' for f in bad))", "    sys.exit(1)"]
LAUNCH = ["import json", "import runpy", "import sys", "home = sys.argv[1]", "sys.path[:0] = sys.argv[1:3]", "import fake", "import tree",
          "real = tree.run", "def run(cmd, cwd=None, timeout=3600, env=None):", "    with open(home + '/calls.txt', 'a') as calls:",
          "        calls.write(json.dumps(cmd) + chr(10))", "    got = fake.handle(cmd, cwd, env)", "    return real(cmd, cwd, timeout, env) if got is None else got",
          "tree.run = run", "sys.argv = [sys.argv[2] + '/gate.py', *sys.argv[3:]]", "runpy.run_path(sys.argv[0], run_name='__main__')"]
ENV = dict(os.environ, GIT_AUTHOR_NAME="g", GIT_AUTHOR_EMAIL="g@g", GIT_COMMITTER_NAME="g", GIT_COMMITTER_EMAIL="g@g")


class Errors(list):
    def append(self, text):
        print(text, flush=True)
        super().append(text)


def fresh(scratch):
    for p in scratch.rglob("*") if scratch.exists() else []:
        p.chmod(stat.S_IRWXU)
    shutil.rmtree(scratch, ignore_errors=True)
    (scratch / "repo").mkdir(parents=True)
    git(scratch / "repo", "init", "-q", "-b", "main")
    git(scratch / "repo", "config", "core.autocrlf", "false")
    return scratch / "repo"


def git(repo, *args):
    return subprocess.run(["git", "-C", str(repo), *args], env=ENV, check=True, capture_output=True, text=True).stdout.strip()


def commit(repo, files, message="x"):
    for rel, text in files.items():
        (repo / rel).parent.mkdir(parents=True, exist_ok=True)
        (repo / rel).write_text(text, encoding="utf-8", newline="")
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", message)
    return git(repo, "rev-parse", "HEAD")


def gate(tools, scratch, *args, env=None, fake=None):
    shutil.rmtree(scratch / "out", ignore_errors=True)
    summary = scratch / "summary.md"
    summary.unlink(missing_ok=True)
    if fake:
        (fake / "calls.txt").write_text("", encoding="utf-8")
    head = [sys.executable, "-B", str(fake / "launch.py"), str(fake), str(tools)] if fake else [sys.executable, "-B", str(tools / "gate.py")]
    run = subprocess.run([*head, "--repo", str(scratch / "repo"), "--work",
                          str(scratch / "work"), "--out", str(scratch / "out"), *args],
                         capture_output=True, text=True, encoding="utf-8", env=dict(env or os.environ, GITHUB_STEP_SUMMARY=str(summary)))
    report = scratch / "out" / "report.md"
    text = report.read_text(encoding="utf-8") if report.is_file() else ""
    lines = text.split("\n")
    sections, shown = {}, ""
    for line in lines[1:]:
        if line.startswith("## "):
            status, name = line[3:].split(" ")[:2]
            sections[name] = [status]
        elif line.startswith("- "):
            sections[name].append(line[2:])
        elif line.startswith("  "):
            sections[name][-1] += "\n" + line[2:]
    for name, (status, *found) in sections.items():
        shown += f"{status} {name} (s)" + (f": {len(found)} finding(s)" if status == "FAIL" else "") + "\n"
    verdict = lines[0].rpartition(" ")[2]
    printed = re.sub(r"\(\d+s\)", "(s)", run.stdout) == shown + "\n" + re.sub(r"\(\d+s\)", "(s)", text) + f"\n{verdict}: report {report}\n"
    if text and not (printed and summary.read_text(encoding="utf-8") == text + "\n"):
        lines[0] = "the printed report or the step summary differs from report.md"
    return run.returncode, lines[0], sections, run.stdout + run.stderr


def actionlint(scratch):
    (scratch / "bin").mkdir(exist_ok=True)
    (scratch / "bin" / "actionlint.py").write_text("\n".join(ACTIONLINT) + "\n", encoding="utf-8")
    if os.name == "nt":
        (scratch / "bin" / "actionlint.bat").write_text(f'@"{sys.executable}" "{scratch / "bin" / "actionlint.py"}" %*\n', encoding="utf-8")
    else:
        (scratch / "bin" / "actionlint").write_text(f'#!/bin/sh\nexec "{sys.executable}" "{scratch / "bin" / "actionlint.py"}" "$@"\n')
        (scratch / "bin" / "actionlint").chmod(0o755)
    return str(scratch / "bin") + os.pathsep + os.environ["PATH"]


def stubbed(scratch, fake):
    (scratch / "fake").mkdir(exist_ok=True)
    (scratch / "fake" / "fake.py").write_text(fake, encoding="utf-8")
    (scratch / "fake" / "launch.py").write_text("\n".join(LAUNCH) + "\n", encoding="utf-8")
    return scratch / "fake"


def calls(fake):
    return [json.loads(line) for line in (fake / "calls.txt").read_text(encoding="utf-8").split("\n") if line]
