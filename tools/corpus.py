import os
import shutil
import stat
import subprocess
import sys
from pathlib import Path

CORPUS = Path(__file__).resolve().parent.parent / "tests" / "corpus"
NEWEST = 3
WINDOW = 300
MOST_COMMITS = 20
MOST_BYTES = 10_000_000
TRIES = 3
MODES = {"100644", "100755"}
GITHUB = "https://github.com/"


def removed(folder):
    if folder.exists():
        shutil.rmtree(folder, onexc=lambda remove, name, _: (os.chmod(name, stat.S_IWRITE), remove(name)))


def rows(name):
    lines = (CORPUS / name).read_text(encoding="utf-8").splitlines()
    return [line.split("\t") for line in lines[1:] if line.strip()]


def git(repo, *args):
    return subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True, text=True).stdout


def holds(repo, commit):
    found = subprocess.run(["git", "-C", str(repo), "rev-parse", "-q", "--verify", commit + "^{commit}"],
                           capture_output=True, text=True)
    return repo.is_dir() and found.stdout.strip() == commit


def fetch_one(cache, name, url, commit):
    repo = cache / f"{name}.git"
    if holds(repo, commit):
        return
    part = cache / f"{name}.{os.getpid()}.part"
    removed(part)
    git(cache, "init", "-q", "--bare", part.name)
    fetch = ["git", "-C", str(part), "fetch", "-q", "--no-tags", url, commit]
    fetched = any(subprocess.run(fetch).returncode == 0 for _ in range(TRIES))
    if not fetched or git(part, "rev-parse", "FETCH_HEAD").strip() != commit:
        sys.exit(f"corpus: {name}: {url} did not give {commit}")
    git(part, "update-ref", "refs/heads/pinned", commit)
    removed(repo)
    try:
        part.rename(repo)
    except OSError:
        removed(part)
    if not holds(repo, commit):
        sys.exit(f"corpus: {repo} does not hold {commit}")


def fetch(cache):
    cache.mkdir(parents=True, exist_ok=True)
    for name, github, commit in rows("repos.tsv"):
        fetch_one(cache, name, GITHUB + github, commit)


def pulls(repo, commit):
    found = []
    for line in git(repo, "log", "--first-parent", "--merges", "--format=%P", commit).splitlines():
        parents = line.split()
        base = git(repo, "merge-base", *parents).strip() if len(parents) == 2 else ""
        chain = git(repo, "rev-list", "--reverse", "--parents", f"--max-count={MOST_COMMITS + 1}",
                    f"{base}..{parents[-1]}").splitlines() if base else []
        if 2 <= len(chain) <= MOST_COMMITS and all(len(c.split()) == 2 for c in chain):
            found.append((base, parents[-1], [c.split()[0] for c in chain]))
    return found


def squashes(repo, commit):
    lines = git(repo, "rev-list", "--first-parent", "--parents", f"--max-count={WINDOW}", commit).splitlines()
    return 2 * sum(len(line.split()) > 2 for line in lines) < len(lines)


def runs(repo, commit):
    found = []
    run = []
    for line in git(repo, "log", "--first-parent", "--format=%H %P%x09%ae", commit).splitlines() + ["\t"]:
        shas, email = line.split("\t")
        sha, *parents = shas.split() or [""]
        if run and (len(parents) != 1 or email != run[-1][2]):
            if 2 <= len(run) <= MOST_COMMITS:
                found.append((run[-1][1], run[0][0], [step[0] for step in run[::-1]]))
            run = []
        run += [(sha, parents[0], email)] if len(parents) == 1 else []
    return found


def releases(repo, commit):
    line = git(repo, "rev-list", "--first-parent", commit).split()
    at = {sha: n for n, sha in enumerate(line)}
    peeled = [tag.split()[-1] for tag in git(repo, "for-each-ref", "--format=%(objectname) %(*objectname)",
                                              "refs/tags").splitlines()]
    tagged = sorted({at[sha] for sha in peeled if sha in at})
    return [(line[old], line[new], line[new:old][::-1]) for new, old in zip(tagged, tagged[1:]) if old - new >= 2]


def same_tree(folder, tip, tree):
    blind = git(folder, "config", "--bool", "core.filemode").strip() == "false"
    rows = [row.split() for row in git(folder, "diff-tree", "-r", f"{tip}^{{tree}}", tree).splitlines()]
    return not [row for row in rows if not (blind and row[2] == row[3] and {row[0][1:], row[1]} <= MODES)]


def checked_out(repo, folder, base, tip):
    removed(folder)
    git(folder.parent, "clone", "-q", "--shared", "--no-checkout", "-c", "core.autocrlf=false", str(repo), folder.name)
    git(folder, "checkout", "-q", "--detach", tip)
    git(folder, "reset", "-q", base)


def reproduces(repo, base, tip):
    folder = repo.parent / f"{repo.stem}.check"
    checked_out(repo, folder, base, tip)
    git(folder, "add", "-A")
    same = same_tree(folder, tip, git(folder, "write-tree").strip())
    removed(folder)
    return same


def size(repo, base, tip):
    return len(subprocess.run(["git", "-C", str(repo), "diff", base, tip], check=True, capture_output=True).stdout)


def first(changes, count, repo):
    kept = []
    for change in changes:
        if len(kept) == count:
            break
        if reproduces(repo, change[0], change[1]):
            kept.append(change)
        else:
            print(f"corpus: skips {repo.stem} {change[0]}..{change[1]}: it does not reproduce", flush=True)
    return kept


def pick(cache):
    picked = ["repo\tbase\ttip\tcommits\tset"]
    for name, github, commit in rows("repos.tsv"):
        repo = cache / f"{name}.git"
        git(repo, "fetch", "-q", "--tags", GITHUB + github)
        found = runs(repo, commit) if squashes(repo, commit) else pulls(repo, commit)
        newest = first(found, NEWEST, repo)
        others = [change for change in found + releases(repo, commit) if change not in newest]
        sizes = {change[:2]: size(repo, change[0], change[1]) for change in others}
        fitting = sorted((change for change in others if sizes[change[:2]] <= MOST_BYTES), key=lambda c: -sizes[c[:2]])
        for (base, tip, commits), chosen in [(change, "quick") for change in newest] + [
                (change, "heavy") for change in first(fitting, 1, repo)]:
            picked.append("\t".join([name, base, tip, ",".join(commits), chosen]))
    (CORPUS / "changes.tsv").write_text("\n".join(picked) + "\n", encoding="utf-8", newline="\n")


def main():
    commands = {"fetch": fetch, "pick": pick}
    if len(sys.argv) != 3 or sys.argv[1] not in commands:
        sys.exit("usage: corpus.py fetch <cache> | corpus.py pick <cache>")
    commands[sys.argv[1]](Path(sys.argv[2]).resolve())


if __name__ == "__main__":
    main()
