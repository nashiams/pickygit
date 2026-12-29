import contextlib
import math
import os
import queue
import re
import sys
import threading
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import NamedTuple

from mutation.listing import LINT, Mutant
from tree import export, read, run, tail

OPTIMIZER_WARNINGS = ("maybe-uninitialized", "array-bounds", "stringop-overflow", "stringop-overread",
                      "stringop-truncation", "dangling-pointer", "use-after-free", "restrict", "free-nonheap-object",
                      "null-dereference")
FAST = ["-DCMAKE_CXX_CLANG_TIDY=", "-DPICKYGIT_SANITIZE=OFF",
        "-DCMAKE_CXX_FLAGS_DEBUG=-g -O1 " + " ".join(f"-Wno-error={w}" for w in OPTIMIZER_WARNINGS)]
WINDOWS = ["-DCMAKE_CXX_CLANG_TIDY="]
LAX = (WINDOWS, {"_CL_": "/WX-"}) if os.name == "nt" else (FAST[:2] + ["-DCMAKE_CXX_FLAGS_DEBUG=-g -O1 -w"], {})
MALFORMED = "does not build with warnings allowed"
GATE = ("tools/gate/", "tests/gate/")
UNIT = "pickygit_unit"
MEMORY_MB = os.environ.get("GATE_MEMORY_MB", "4096" if os.name == "nt" else "3072")
CAPPED = [sys.executable, str(Path(__file__).resolve().parents[1] / "capped.py"), MEMORY_MB]
PASSED = re.compile(r"Test +#\d+: (\S+) [ .]*Passed +([\d.]+) sec")
TIMED_OUT = re.compile(r"(?m)^\s*\d+ - (\S+) \(Timeout\)\s*$")


class Result(NamedTuple):
    file: str
    line: int
    old: str
    new: str | None
    outcome: str
    test: str
    limit: int
    clean: float


def prepare(d):
    rc, out, err = run(["cmake", "--preset", "check", *(WINDOWS if os.name == "nt" else FAST)], cwd=d, timeout=1800)
    if rc == 0:
        rc, out, err = run(["cmake", "--build", "--preset", "check"], cwd=d, timeout=3600)
    if rc != 0:
        raise RuntimeError("the mutation build failed:\n" + tail(out + err, 30))
    rc, out, err = run(["ninja", "-C", "build/check", "-t", "targets", "all"], cwd=d)
    if rc != 0:
        raise RuntimeError("ninja cannot list the targets:\n" + tail(out + err, 30))
    exes = [t.split(":")[0] for t in out.split("\n") if "_EXECUTABLE_LINKER" in t]
    if not exes:
        raise RuntimeError("no executables in build/check")
    return exes


def resolve(root, rows):
    files, found = {}, []
    for rel, old, new in rows:
        if rel not in files:
            if not (root / rel).is_file():
                raise ValueError(f"{rel}: no such file")
            lines = read(root / rel).split("\n")
            spots = {}
            for i, x in enumerate(lines):
                spots.setdefault(x.strip(), []).append(i)
            files[rel] = lines, spots
        lines, spots = files[rel]
        at = spots.get(old, [])
        if len(at) != 1:
            raise ValueError(f"{rel}: a row must match exactly one line, it matches {len(at)}: {old}")
        line = lines[at[0]]
        end = "\r" if line.endswith("\r") else ""
        found.append(Mutant(rel, at[0], line[:len(line) - len(line.lstrip())] + new + end if new else None))
    return found


@contextlib.contextmanager
def edited(d, edits):
    originals = {}
    try:
        for rel, no, new in sorted(edits, key=lambda e: (e[0], -e[1])):
            p = d / rel
            originals.setdefault(rel, p.read_bytes())
            lines = read(p).split("\n")
            if new is None:
                del lines[no]
            else:
                lines[no] = new
            p.write_bytes("\n".join(lines).encode())
        yield
    finally:
        for rel, data in originals.items():
            (d / rel).write_bytes(data)


def tests_for(edits):
    kinds = {"lint" if rel == LINT else "gate" if rel.startswith(GATE) else "src" for rel, _, _ in edits}
    if kinds in ({"lint"}, {"gate"}):
        return "-R", rf"^{min(kinds)}\."
    left = [k for k in ("lint", "gate") if k not in kinds]
    return ("-E", rf"^({'|'.join(left)})\.") if left else ()


def named(selection):
    return " ".join(selection) or "every test"


def ctest(d, selection, limit, stop):
    capped = [] if selection in {("-R", rf"^{kind}\.") for kind in ("lint", "gate")} else CAPPED
    return run([*capped, "ctest", "--test-dir", "build/check", "--timeout", str(limit), "-j", "2",
                "--output-on-failure", *(["--stop-on-failure"] if stop else []), *selection], cwd=d, timeout=3600)


def calibrate(dirs, selections, floor):
    limits = {}
    for selection in sorted(selections):
        rc, out, err = ctest(dirs[0], selection, 3600, False)
        if rc != 0:
            failed = f"the unmutated tests fail ({named(selection)}), so no mutant can be judged:\n"
            raise RuntimeError(failed + tail(out + err, 30))
        clean = {name: float(seconds) for name, seconds in PASSED.findall(out)}
        if not clean:
            raise RuntimeError(f"ctest printed no test times ({named(selection)}):\n" + tail(out + err, 30))
        limits[selection] = {name: (max(floor, math.ceil(3 * seconds)), seconds) for name, seconds in clean.items()}
    bound(dirs, limits)
    return limits


def bound(dirs, limits):
    each = {}
    for tests in limits.values():
        for name, (limit, _) in tests.items():
            each[name] = max(limit, each.get(name, 0))
    rows = "".join(f"set_tests_properties([==[{name}]==] PROPERTIES TIMEOUT {limit})\n" for name, limit in sorted(each.items()))
    for d in dirs:
        with open(d / "build/check/CTestTestfile.cmake", "a", encoding="utf-8") as f:
            f.write(rows)


def longest(tests):
    return max(tests.values())[0]


def blamed(tests, log):
    over = [name for name in TIMED_OUT.findall(log) if name in tests]
    name = over[0] if over else max(tests, key=lambda n: tests[n])
    return (name, *tests[name])


def summary(selection, tests, floor):
    name, limit, clean = blamed(tests, "")
    return (f"clean run of {named(selection)}: each test may take 3 times its own clean run, at least {floor} s; "
            f"the slowest, {name}, took {clean} s, so {limit} s")


def lax_build(d, exes):
    flags, extra = LAX
    env = dict(os.environ, **extra)
    if not (d / "build/lax/build.ninja").is_file():
        configured = run(["cmake", "--preset", "check", "-B", "build/lax", *flags], cwd=d, timeout=1800, env=env)
        if configured[0] != 0:
            return configured
    return run(["ninja", "-C", "build/lax", "-k", "0", *exes], cwd=d, timeout=3600, env=env)


def own_unit(d, exes, edits):
    parts = Path(edits[0][0]).parts if len(edits) == 1 else ()
    module = parts[1] if len(parts) > 2 and parts[0] == "src" else ""
    return module if module and UNIT in exes and (d / "tests" / "unit" / module).is_dir() else ""


def first_try(d, exes, edits, limit):
    module = own_unit(d, exes, edits)
    if not module or run(["ninja", "-C", "build/check", "-k", "0", UNIT], cwd=d, timeout=1800)[0] != 0:
        return None
    rc, out, err = ctest(d, ("-R", rf"^unit\.{module}\."), limit, True)
    return (rc, out, err) if rc != 0 else None


def attempt(d, exes, edits, limits, stop, proof=False):
    selection = tests_for(edits)
    with edited(d, edits):
        early = None if proof else first_try(d, exes, edits, longest(limits[selection]))
        if early:
            return verdict(*early)
        if any(rel != LINT for rel, _, _ in edits):
            rc, out, err = run(["ninja", "-C", "build/check", "-k", "0", *exes], cwd=d, timeout=1800)
            if rc != 0 and proof:
                lax = lax_build(d, exes)
                return ("killed by build (warning)", out + err) if lax[0] == 0 else (MALFORMED, lax[1] + lax[2])
            if rc != 0:
                return "killed by build", out + err
        rc, out, err = ctest(d, selection, longest(limits[selection]), stop)
    return verdict(rc, out, err)


def verdict(rc, out, err):
    if rc == 124 or "***Timeout" in out or re.search(r"pickygit ran over \d+ s", out):
        return "killed by timeout", out + err
    return ("killed by tests" if rc != 0 else "SURVIVED"), out + err


def run_mutants(repo, work, mutants, workers, floor):
    if not mutants:
        return [], {}
    dirs = [work / f"mut{i}" for i in range(max(1, min(workers, len(mutants))))]
    for d in dirs:
        export(repo, "HEAD", d)
    with ThreadPoolExecutor(len(dirs)) as pool:
        exes = list(pool.map(prepare, dirs))[0]
    limits = calibrate(dirs, {tests_for([m]) for m in mutants}, floor)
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
            old = read(d / rel).split("\n")[no]
            outcome, log = attempt(d, exes, [(rel, no, new)], limits, stop=True)
            with lock:
                results.append(Result(rel, no + 1, old, new, outcome, *blamed(limits[tests_for([(rel, no, new)])], log)))

    with ThreadPoolExecutor(len(dirs)) as pool:
        list(pool.map(worker, dirs))
    return sorted(results, key=lambda r: (r.file, r.line, r.new or "")), limits


def failures(d, log):
    tests = re.findall(r"(?m)^\s*\d+ - (\S+) \(([^)]+)\)\s*$", log)
    root = str(d.resolve()).replace("\\", "/").rstrip("/") + "/"
    where = re.findall(r"(?m)^(\S+?:\d+): ERROR:|CMake Error at (\S+?:\d+)", log.replace("\\", "/"))
    at = list(dict.fromkeys(re.sub(r"^(\.\./)+", "", (a or b).replace(root, "")) for a, b in where))
    cases = list(dict.fromkeys(re.findall(r"(?m)^TEST CASE:\s+(.*?)\s*$", log)))
    return [f"{name} ({why})" for name, why in tests], at, cases


def malformed(d, work, program):
    twice = [spot for spot, count in Counter((rel, no) for rel, no, _ in program).items() if count > 1]
    if twice:
        return f"two rows edit {twice[0][0]}:{twice[0][1] + 1}", ""
    with edited(d, program):
        for rel in dict.fromkeys(rel for rel, _, _ in program):
            text = read(d / rel)
            if rel.endswith(".py"):
                try:
                    compile(text, rel, "exec")
                except (SyntaxError, ValueError) as e:
                    return f"{rel} does not compile", str(e)
            elif rel.endswith(".cmake"):
                (work / "parse.cmake").write_text("return()\n" + text, encoding="utf-8")
                rc, out, err = run(["cmake", "-P", str(work / "parse.cmake")], cwd=work, timeout=60)
                if rc != 0:
                    return f"{rel} does not parse", out + err
    return None


def judged(d, exes, name, program, limits):
    outcome, log = attempt(d, exes, program, limits, stop=False, proof=True)
    if outcome in ("SURVIVED", MALFORMED):
        why = "" if outcome == "SURVIVED" else ", so it proves nothing\n" + tail(log, 15)
        return False, f"{name}: {outcome}{why}"
    tests, at, cases = failures(d, log)
    test, limit, _ = blamed(limits[tests_for(program)], log)
    over = f": {test} ran over {limit} s" if outcome == "killed by timeout" else ""
    return True, (f"{name}: {outcome}{over}" + (f"; failed {', '.join(tests)}" if tests else "")
                  + (f"; test lines {', '.join(at)}" if at else "")
                  + (f"; test cases {', '.join(cases)}" if cases else "")
                  + ("\n" + tail(log, 15) if outcome.startswith("killed by build") else ""))


def run_proofs(repo, work, programs, floor):
    d = work / "proofs"
    export(repo, "HEAD", d)
    edits = {name: resolve(d, rows) for name, rows in programs.items()}
    verdicts, lines = {}, []
    for name, program in edits.items():
        bad = malformed(d, work, program)
        if bad:
            log = f"\n{tail(bad[1], 15)}" if bad[1] else ""
            verdicts[name] = (False, f"{name}: {bad[0]}, so it proves nothing{log}")
    todo = {name: program for name, program in edits.items() if name not in verdicts}
    if todo:
        exes = prepare(d)
        limits = calibrate([d], {tests_for(e) for e in todo.values()}, floor)
        lines = [summary(s, tests, floor) for s, tests in limits.items()]
        verdicts.update({name: judged(d, exes, name, program, limits) for name, program in todo.items()})
    return all(ok for ok, _ in verdicts.values()), lines + [verdicts[name][1] for name in edits]
