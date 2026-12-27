import contextlib
import io
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import mirror

corpus = mirror.corpus
WHO = {"GIT_AUTHOR_NAME": "a", "GIT_AUTHOR_EMAIL": "a@b", "GIT_COMMITTER_NAME": "a", "GIT_COMMITTER_EMAIL": "a@b"}
SLOTS = {"a.py:1": [("", "+", 1), ("", "+", 2)]}


def refused(pieces, base="base"):
    plan = {"base": base, "commits": [{"hunks": held} for held in pieces], "unplaced": [], "left_out": []}
    return mirror.placed(plan, "base", SLOTS)[1]


def plans():
    assert not refused([["a.py:1"]]) and not refused([["a.py:1/1"], ["a.py:1/2"]])
    for bad in ("a.py:1/2-1", "a.py:1/1-2,2-1", "a.py:1/0-2", "a.py:1/1-3"):
        assert any("does not have" in error for error in refused([[bad]])), bad
    assert refused([["a.py:1"]], "other") == ["the plan's base is other, not base"]
    assert refused([["a.py:1"], []]) == ["commit 2 is empty"]


def stdout():
    plan = {"commits": [{"hunks": ["a.py:1/1", "a.py:9", "b.py:0"]}, {"hunks": ["a.py:1/2"]}]}
    assert not mirror.told(b'{"commits":[{"files":2},{"files":1}]}', plan)
    assert mirror.told(b'{"commits":[{"files":2}]}', plan)
    assert mirror.told(b'{"commits":[{"files":1},{"files":1}]}', plan)


def committed(repo, files):
    for name, text in files.items():
        (repo / name).write_text(text, encoding="utf-8", newline="\n")
        corpus.git(repo, "add", "-f", name)
    corpus.git(repo, "commit", "-qm", "c")
    return corpus.git(repo, "rev-parse", "HEAD").strip()


def checkouts(work):
    repo = work / "one.git"
    corpus.git(work, "init", "-q", repo.name)
    base = committed(repo, {".gitignore": "hidden\n"})
    plain = committed(repo, {"kept": "1\n"})
    lost = committed(repo, {"hidden": "2\n"})
    folder = mirror.prepared(work, work, "one", base, plain)
    (folder / "stale").write_text("", encoding="utf-8")
    assert not (mirror.prepared(work, work, "one", base, plain) / "stale").exists()
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        assert corpus.first([(plain, lost), (base, plain)], 2, repo) == [(base, plain)]
    assert said.getvalue() == f"corpus: skips one {plain}..{lost}: it does not reproduce\n"


def ignored(work):
    corpus.git(work, "init", "-q", "ignores")
    (work / "ignores" / ".gitignore").write_bytes((HERE.parent.parent / ".gitignore").read_bytes())
    ask = ["git", "-C", str(work / "ignores"), "-c", f"core.excludesFile={os.devnull}", "check-ignore", "-q"]
    assert subprocess.run([*ask, "tests/approved/tui/wide/80x24.received.json"]).returncode == 0
    assert subprocess.run([*ask, "tests/approved/tui/wide/80x24.approved.json"]).returncode == 1


def main():
    work = Path(sys.argv[1]).resolve()
    corpus.removed(work)
    work.mkdir(parents=True)
    os.environ.update(WHO)
    plans()
    stdout()
    checkouts(work)
    ignored(work)


if __name__ == "__main__":
    main()
