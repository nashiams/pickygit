import json
import re
import subprocess
import sys
import time
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "tools"))
import corpus

HUNK = re.compile(r"@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")
SHARED = ["--no-color", "--no-ext-diff", "--no-textconv", "--src-prefix=a/", "--dst-prefix=b/", "--submodule=short"]
DIFF = ["-c", "core.quotePath=false", "-c", "diff.suppressBlankEmpty=false", "diff", *SHARED, "--histogram",
        "--indent-heuristic", "-U3", "--inter-hunk-context=0", "-O/dev/null", "--ignore-submodules=none", "-M", "-l1000"]
LOG = ["-c", "core.quotePath=false", "log", "--first-parent", "--diff-merges=first-parent", "--reverse", "-p", "-U0",
       "-M", *SHARED, "--format=commit %H"]
SECONDS = 60
SHOWN = 10


def git(folder, *args):
    run = subprocess.run(["git", "-C", str(folder), *args], check=True, capture_output=True)
    return run.stdout.decode("utf-8", "surrogateescape")


def unquoted(path):
    if not path.startswith('"'):
        return path
    escaped = path[1:-1].encode("utf-8", "surrogateescape").decode("unicode_escape")
    return escaped.encode("latin-1").decode("utf-8", "surrogateescape")


def header_paths(names):
    if names.startswith('"'):
        return [unquoted(part)[2:] for part in re.findall(r'"(?:[^"\\]|\\.)*"|\S+', names)[:2]]
    size = divmod(len(names) - 5, 2)[0]
    return [names[2:2 + size], names[size + 5:]]


def read_header(file, line):
    for key, side in (("rename from ", "old"), ("rename to ", "new")):
        if line.startswith(key):
            file[side] = unquoted(line[len(key):])
    for key, side in (("--- ", "old"), ("+++ ", "new")):
        if line.startswith(key) and line[4:] != "/dev/null":
            file[side] = unquoted(line[4:])[2:]
    file["created"] = file["created"] or line == "--- /dev/null"
    file["gone"] = file["gone"] or line == "+++ /dev/null"
    modes = ("new file mode ", "deleted file mode ", "old mode ", "new mode ", "index ")
    file["whole"] = file["whole"] or (line.startswith(modes) and line.endswith(" 120000"))
    file["whole"] = file["whole"] or line.startswith("Binary files ")


def read_line(hunk, line):
    sign = line[:1]
    if sign in ("-", "+"):
        hunk["changed"].append((sign, hunk["at"][sign == "+"]))
    hunk["at"][0] += sign in (" ", "-")
    hunk["at"][1] += sign in (" ", "+")


def parse(text):
    commits = [{"commit": "", "files": []}]
    for line in text.split("\n"):
        files = commits[-1]["files"]
        if line.startswith("commit "):
            commits.append({"commit": line[7:], "files": []})
        elif line.startswith("diff --git "):
            old, new = header_paths(line[11:])
            files.append({"old": old, "new": new, "whole": False, "hunks": [], "created": False, "gone": False})
        elif files and HUNK.match(line):
            at = [1 if n is None else int(n) for n in HUNK.match(line).groups()]
            files[-1]["hunks"].append({"start": at[0], "removed": at[1], "added": at[3], "at": [at[0], at[2]],
                                       "changed": []})
        elif files and files[-1]["hunks"]:
            read_line(files[-1]["hunks"][-1], line)
        elif files:
            read_header(files[-1], line)
    return commits


def slots_of(files):
    slots = {}
    for file in files:
        whole = file["whole"] or not file["hunks"]
        for hunk in [None] if whole else file["hunks"]:
            hunks = file["hunks"] if hunk is None else [hunk]
            changed = [(file, sign, number) for h in hunks for sign, number in h["changed"]]
            slots[f"{file['new']}:{0 if hunk is None else hunk['start']}"] = changed or [(file, "", 0)]
    return slots


def spread(part):
    first, _, last = part.partition("-")
    return range(int(first), int(last or first) + 1)


def placed(plan, base, slots):
    owner = {}
    errors = [] if plan["base"] == base else [f"the plan's base is {plan['base']}, not {base}"]
    for number, commit in enumerate(plan["commits"], 1):
        errors += [] if commit["hunks"] else [f"commit {number} is empty"]
        for piece in commit["hunks"]:
            slash = piece.find("/", piece.rfind(":"))
            slot = piece if slash < 0 else piece[:slash]
            parts = [] if slash < 0 else [spread(part) for part in piece[slash + 1:].split(",")]
            chosen = [n - 1 for part in parts for n in part]
            if slot not in slots:
                errors.append(f"{piece} is not in the diff")
                continue
            if not all(parts) or not all(0 <= at < len(slots[slot]) for at in chosen):
                errors.append(f"{piece} names lines the hunk does not have")
                continue
            for at in chosen or range(len(slots[slot])):
                errors += [f"line {at + 1} of {slot} is in two commits"] if (slot, at) in owner else []
                owner[(slot, at)] = number
    errors += [f"line {at + 1} of {slot} is in no commit" for slot, lines in slots.items()
               for at in range(len(lines)) if (slot, at) not in owner]
    errors += [f"{piece} is unplaced or left out" for piece in plan["unplaced"] + plan["left_out"]]
    return owner, errors


def line_counts(folder, base, paths):
    asked = "".join(f"{base}:{path}\n" for path in paths).encode("utf-8", "surrogateescape")
    out = subprocess.run(["git", "-C", str(folder), "cat-file", "--batch"], input=asked, capture_output=True,
                         check=True).stdout
    counts, at = {}, 0
    for path in paths:
        end = out.index(b"\n", at)
        head = out[at:end].split()
        size = 0 if head[-1] == b"missing" else int(head[-1])
        text = out[end + 1:end + 1 + size]
        counts[path] = text.count(b"\n") + (not text.endswith(b"\n") and size > 0)
        at = end + 1 + size + (head[-1] != b"missing")
    return counts


def replayed(folder, base, tip, commits):
    log = parse(git(folder, *LOG, f"{base}..{tip}"))[1:]
    seen, first = set(), []
    for file in [file for entry in log for file in entry["files"]]:
        first += [] if file["created"] or file["old"] in seen else [file["old"]]
        seen.update([file["old"], file["new"]])
    counts = line_counts(folder, base, first)
    state, gone, last = {}, {}, {}
    order = {commit: k for k, commit in enumerate(commits, 1)}
    for entry in log:
        k = order[entry["commit"]]
        for file in entry["files"]:
            if file["created"]:
                lines = []
            elif file["old"] in state:
                lines = state.pop(file["old"])
            else:
                lines = [("b", file["old"], n) for n in range(1, counts.get(file["old"], 0) + 1)]
            lines = edited(lines, file["hunks"], k, gone)
            state.update({} if file["gone"] else {file["new"]: lines})
            last.update({file["old"]: k, file["new"]: k})
    return state, gone, last


def edited(lines, hunks, k, gone):
    out, at = [], 0
    for hunk in hunks:
        start = hunk["start"] - (hunk["removed"] > 0)
        out += lines[at:start]
        gone.update({origin[1:]: k for origin in lines[start:start + hunk["removed"]] if origin[0] == "b"})
        out += [("c", k)] * hunk["added"]
        at = start + hunk["removed"]
    return out + lines[at:]


def real(line, state, gone, last):
    file, sign, number = line
    lines = state.get(file["new"], [])
    added = lines[number - 1] if sign == "+" and 0 < number <= len(lines) else ("b",)
    found = added[1] if added[0] == "c" else gone.get((file["old"], number), 0) if sign == "-" else 0
    return found or last.get(file["new"]) or last.get(file["old"], 0)


def pairs(counts):
    return divmod(sum(n * (n - 1) for n in counts.values()), 2)[0]


def ari(left, right):
    both, one, two, total = pairs(Counter(zip(left, right))), pairs(Counter(left)), pairs(Counter(right)), len(left)
    expected = 2 * one * two / (total * (total - 1)) if total > 1 else 0
    top = (one + two) / 2
    return 1.0 if top == expected else (both - expected) / (top - expected)


def prepared(cache, work, name, base, tip):
    folder = work / f"{name}-{tip[:12]}"
    corpus.checked_out(cache / f"{name}.git", folder, base, tip)
    return folder


def compared(got, name, file, work):
    approved = HERE / "approved" / name / file
    if approved.is_file() and approved.read_bytes() == got:
        return []
    received = work / "received" / name / file
    received.parent.mkdir(parents=True, exist_ok=True)
    received.write_bytes(got)
    return [f"{approved.relative_to(HERE).as_posix()} differs; what pickygit gave is in {received}"]


def told(out, plan):
    shown = [commit["files"] for commit in json.loads(out)["commits"]]
    held = [len({piece[:piece.rfind(":")] for piece in commit["hunks"]}) for commit in plan["commits"]]
    return [] if shown == held else [f"stdout gives files per commit as {shown}, the plan has {held}"]


def ran(pickygit, folder):
    started = time.monotonic()
    try:
        done = subprocess.run([pickygit], cwd=folder, stdin=subprocess.DEVNULL, capture_output=True, timeout=SECONDS)
    except subprocess.TimeoutExpired:
        return None, [f"pickygit ran over {SECONDS} s"], SECONDS
    errors = [f"pickygit exited {done.returncode}"] if done.returncode else []
    errors += [f"pickygit wrote to stderr: {done.stderr[:500]!r}"] if done.stderr else []
    return done.stdout, errors, time.monotonic() - started


def mirrored(pickygit, cache, work, row, number):
    name, base, tip, commits, _ = row
    folder = prepared(cache, work, name, base, tip)
    out, errors, seconds = ran(pickygit, folder)
    if errors:
        return errors, None
    plan = json.loads((folder / ".git" / "pickygit" / "plan.json").read_bytes())
    errors = compared(out, name, f"{number}.json", work) + told(out, plan)
    kept = json.dumps({key: value for key, value in plan.items() if key != "tree"}, separators=(",", ":"))
    errors += compared(kept.encode("utf-8"), name, f"{number}.plan.json", work)
    errors += [] if corpus.same_tree(folder, tip, plan["tree"]) else ["the plan's tree is not the tip's"]
    slots = slots_of(parse(git(folder, *DIFF, base, tip))[0]["files"])
    owner, missed = placed(plan, base, slots)
    state, gone, last = replayed(folder, base, tip, commits.split(","))
    lines = [(slot, at, line) for slot, held in slots.items() for at, line in enumerate(held)]
    truth = [real(line, state, gone, last) for _, _, line in lines]
    scores = [ari([line[0]["new"] for _, _, line in lines], truth), ari([owner.get(key[:2]) for key in lines], truth)]
    print(f"{name} {number}: {len(lines)} lines, {len(plan['commits'])} planned, {len(set(truth))} real, "
          f"file split {scores[0]:.3f}, pickygit {scores[1]:.3f}, {seconds:.2f} s", flush=True)
    return errors + missed, scores


def scored(name, chosen, scores):
    got = [round(sum(each[at] for each in scores) / len(scores), 3) for at in (0, 1)]
    print(f"scores: {name}\t{chosen}\t{got[0]:.3f}\t{got[1]:.3f}", flush=True)
    rows = [row for row in corpus.rows("scores.tsv") if row[:2] == [name, chosen]]
    if len(rows) != 1 or len(rows[0]) != 5:
        return [f"{name}: scores.tsv needs one {chosen} row of five columns, it has {rows}"]
    floor, reason = float(rows[0][3]), rows[0][4]
    failed = [] if got[1] >= floor else [f"{name}: pickygit scores {got[1]:.3f}; its {chosen} row in scores.tsv is "
                                         f"{floor}"]
    if got[1] < got[0] and not reason:
        failed.append(f"{name}: pickygit scores {got[1]:.3f}, below file split's {got[0]:.3f}, and its {chosen} "
                      f"row in scores.tsv gives no reason")
    if got[1] >= got[0] and reason:
        failed.append(f"{name}: pickygit scores {got[1]:.3f}, not below file split's {got[0]:.3f}; drop the reason "
                      f"from its {chosen} row in scores.tsv")
    return failed


def main():
    pickygit, chosen, name = Path(sys.argv[1]).resolve(), sys.argv[2], sys.argv[3]
    cache, work = Path(sys.argv[4]).resolve(), Path(sys.argv[5]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    rows = [row for row in corpus.rows("changes.tsv") if row[0] == name]
    failed, scores = [], []
    for number, row in enumerate(rows, 1):
        if row[4] == chosen:
            errors, got = mirrored(pickygit, cache, work, row, number)
            failed += [f"{name} {number}: {error}" for error in errors[:SHOWN]]
            scores += [got] if got else []
    failed += scored(name, chosen, scores) if scores else [f"{name} has no change in the {chosen} set that ran"]
    if failed:
        sys.exit("\n".join(failed))


if __name__ == "__main__":
    main()
