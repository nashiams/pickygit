import json
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from fixture import Errors, commit, fresh

sys.path.insert(0, sys.argv[1])
from mutation.runner import verdict

GATE = Path(sys.argv[1]) / "gate.py"
SCRATCH = Path(sys.argv[2])
REPO = fresh(SCRATCH)
OLD, NEW = "  return 1;", "  return 0;"
KEY = f"src/a.cpp\t{OLD.strip()}\t{NEW.strip()}"
ROW = f"{KEY}\twindows: only Windows can tell it apart"
EQUIVALENT = f"{KEY}\tequivalent: nothing reads it"
DROP = f"src/a.cpp\t{OLD.strip()}\t(line deleted)\tequivalent: nothing reads it"
TOTAL = "{} Linux shards and {} Windows job; {} mutants: {}"
INCOMPLETE = "shard results are incomplete: got {}"
DIFF = f"\n    - {OLD.strip()}\n    + {NEW.strip()}"
ROW_ERROR = "gate error: ValueError: {}:{}: a row needs 4 fields split by tabs, none of them empty, so a line of code that holds a tab cannot be a row"


def result(line, outcome="killed by tests", row=False, new=NEW):
    return {"file": "src/a.cpp", "line": line, "old": OLD, "new": new, "outcome": outcome, "row": row, "limit": 60, "clean": 1.0}


def part(index, count, *results, windows=False, full=False):
    return {"shard": [index, count], "windows": windows, "full": full,
            "what": f"{'windows' if windows else 'linux'} {index}/{count}",
            "results": list(results) or [result(index)]}


def unclosed(line):
    try:
        compile("\n" * (line - 1) + "(\n", "tools/x.py", "exec")
    except SyntaxError as e:
        return str(e)


WIN = part(1, 1, windows=True)
KILLED = "killed by tests"
JOINS = [
    ("a complete set", [part(1, 2), part(2, 2), WIN], [], 0, [], f"3 {KILLED}", []),
    *[(f"shard {gone} of 3 missing", [part(i, 3) for i in (1, 2, 3) if i != gone] + [WIN], [], 1,
       [INCOMPLETE.format([(i, 3) for i in (1, 2, 3) if i != gone])], f"3 {KILLED}", []) for gone in (1, 2, 3)],
    ("shard 2 twice and 3 missing", [part(1, 3), part(2, 3), part(2, 3), WIN], [], 1,
     [INCOMPLETE.format([(1, 3), (2, 3), (2, 3)])], f"4 {KILLED}", []),
    ("counts disagree", [part(1, 2), part(2, 3), WIN], [], 1, [INCOMPLETE.format([(1, 2), (2, 3)])], f"3 {KILLED}", []),
    ("no windows part", [part(1, 1)], [], 1, ["no result from the Windows job"], f"1 {KILLED}", []),
    ("no linux part", [WIN], [], 1, [INCOMPLETE.format([])], f"1 {KILLED}", []),
    ("a windows: row survives", [part(1, 1), part(1, 1, result(7, "SURVIVED", True), windows=True)], [ROW], 1, [],
     f"1 SURVIVED, 1 {KILLED}", [f"SURVIVED (a windows: row, which this job must kill) src/a.cpp:7{DIFF}"]),
    ("an allowed survivor", [part(1, 1, result(3, "SURVIVED")), WIN], [EQUIVALENT], 0, [], f"1 SURVIVED, 1 {KILLED}",
     ["allowed equivalent: src/a.cpp:3: return 1; -> return 0;"]),
    ("an allowed deletion", [part(1, 1, result(3, "SURVIVED", new=None)), WIN], [DROP], 0, [], f"1 SURVIVED, 1 {KILLED}",
     ["allowed equivalent: src/a.cpp:3: return 1; -> (line deleted)"]),
    ("two survivors, one row", [part(1, 2, result(3, "SURVIVED")), part(2, 2, result(9, "SURVIVED")), WIN], [EQUIVALENT], 1,
     [], f"2 SURVIVED, 1 {KILLED}", ["allowed equivalent: src/a.cpp:3: return 1; -> return 0;", f"SURVIVED src/a.cpp:9{DIFF}"]),
    ("two survivors, two rows", [part(1, 2, result(3, "SURVIVED")), part(2, 2, result(9, "SURVIVED")), WIN],
     [EQUIVALENT, EQUIVALENT], 0, [], f"2 SURVIVED, 1 {KILLED}",
     ["allowed equivalent: src/a.cpp:3: return 1; -> return 0;", "allowed equivalent: src/a.cpp:9: return 1; -> return 0;"]),
]
UNUSED = f"src/a.cpp\t{OLD.strip()}\t(line deleted)\t@dead"
NAMED = "@dead\tequivalent: nothing reads it"
STALE = "stale allow row, it excuses no surviving mutant: src/a.cpp | return 1; -> (line deleted)"
FULL = [part(1, 1, result(3, "SURVIVED"), full=True), part(1, 1, windows=True, full=True)]
EXCUSED = "allowed equivalent: src/a.cpp:3: return 1; -> return 0;"
JOINS += [
    ("a full run with a row that excuses nothing", FULL, [EQUIVALENT, NAMED, UNUSED], 1, [], f"1 SURVIVED, 1 {KILLED}",
     [EXCUSED, STALE]),
    ("a changed-lines run with the same row", [part(1, 1, result(3, "SURVIVED")), WIN], [EQUIVALENT, NAMED, UNUSED], 0, [],
     f"1 SURVIVED, 1 {KILLED}", [EXCUSED]),
    ("a full run whose rows all excuse one", [part(1, 1, result(3, "SURVIVED", new=None), full=True),
                                              part(1, 1, windows=True, full=True)], [NAMED, UNUSED], 0, [],
     f"1 SURVIVED, 1 {KILLED}", ["allowed equivalent: src/a.cpp:3: return 1; -> (line deleted)"]),
]
PROOFS = [
    ("an empty file", "", ["proofs.txt holds no program, so it proves nothing"]),
    ("blank lines only", "\n  \n\t\n", ["proofs.txt holds no program, so it proves nothing"]),
    ("three fields", "p\tsrc/a.cpp\treturn 2;\n", [ROW_ERROR.format("proofs.txt", 1)]),
    ("a tab inside the new line", "p\tsrc/a.cpp\treturn 2;\treturn\t3;\n", [ROW_ERROR.format("proofs.txt", 1)]),
    ("an empty field", "p\tsrc/a.cpp\treturn 2;\treturn 3;\nq\tsrc/a.cpp\t\treturn 3;\n", [ROW_ERROR.format("proofs.txt", 2)]),
    ("a missing path", "p\tsrc/none.cpp\treturn 2;\treturn 3;\n", ["gate error: ValueError: src/none.cpp: no such file"]),
    ("an old line on no line", "p\tsrc/a.cpp\treturn 9;\treturn 3;\n",
     ["gate error: ValueError: src/a.cpp: a row must match exactly one line, it matches 0: return 9;"]),
    ("an old line on two lines", "p\tsrc/a.cpp\treturn 1;\treturn 3;\n",
     ["gate error: ValueError: src/a.cpp: a row must match exactly one line, it matches 2: return 1;"]),
    ("two rows on one line", "p\tsrc/a.cpp\treturn 2;\treturn 3;\np\tsrc/a.cpp\treturn 2;\t(line deleted)\n",
     ["p: two rows edit src/a.cpp:8, so it proves nothing"]),
    ("python that does not compile", "p\ttools/x.py\tb = 2\tb = (\n",
     [f"p: tools/x.py does not compile, so it proves nothing\n{unclosed(2)}"]),
    ("two programs on one file, a row deleting a line above another row, then an indented row",
     "p\ttools/x.py\tb = 2\t(line deleted)\np\ttools/x.py\tc = 3\tc = (\nq\ttools/x.py\treturn 5\treturn (\n",
     [f"p: tools/x.py does not compile, so it proves nothing\n{unclosed(2)}", f"q: tools/x.py does not compile, so it proves nothing\n{unclosed(6)}"]),
]
WINDOWS = "src/x_windows.cpp\treturn a < 4;\treturn a <= 4;\tequivalent: nothing reads it"
LINT_ROW = "tools/lint.cmake\tmessage(STATUS wrong)\tmessage(STATUS \"wrong\")\twindows: only Windows can tell it apart"
LISTED = [f"src/x_windows.cpp:{no}:   return a {new};" for no in (2, 5) for new in ("<= 4", "< 5", "< 3")]
WINDOWS_LISTS = [("no row", [], LISTED),
                 ("rows on the Windows files are run, so a full run can see that they still excuse",
                  [WINDOWS, WINDOWS, LINT_ROW], LISTED + ['tools/lint.cmake:1: message(STATUS "wrong")'])]


def gate(*args):
    shutil.rmtree(SCRATCH / "out", ignore_errors=True)
    run = subprocess.run([sys.executable, "-B", str(GATE), "--repo", str(REPO), "--work", str(SCRATCH / "work"),
                          "--out", str(SCRATCH / "out"), *args], capture_output=True, text=True, encoding="utf-8")
    report = SCRATCH / "out" / "report.md"
    lines = report.read_text(encoding="utf-8").split("\n") if report.is_file() else []
    found = []
    for line in lines:
        if line.startswith("- "):
            found.append(line[2:])
        elif line.startswith("  ") and found:
            found[-1] += "\n" + line[2:]
    return run.returncode, found, run.stdout + run.stderr


commit(REPO, {"src/a.cpp": "int f() {\n  return 1;\n}\nint g() {\n  return 1;\n}\nint h() {\n  return 2;\n}\n",
              "tools/x.py": "a = 1\nb = 2\nc = 3\nd = 4\ndef f():\n    return 5\n"})
errors = Errors()
for log, want in (("row 3: pickygit ran over 60 s\n", "killed by timeout"), ("row 3: pickygit failed\n", "killed by tests")):
    got = verdict(8, log, "")[0]
    if got != want:
        errors.append(f"a failing test that printed {log!r} counts as {got}, want {want}")
for name, parts, allow, code, errs, counts, tail in JOINS:
    shutil.rmtree(SCRATCH / "join", ignore_errors=True)
    for i, p in enumerate(parts):
        (SCRATCH / "join" / f"mutants-{i}").mkdir(parents=True)
        (SCRATCH / "join" / f"mutants-{i}" / "mutants.json").write_text(json.dumps(p), encoding="utf-8")
    (SCRATCH / "allow.txt").write_text("".join(row + "\n" for row in allow), encoding="utf-8")
    got = gate("--join", str(SCRATCH / "join"), "--allow", str(SCRATCH / "allow.txt"))
    linux = sum(not p["windows"] for p in parts)
    want = errs + [TOTAL.format(linux, len(parts) - linux, sum(len(p["results"]) for p in parts), counts)]
    want += [p["what"] for p in parts] + tail
    if got[0] != code or got[1] != want:
        errors.append(f"join, {name}: exit {got[0]}, want {code}\ngot  {got[1]}\nwant {want}\n{got[2]}")
for name, text, want in PROOFS:
    (SCRATCH / "proofs.txt").write_text(text, encoding="utf-8")
    got = gate("--proofs", str(SCRATCH / "proofs.txt"))
    if got[0] != 1 or got[1] != want:
        errors.append(f"proofs, {name}: exit {got[0]}, want 1\ngot  {got[1]}\nwant {want}\n{got[2]}")
(SCRATCH / "allow.txt").write_text(f"{UNUSED}\n", encoding="utf-8")
got = gate("--join", str(SCRATCH / "join"), "--allow", str(SCRATCH / "allow.txt"))
want = ["gate error: ValueError: allow.txt: no line defines the reason @dead"]
if got[0] != 1 or got[1] != want:
    errors.append(f"a row with a reason no line defines: exit {got[0]}, want 1\ngot  {got[1]}\nwant {want}\n{got[2]}")
got = gate("--only", "scan,mutants", "--base", "HEAD")
if got[0] != 1 or "\nFAIL scan (" not in "\n" + got[2] or "\nPASS mutants (" not in got[2]:
    errors.append(f"a failed scan beside a passed mutants section: exit {got[0]}, want 1\n{got[2]}")
(SCRATCH / "allow.txt").write_text(ROW + "\n", encoding="utf-8")
got = gate("--only", "mutants", "--windows", "--mutants", "full", "--allow", str(SCRATCH / "allow.txt"))
want = ["gate error: ValueError: a windows: row must be on tools/lint.cmake: src/a.cpp | return 1;"]
if got[0] != 1 or got[1] != want:
    errors.append(f"a windows: row on src/: exit {got[0]}, want 1\ngot  {got[1]}\nwant {want}\n{got[2]}")
commit(REPO, {"src/x_windows.cpp": "int f(int a) {\n  return a < 4;\n}\nint g(int a) {\n  return a < 4;\n}\n",
              "tools/lint.cmake": "message(STATUS wrong)\n"})
for name, allow, want in WINDOWS_LISTS:
    (SCRATCH / "allow.txt").write_text("".join(row + "\n" for row in allow), encoding="utf-8")
    got = gate("--windows", "--list", "--mutants", "full", "--allow", str(SCRATCH / "allow.txt"))
    if got[0] != 0 or got[2].split("\n") != want + [""]:
        errors.append(f"the Windows job's mutants, {name}: exit {got[0]}\ngot  {got[2].split(chr(10))}\nwant {want}")
sys.exit(1 if errors else 0)
