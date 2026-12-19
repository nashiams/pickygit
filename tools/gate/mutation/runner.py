import contextlib
import math
import os
import queue
import re
import threading
import time
from concurrent.futures import ThreadPoolExecutor

from mutation.listing import LINT
from tree import export, run, tail

OPTIMIZER_WARNINGS = ("maybe-uninitialized", "array-bounds", "stringop-overflow", "stringop-overread", "stringop-truncation",
                      "dangling-pointer", "use-after-free", "restrict", "free-nonheap-object", "null-dereference")
FAST = ["-DCMAKE_CXX_CLANG_TIDY=", "-DPICKYGIT_SANITIZE=OFF",
        "-DCMAKE_CXX_FLAGS_DEBUG=-g -O1 " + " ".join(f"-Wno-error={w}" for w in OPTIMIZER_WARNINGS)]
WINDOWS = ["-DCMAKE_CXX_CLANG_TIDY="]


def prepare(repo, d):
    export(repo, "HEAD", d)
    rc, out, err = run(["cmake", "--preset", "check", *(WINDOWS if os.name == "nt" else FAST)], cwd=d, timeout=1800)
    if rc == 0:
        rc, out, err = run(["cmake", "--build", "--preset", "check"], cwd=d, timeout=3600)
    if rc != 0:
        raise RuntimeError("the mutation build failed:\n" + tail(out + err, 30))
    rc, out, _ = run(["ninja", "-C", "build/check", "-t", "targets", "all"], cwd=d)
    return [t.split(":")[0] for t in out.split("\n") if "_EXECUTABLE_LINKER" in t]


def resolve(root, rel, old, new):
    lines = (root / rel).read_text(encoding="utf-8", errors="replace").split("\n")
    at = [i for i, x in enumerate(lines) if x.strip() == old]
    if len(at) != 1:
        raise ValueError(f"{rel}: a row must match exactly one line, it matches {len(at)}: {old}")
    line = lines[at[0]]
    return rel, at[0], line[:len(line) - len(line.lstrip())] + new if new else None


@contextlib.contextmanager
def edited(d, edits):
    originals = {}
    try:
        for rel, no, new in sorted(edits, key=lambda e: (e[0], -e[1])):
            p = d / rel
            originals.setdefault(rel, p.read_text(encoding="utf-8", errors="replace"))
            lines = p.read_text(encoding="utf-8", errors="replace").split("\n")
            if new is None:
                del lines[no]
            else:
                lines[no] = new
            p.write_text(encoding="utf-8", newline="", data="\n".join(lines))
        yield
    finally:
        for rel, text in originals.items():
            (d / rel).write_text(encoding="utf-8", newline="", data=text)


def tests_for(edits):
    lint = {rel == LINT for rel, _, _ in edits}
    return ("-R", r"^lint\.") if lint == {True} else ("-E", r"^(lint|gate)\.") if lint == {False} else ("-E", r"^gate\.")


def ctest(d, selection, limit, stop):
    return run(["ctest", "--test-dir", "build/check", "--timeout", str(limit), "-j", "2", "--output-on-failure",
                *(["--stop-on-failure"] if stop else []), *selection], cwd=d, timeout=3600)


def calibrate(d, selections, floor):
    limits = {}
    for selection in sorted(selections):
        t0 = time.monotonic()
        rc, out, err = ctest(d, selection, 3600, False)
        clean = time.monotonic() - t0
        if rc != 0:
            raise RuntimeError(f"the unmutated tests fail ({' '.join(selection)}), so no mutant can be judged:\n" + tail(out + err, 30))
        limits[selection] = (max(floor, math.ceil(3 * clean)), round(clean, 1))
    return limits


def attempt(d, exes, edits, limits, stop):
    selection = tests_for(edits)
    with edited(d, edits):
        if any(rel != LINT for rel, _, _ in edits):
            rc, out, err = run(["ninja", "-C", "build/check", "-k", "0", *exes], cwd=d, timeout=1800)
            if rc != 0:
                return "killed by build", out + err
        rc, out, err = ctest(d, selection, limits[selection][0], stop)
    if rc == 124 or "***Timeout" in out:
        return "killed by timeout", out + err
    return ("killed by tests" if rc != 0 else "SURVIVED"), out + err


def run_mutants(repo, work, mutants, workers, floor):
    if not mutants:
        return [], {}
    dirs = [work / f"mut{i}" for i in range(max(1, min(workers, len(mutants))))]
    with ThreadPoolExecutor(len(dirs)) as pool:
        exes = list(pool.map(lambda d: prepare(repo, d), dirs))[0]
    if not exes:
        raise RuntimeError("no executables in build/check")
    limits = calibrate(dirs[0], {tests_for([m]) for m in mutants}, floor)
    todo = queue.Queue()
    for m in mutants:
        todo.put(m)
    results, lock = [], threading.Lock()

    def worker(d):
        for _ in range(len(mutants)):
            try:
                rel, no, new = todo.get_nowait()
            except queue.Empty:
                return
            old = (d / rel).read_text(encoding="utf-8", errors="replace").split("\n")[no]
            outcome = attempt(d, exes, [(rel, no, new)], limits, True)[0]
            with lock:
                results.append([rel, no + 1, old, new, outcome, *limits[tests_for([(rel, no, new)])]])

    with ThreadPoolExecutor(len(dirs)) as pool:
        list(pool.map(worker, dirs))
    return sorted(results, key=lambda r: (r[0], r[1], r[3] or "")), limits


def failures(d, log):
    tests = re.findall(r"(?m)^\s*\d+ - (\S+) \(([^)]+)\)\s*$", log)
    root = str(d.resolve()).replace("\\", "/").rstrip("/") + "/"
    where = re.findall(r"(?m)^(\S+?:\d+): ERROR:|CMake Error at (\S+?:\d+)", log.replace("\\", "/"))
    at = list(dict.fromkeys(re.sub(r"^(\.\./)+", "", (a or b).replace(root, "")) for a, b in where))
    cases = list(dict.fromkeys(re.findall(r"(?m)^TEST CASE:\s+(.*?)\s*$", log)))
    return [f"{name} ({why})" for name, why in tests], at, cases


def run_proofs(repo, work, programs, floor):
    d = work / "proofs"
    exes = prepare(repo, d)
    edits = {name: [resolve(d, *row) for row in rows] for name, rows in programs.items()}
    limits = calibrate(d, {tests_for(e) for e in edits.values()}, floor)
    lines = [f"clean run of {' '.join(s)}: {clean} s, so each test may take {limit} s" for s, (limit, clean) in limits.items()]
    survived = 0
    for name, program in edits.items():
        outcome, log = attempt(d, exes, program, limits, False)
        if outcome == "SURVIVED":
            survived += 1
            lines.append(f"{name}: SURVIVED")
            continue
        tests, at, cases = failures(d, log)
        limit = f" after {limits[tests_for(program)][0]} s per test" if outcome == "killed by timeout" else ""
        lines.append(f"{name}: {outcome}{limit}" + (f"; failed {', '.join(tests)}" if tests else "")
                     + (f"; test lines {', '.join(at)}" if at else "") + (f"; test cases {', '.join(cases)}" if cases else "")
                     + ("\n" + tail(log, 15) if outcome == "killed by build" else ""))
    return survived == 0, lines
