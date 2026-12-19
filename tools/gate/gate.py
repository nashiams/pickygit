import argparse
import os
import sys
import tempfile
import time
from pathlib import Path

from bite import bite
from scans.scan import scan
from tree import export, git, tracked_files


class Gate:
    def __init__(self, args):
        self.args = args
        self.repo = Path(args.repo).resolve()
        self.work = Path(args.work)
        self.out = Path(args.out or self.work / "report")
        self.out.mkdir(parents=True, exist_ok=True)
        self.head = git(self.repo, "rev-parse", "--short=7", "HEAD")[1].strip() or "nohead"
        self.root = self.work / "head"
        self.sections = []

    def log(self, name, text):
        (self.out / name).write_text(text, encoding="utf-8", newline="")
        return str(self.out / name)

    def section(self, name, fn):
        t0 = time.time()
        try:
            ok, lines = fn()
        except (OSError, RuntimeError, ValueError, KeyError) as e:
            ok, lines = False, [f"gate error: {type(e).__name__}: {e}"]
        self.sections.append((name, ok, lines, time.time() - t0))
        print(f"{'PASS' if ok else 'FAIL'} {name} ({time.time() - t0:.0f}s)" + ("" if ok else f": {len(lines)} finding(s)"), flush=True)

    def report(self):
        ok = all(s[1] for s in self.sections)
        out = [f"# Gate {self.head}: {'PASS' if ok else 'FAIL'}", ""]
        for name, sok, lines, seconds in self.sections:
            out += [f"## {'PASS' if sok else 'FAIL'} {name} ({seconds:.0f}s)", ""]
            out += [f"- {line}" if "\n" not in line else "- " + line.replace("\n", "\n  ") for line in lines] or ["- nothing to report"]
            out.append("")
        text = "\n".join(out)
        (self.out / "report.md").write_text(text, encoding="utf-8", newline="")
        if os.environ.get("GITHUB_STEP_SUMMARY"):
            with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as summary:
                summary.write(text + "\n")
        print(f"\n{text}\n{'PASS' if ok else 'FAIL'}: report {self.out / 'report.md'}")
        return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument("--work", default=str(Path(os.environ.get("RUNNER_TEMP", tempfile.gettempdir())) / "pickygit-gate"))
    ap.add_argument("--out")
    ap.add_argument("--only", default="scan,bite")
    args = ap.parse_args()
    g = Gate(args)
    export(g.repo, "HEAD", g.root)
    sections = {"scan": lambda: scan(g.repo, g.root, tracked_files(g.repo, g.root)), "bite": lambda: bite(g.root, g.log)}
    for name in args.only.split(","):
        g.section(name, sections[name])
    sys.exit(0 if g.report() else 1)


if __name__ == "__main__":
    main()
