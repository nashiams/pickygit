import argparse
import json
from collections import Counter
import os
import sys
import tempfile
import time
from pathlib import Path

from bite import bite
from mutation.listing import LINT, pick, shard
from mutation.runner import resolve, run_mutants, run_proofs
from scans.scan import scan
from tree import export, git, read, tracked_files

ALLOW = Path(__file__).resolve().parent / "mutants-allow.txt"
DELETED = "(line deleted)"


def rows(path, width, reasons=None):
    found = []
    for no, line in enumerate(read(path).split("\n"), 1):
        if not line.strip():
            continue
        fields = [p.strip() for p in line.split("\t")]
        if reasons is not None and len(fields) == 2 and fields[0].startswith("@") and fields[1]:
            reasons[fields[0]] = fields[1]
            continue
        if len(fields) != width or not all(fields):
            raise ValueError(f"{path.name}:{no}: a row needs {width} fields split by tabs, none of them empty, "
                             "so a line of code that holds a tab cannot be a row")
        found.append(fields)
    return found


def allowed(path):
    reasons = {}
    table = rows(path, 4, reasons)
    unknown = sorted({why for *_, why in table if why.startswith("@") and why not in reasons})
    if unknown:
        raise ValueError(f"{path.name}: no line defines the reason {', '.join(unknown)}")
    found = [(rel, old, "" if new == DELETED else new, reasons.get(why, why)) for rel, old, new, why in table]
    return Counter(r[:3] for r in found), [r[:3] for r in found if r[3].startswith("windows:")]


def key(r):
    return r["file"], r["old"].strip(), (r["new"] or "").strip()


def shown(r):
    return f"{r['file']}:{r['line']}\n    - {r['old'].strip()}\n    + {(r['new'] or '').strip() or DELETED}"


def verdict(results, allow, what, full):
    left, excused, survivors = Counter(allow), [], []
    for r in (r for r in results if r["outcome"] == "SURVIVED"):
        if not r["row"] and left[key(r)] > 0:
            left[key(r)] -= 1
            excused.append(r)
        else:
            survivors.append(r)
    counts = Counter(r["outcome"] for r in results)
    lines = [f"{what}; {len(results)} mutants: " + ", ".join(f"{v} {k}" for k, v in sorted(counts.items()))]
    lines += [f"allowed equivalent: {r['file']}:{r['line']}: {r['old'].strip()} -> "
              f"{(r['new'] or '').strip() or DELETED}" for r in excused]
    lines += [f"killed by timeout after {r['limit']} s per test (clean run {r['clean']} s): {shown(r)}"
              for r in results if r["outcome"] == "killed by timeout"]
    must = "(a windows: row, which this job must kill) "
    lines += [f"SURVIVED {must if r['row'] else ''}{shown(r)}" for r in survivors]
    stale = [f"stale allow row, it excuses no surviving mutant: {rel} | {old} -> {new or DELETED}"
             for (rel, old, new), unused in left.items() if full and unused > 0]
    return not survivors and not stale, lines + stale


class Gate:
    def __init__(self, args):
        self.args = args
        self.repo = Path(args.repo).resolve()
        self.work = Path(args.work)
        self.out = Path(args.out or self.work / "report")
        self.out.mkdir(parents=True, exist_ok=True)
        self.head = git(self.repo, "rev-parse", "--short=7", "HEAD").strip()
        self.root = self.work / "head"
        self.sections = []

    def log(self, name, text):
        (self.out / name).write_text(text, encoding="utf-8", newline="")
        return str(self.out / name)

    def section(self, name, fn):
        t0 = time.time()
        try:
            ok, lines = fn()
        except (OSError, RuntimeError, ValueError, KeyError, json.JSONDecodeError) as e:
            ok, lines = False, [f"gate error: {type(e).__name__}: {e}"]
        self.sections.append((name, ok, lines, time.time() - t0))
        found = "" if ok else f": {len(lines)} finding(s)"
        print(f"{'PASS' if ok else 'FAIL'} {name} ({time.time() - t0:.0f}s){found}", flush=True)

    def picked(self):
        base = None
        if self.args.mutants == "changed":
            base = git(self.repo, "merge-base", self.args.base, "HEAD").strip()
        index, count = (int(x) for x in self.args.shard.split("/"))
        mutants = pick(self.repo, self.root, base, self.args.windows)
        what = (f"{'every line' if base is None else 'changed lines since ' + base[:7]}"
                f"{', the Windows-only files' if self.args.windows else ''}, shard {index}/{count}")
        return shard(mutants, index, count), what, (index, count)

    def todo(self):
        allow, windows_rows = allowed(Path(self.args.allow))
        mutants, what, part = self.picked()
        todo = [(m, False) for m in mutants]
        if self.args.windows:
            sharded = shard(windows_rows, *part)
            for rel, old, _ in sharded:
                if rel != LINT:
                    raise ValueError(f"a windows: row must be on {LINT}: {rel} | {old}")
            todo += [(m, True) for m in resolve(self.root, sharded)]
        return todo, allow, what, part

    def mutants(self):
        todo, allow, what, part = self.todo()
        done, limits = run_mutants(self.repo, self.work, [m for m, _ in todo], self.args.workers, self.args.time_floor)
        what += "".join(f"; clean run of {' '.join(s)} {clean} s, limit {limit} s per test"
                        for s, (limit, clean) in limits.items())
        rowset = {(m.rel, m.no + 1, m.new) for m, row in todo if row}
        results = [dict(r._asdict(), row=(r.file, r.line, r.new) in rowset) for r in done]
        full = self.args.mutants == "full"
        saved = {"shard": part, "windows": self.args.windows, "full": full, "what": what, "results": results}
        (self.out / "mutants.json").write_text(json.dumps(saved), encoding="utf-8")
        self.log("mutants.txt", "\n".join(f"{r['outcome']:17} {shown(r)}" for r in results))
        if self.args.windows or part[1] != 1:
            return verdict(results, allow, what, False)
        here = Counter({k: n for k, n in allow.items() if not k[0].endswith("_windows.cpp")})
        return verdict(results, here, what, full)

    def join(self):
        parts = [json.loads(p.read_text(encoding="utf-8")) for p in sorted(Path(self.args.join).rglob("mutants.json"))]
        linux = [p for p in parts if not p["windows"]]
        counts = {p["shard"][1] for p in linux}
        errs = [] if any(p["windows"] for p in parts) else ["no result from the Windows job"]
        if len(counts) != 1 or sorted(p["shard"][0] for p in linux) != list(range(1, next(iter(counts), 0) + 1)):
            errs.append(f"shard results are incomplete: got {sorted(tuple(p['shard']) for p in linux)}")
        what = f"{len(linux)} Linux shards and {len(parts) - len(linux)} Windows job"
        results = [r for p in parts for r in p["results"]]
        full = not errs and all(p["full"] for p in parts)
        ok, lines = verdict(results, allowed(Path(self.args.allow))[0], what, full)
        return ok and not errs, errs + lines[:1] + [p["what"] for p in parts] + lines[1:]

    def proofs(self):
        programs = {}
        for name, rel, old, new in rows(Path(self.args.proofs), 4):
            programs.setdefault(name, []).append((rel, old, "" if new == DELETED else new))
        if not programs:
            return False, [f"{Path(self.args.proofs).name} holds no program, so it proves nothing"]
        return run_proofs(self.repo, self.work, programs, self.args.time_floor)

    def report(self):
        ok = all(s[1] for s in self.sections)
        out = [f"# Gate {self.head}: {'PASS' if ok else 'FAIL'}", ""]
        for name, sok, lines, seconds in self.sections:
            out += [f"## {'PASS' if sok else 'FAIL'} {name} ({seconds:.0f}s)", ""]
            shown_lines = ["- " + line.replace("\n", "\n  ") for line in lines]
            out += shown_lines or ["- nothing to report"]
            out.append("")
        text = "\n".join(out)
        (self.out / "report.md").write_text(text, encoding="utf-8", newline="")
        if os.environ.get("GITHUB_STEP_SUMMARY"):
            with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as summary:
                summary.write(text + "\n")
        print(f"\n{text}\n{'PASS' if ok else 'FAIL'}: report {self.out / 'report.md'}")
        return ok


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument("--work", default=str(Path(os.environ.get("RUNNER_TEMP", tempfile.gettempdir())) / "pickygit-gate"))
    ap.add_argument("--out")
    ap.add_argument("--only", default="scan,bite,mutants")
    ap.add_argument("--mutants", choices=["changed", "full"], default="changed")
    ap.add_argument("--base", default="origin/main")
    ap.add_argument("--shard", default="1/1")
    ap.add_argument("--windows", action="store_true")
    ap.add_argument("--workers", type=int, default=2)
    ap.add_argument("--time-floor", type=int, default=60)
    ap.add_argument("--proofs")
    ap.add_argument("--allow", default=str(ALLOW))
    ap.add_argument("--join")
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args()
    g = Gate(args)
    if args.join:
        g.section("mutants", g.join)
        sys.exit(0 if g.report() else 1)
    export(g.repo, "HEAD", g.root)
    if args.list:
        for (rel, no, new), _ in g.todo()[0]:
            print(f"{rel}:{no + 1}: {DELETED if new is None else new}")
        return
    if args.proofs:
        g.section("proofs", g.proofs)
        sys.exit(0 if g.report() else 1)
    sections = {"scan": lambda: scan(g.repo, g.root, tracked_files(g.repo, g.root)),
                "bite": lambda: bite(g.root, g.log), "mutants": g.mutants}
    for name in args.only.split(","):
        g.section(name, sections[name])
    sys.exit(0 if g.report() else 1)


if __name__ == "__main__":
    main()
