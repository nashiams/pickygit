import io
import os
import shutil
import subprocess
import tarfile


def run(cmd, cwd=None, timeout=3600, env=None):
    try:
        p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace",
                           timeout=timeout, env=env, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        return p.returncode, p.stdout, p.stderr
    except subprocess.TimeoutExpired as e:
        out = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        return 124, out, f"timeout after {timeout}s"


def git(repo, *args):
    return run(["git", "-c", "safe.directory=*", "-C", str(repo), *args], env=dict(os.environ, GIT_OPTIONAL_LOCKS="0"))


def export(repo, rev, dest):
    shutil.rmtree(dest, ignore_errors=True)
    if dest.exists():
        raise RuntimeError(f"cannot clear {dest}: a process still holds files in it")
    dest.mkdir(parents=True)
    a = subprocess.run(["git", "-c", "safe.directory=*", "-C", str(repo), "archive", "--format=tar", rev],
                       capture_output=True, env=dict(os.environ, GIT_OPTIONAL_LOCKS="0"))
    if a.returncode:
        raise RuntimeError(f"export of {rev} failed: {a.stderr.decode(errors='replace')}")
    with tarfile.open(fileobj=io.BytesIO(a.stdout)) as tar:
        tar.extractall(dest, filter="data")


def tail(text, n=60):
    return "\n".join(text.rstrip("\n").split("\n")[-n:])


def tracked_files(repo, root):
    out = git(repo, "ls-files")[1]
    return [p for p in out.split("\n") if p and (root / p).is_file()]
