import pathlib
import subprocess
import sys
import tempfile
import time


def git(repo, *args):
    subprocess.run(["git", "-C", str(repo), *args], check=True)


def plan(pickygit, work, out, name, url, base, tip):
    repo = work / name
    git(work, "init", "-q", name)
    git(repo, "fetch", "-q", "--depth", "1", url, base, tip)
    git(repo, "checkout", "-q", "--detach", tip)
    git(repo, "reset", "-q", "--soft", base)
    start = time.monotonic()
    try:
        run = subprocess.run([pickygit], cwd=repo, stdout=subprocess.PIPE, timeout=60)
    except subprocess.TimeoutExpired:
        return f"{name}: pickygit ran over 60 s"
    print(f"{name}: {time.monotonic() - start:.2f} s", flush=True)
    saved = out / name
    saved.mkdir(parents=True)
    (saved / "stdout").write_bytes(run.stdout)
    (saved / "exit").write_text(str(run.returncode))
    if run.returncode != 0:
        return f"{name}: pickygit exited {run.returncode}"
    written = repo / ".git" / "pickygit" / "plan.json"
    if not written.is_file():
        return f"{name}: pickygit wrote no plan.json"
    (saved / "plan.json").write_bytes(written.read_bytes())
    return ""


def main():
    pickygit = pathlib.Path(sys.argv[1]).resolve()
    out = pathlib.Path(sys.argv[2])
    rows = pathlib.Path(__file__).with_name("dogfood.tsv").read_text().splitlines()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temp:
        work = pathlib.Path(temp).resolve()
        failures = [plan(pickygit, work, out, *row.split("\t")) for row in rows]
    failed = [failure for failure in failures if failure]
    if failed:
        sys.exit("\n".join(failed))


main()
