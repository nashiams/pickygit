import os
import shutil
import stat
import subprocess

ENV = dict(os.environ, GIT_AUTHOR_NAME="g", GIT_AUTHOR_EMAIL="g@g", GIT_COMMITTER_NAME="g", GIT_COMMITTER_EMAIL="g@g")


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
