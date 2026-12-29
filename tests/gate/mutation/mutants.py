import json
import math
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from fixture import commit as commit_text
from fixture import Errors, fresh, git, stubbed

GATE = Path(sys.argv[1]) / "gate.py"
SCRATCH = Path(sys.argv[2])
REPO = fresh(SCRATCH)
FAKE = (Path(__file__).resolve().parent / "fake.py").read_text(encoding="utf-8")
MODE = sys.argv[3]
HEAD = [sys.executable, "-B", str(stubbed(SCRATCH, FAKE) / "launch.py"), str(SCRATCH / "fake"), str(GATE.parent)] if MODE == "stub" else [
    sys.executable, "-B", str(GATE)]
PRESETS = ('{"version": 6, "configurePresets": [{"name": "check", "generator": "Ninja", "binaryDir": "build/check",'
           ' "cacheVariables": {"CMAKE_BUILD_TYPE": "Debug"}}], "buildPresets": [{"name": "check", "configurePreset": "check"}]}')
FILES = {
    "CMakePresets.json": [PRESETS],
    "CMakeLists.txt": ["cmake_minimum_required(VERSION 3.29)", "project(fixture LANGUAGES CXX)",
                       "set(CMAKE_CXX_STANDARD 17)", "enable_testing()", "if(MSVC)", "  add_compile_options(/W4 /WX)",
                       "else()", "  add_compile_options(-Wall -Werror=unused-variable)", "endif()",
                       "add_executable(calc_test tests/calc_test.cpp src/calc.cpp src/twin/half.cpp)",
                       "add_test(NAME unit COMMAND calc_test)",
                       "add_executable(pickygit_unit tests/unit/twin/half_test.cpp src/twin/half.cpp)",
                       "add_test(NAME unit.twin.half COMMAND pickygit_unit)",
                       "add_executable(grow_test tests/grow_test.cpp)", "add_test(NAME grow COMMAND grow_test)",
                       "add_test(NAME nap COMMAND ${CMAKE_COMMAND} -E sleep 1)",
                       "add_test(NAME gate.probe COMMAND ${CMAKE_COMMAND} -P ${PROJECT_SOURCE_DIR}/tests/gate/probe.cmake)",
                       "add_test(NAME lint.loop COMMAND ${CMAKE_COMMAND} -P ${PROJECT_SOURCE_DIR}/tools/lint.cmake)",
                       "set_tests_properties(lint.loop PROPERTIES LABELS quick)",
                       "add_test(NAME lint.nap COMMAND ${CMAKE_COMMAND} -E sleep 1)"],
    "tests/gate/probe.cmake": ["cmake_minimum_required(VERSION 3.29)", "set(ok 1)", "if(NOT ok)", "  message(FATAL_ERROR wrong)",
                               "endif()"],
    "tests/grow_test.cpp": ["#include <vector>", "int main() {", "  std::vector<std::vector<char>> kept;",
                            "  for (int i = 0; i < 4; ++i) {", "    kept.emplace_back(1 << 20, 'x');", "  }",
                            "  return kept.back().front() == 'x' ? 0 : 1;", "}"],
    "tests/calc_test.cpp": ["int add(int a, int b);", "int third(int a);", "int main() {",
                            "  return add(2, 3) == 5 && third(9) == 3 ? 0 : 1;", "}"],
    "tests/unit/twin/half_test.cpp": ["int half(int a);", "int main() {", "  return half(8) == 4 ? 0 : 1;", "}"],
    "src/twin/half.cpp": ["int half(int a) {", "  return a >> 1;", "}", "int third(int a) {", "  return a / 3 + 0;", "}",
                          "int quarter(int a) {", "  return a >> 2;", "}"],
    "src/calc.cpp": ["int add(int a, int b) {", "  return b + a;", "}", "int twice(int a) {", "  return a;", "}"],
    "tools/lint.cmake": ["cmake_minimum_required(VERSION 3.29)", "set(n 0)", "while(n LESS 3)", '  math(EXPR n "${n}+1")',
                         "endwhile()", "if(NOT n EQUAL 3)", "  message(FATAL_ERROR wrong)", "endif()"],
}
CHANGES = {
    "src/calc.cpp": ["int add(int a, int b) {", "  return a + b;", "}", "int twice(int a) {", "  return a + a;", "}",
                     "static_assert(sizeof(char) == 1);"],
    "src/twin/half.cpp": ["int half(int a) {", "  return a / 2;", "}", "int third(int a) {", "  return a / 3;", "}",
                          "int quarter(int a) {", "  return a / 4;", "}"],
    "tools/lint.cmake": ["cmake_minimum_required(VERSION 3.29)", "set(n 0)", "while(n LESS 3)", "  math(EXPR n ${n}+1)",
                         "endwhile()", "if(NOT n EQUAL 3)", "  message(FATAL_ERROR wrong)", "endif()"],
}
ASSERT = "static_assert(sizeof(char) == 1);"
MATH = "  math(EXPR n ${n}+1)"
WANT = [
    ["src/calc.cpp", 2, "  return a + b;", "  return a - b;", "killed by tests"],
    ["src/calc.cpp", 5, "  return a + a;", "  return a - a;", "SURVIVED"],
    ["src/calc.cpp", 7, ASSERT, None, "SURVIVED"],
    ["src/calc.cpp", 7, ASSERT, "static_assert(sizeof(char) != 1);", "killed by build"],
    ["src/calc.cpp", 7, ASSERT, "static_assert(sizeof(char) == 0);", "killed by build"],
    ["src/calc.cpp", 7, ASSERT, "static_assert(sizeof(char) == 2);", "killed by build"],
    ["src/twin/half.cpp", 2, "  return a / 2;", "  return a / 1;", "killed by tests"],
    ["src/twin/half.cpp", 2, "  return a / 2;", "  return a / 3;", "killed by tests"],
    ["src/twin/half.cpp", 5, "  return a / 3;", "  return a / 2;", "killed by tests"],
    ["src/twin/half.cpp", 5, "  return a / 3;", "  return a / 4;", "killed by tests"],
    ["src/twin/half.cpp", 8, "  return a / 4;", "  return a / 3;", "SURVIVED"],
    ["src/twin/half.cpp", 8, "  return a / 4;", "  return a / 5;", "SURVIVED"],
    ["tools/lint.cmake", 4, MATH, None, "killed by timeout"],
    ["tools/lint.cmake", 4, MATH, "  math(EXPR n ${n}+0)", "killed by timeout"],
    ["tools/lint.cmake", 4, MATH, "  math(EXPR n ${n}+2)", "killed by tests"],
]

KILLED = ["add subtracts\tsrc/calc.cpp\treturn a + b;\treturn a - b;",
          "lint never ends\ttools/lint.cmake\tmath(EXPR n ${n}+1)\t(line deleted)",
          "unused variable\tsrc/calc.cpp\tint twice(int a) {\tint twice(int a) { int unused;",
          "gate probe fails\ttests/gate/probe.cmake\tset(ok 1)\tset(ok 0)",
          "gate probe with src\ttests/gate/probe.cmake\tset(ok 1)\tset(ok 0)",
          "gate probe with src\tsrc/calc.cpp\tint add(int a, int b) {\tint add(const int a, const int b) {",
          "gate probe with lint\ttests/gate/probe.cmake\tset(ok 1)\tset(ok 0)",
          "gate probe with lint\ttools/lint.cmake\tmessage(FATAL_ERROR wrong)\tmessage(FATAL_ERROR \"wrong\")"]
if not (MODE == "build" and sys.platform == "darwin"):
    KILLED.insert(3, "unbounded growth\ttests/grow_test.cpp\tfor (int i = 0; i < 4; ++i) {\tfor (int i = 0; i >= 0; ++i) {")
PROOFS = {"add subtracts": "killed by tests; failed unit", "lint never ends": "killed by timeout: lint.loop ran over 2 s",
          "unused variable": "killed by build (warning)", "gate probe fails": "killed by tests; failed gate.probe",
          "gate probe with src": "killed by tests; failed gate.probe", "gate probe with lint": "killed by tests; failed gate.probe",
          "unbounded growth": "killed by tests; failed grow", "twice is once": "SURVIVED", "no semicolon": "does not build with warnings allowed, so it proves nothing",
          "cmake broken": "does not build with warnings allowed, so it proves nothing",
          "mixed": "does not build with warnings allowed, so it proves nothing",
          "lint typo": "tools/lint.cmake does not parse, so it proves nothing"}
RUNS = [("killed", KILLED, 0), ("survivor", KILLED[:1] + ["twice is once\tsrc/calc.cpp\treturn a + a;\treturn a;"], 1),
        ("malformed", ["cmake broken\tCMakeLists.txt\tenable_testing()\tmessage(FATAL_ERROR broken)", KILLED[2], KILLED[0],
                       "mixed\tsrc/calc.cpp\treturn a + b;\treturn a + b", "mixed\ttools/lint.cmake\tmath(EXPR n ${n}+1)\tmath(EXPR n ${n}+2)",
                       "no semicolon\tsrc/calc.cpp\treturn a + b;\treturn a + b", "lint typo\ttools/lint.cmake\tendwhile()\tendwhile("], 1)]
WINDOWS_ROW = "tools/lint.cmake\tmessage(FATAL_ERROR wrong)\tmessage(FATAL_ERROR \"wrong\")\twindows: only Windows can tell it apart"
WINDOWS_KILLED = "tools/lint.cmake\tmath(EXPR n ${n}+1)\tmath(EXPR n ${n}+2)\twindows: only Windows can tell it apart"


def commit(files, message):
    return commit_text(REPO, {rel: "\n".join(lines) + "\n" for rel, lines in files.items()}, message)


def gate(*args):
    return subprocess.run([*HEAD, "--repo", str(REPO), "--work", str(SCRATCH / "work"), "--out", str(SCRATCH / "out"), *args],
                          capture_output=True, text=True, env=dict(os.environ, GATE_MEMORY_MB="512"))


base = commit(FILES, "base")
commit(CHANGES, "change")
errors = Errors()
run = gate("--only", "mutants", "--base", base, "--time-floor", "2", "--workers", "1")
results = SCRATCH / "out" / "mutants.json"
done = json.loads(results.read_text(encoding="utf-8"))["results"] if results.is_file() else []
got = [[x["file"], x["line"], x["old"], x["new"], x["outcome"]] for x in done] if done else None
limits = [(x["file"], x["test"], x["limit"], x["clean"]) for x in done if x["limit"] != max(2, math.ceil(3 * x["clean"]))
          or (x["outcome"] != "killed by timeout" and x["clean"] < 1)]
if limits:
    errors.append(f"limits are not max(2, ceil(3 * clean)) of one test, or a verdict without a timeout names a test "
                  f"other than the slowest, a 1 s nap: {limits}")
over = [(x["test"], x["limit"]) for x in done if x["outcome"] == "killed by timeout"]
if over != [("lint.loop", 2)] * 2:
    errors.append(f"a hung lint.loop must be killed after its own limit of 2 s, not after lint.nap's: got {over}")
if run.returncode != 1 or got != WANT:
    report = (SCRATCH / "out" / "report.md").read_text(encoding="utf-8") if (SCRATCH / "out" / "report.md").is_file() else ""
    errors.append(f"mutation run: exit {run.returncode}, want 1\n{run.stdout}{run.stderr}{report}\ngot  {got}\nwant {WANT}")
elif "SURVIVED src/calc.cpp:5" not in run.stdout or "killed by timeout: lint.loop ran over 2 s" not in run.stdout:
    errors.append(f"the report does not name the survivor and the timeout kills:\n{run.stdout}")
else:
    slow = {x["file"]: (x["test"], x["clean"], x["limit"]) for x in done if x["outcome"] != "killed by timeout"}
    what = (f"changed lines since {base[:7]}, shard 1/1" + "".join(
        f"; clean run of {s}: each test may take 3 times its own clean run, at least 2 s; the slowest, {slow[rel][0]}, "
        f"took {slow[rel][1]} s, so {slow[rel][2]} s" for s, rel in ((r"-E ^(lint|gate)\.", "src/calc.cpp"), (r"-R ^lint\.", "tools/lint.cmake"))))
    listed = "\n".join(f"{c:17} {f}:{n}\n    - {o.strip()}\n    + {(w or '(line deleted)').strip()}" for f, n, o, w, c in WANT)
    saved = json.loads(results.read_text(encoding="utf-8"))
    if (saved["what"], saved["shard"], saved["windows"]) != (what, [1, 1], False):
        errors.append(f"mutants.json says {saved['what']!r}, shard {saved['shard']}, windows {saved['windows']}; want {what!r}, [1, 1], False")
    if (SCRATCH / "out" / "mutants.txt").read_text(encoding="utf-8") != listed:
        errors.append(f"mutants.txt:\n{(SCRATCH / 'out' / 'mutants.txt').read_text(encoding='utf-8')}\nwant\n{listed}")
for name, programs, code in RUNS:
    (SCRATCH / f"{name}.txt").write_text("\n".join(programs) + "\n", encoding="utf-8")
    run = gate("--proofs", str(SCRATCH / f"{name}.txt"), "--time-floor", "2")
    lines = [x for x in run.stdout.split("\n") if x.startswith("- ") and "clean run" not in x]
    want = [f"- {name}: {PROOFS[name]}" for name in dict.fromkeys(p.split("\t")[0] for p in programs)]
    if run.returncode != code or [x[: len(w)] for x, w in zip(lines, want)] != want or len(lines) != len(want):
        errors.append(f"proofs with {name}: exit {run.returncode}, want {code}\n{run.stdout}{run.stderr}\nwant lines starting {want}")
every = gate("--mutants", "full", "--list").stdout.split("\n")[:-1]
if len(every) < 15:
    errors.append(f"full listing has {len(every)} mutants, want at least 15")
for count in range(1, 6):
    parts = [gate("--mutants", "full", "--list", "--shard", f"{index}/{count}").stdout.split("\n")[:-1]
             for index in range(1, count + 1)]
    merged = [m for part in parts for m in part]
    if sorted(merged) != sorted(every):
        errors.append(f"{count} shards: {parts} do not cover {every} exactly once")
DEAD = "src/calc.cpp\treturn gone;\treturn 0;\tequivalent: nothing reads it"
STALE = "- stale allow row, it excuses no surviving mutant: src/calc.cpp | return gone; -> return 0;"
(SCRATCH / "rows.txt").write_text(DEAD + "\n", encoding="utf-8")
for extra, want in ((["--mutants", "full"], True), (["--mutants", "full", "--shard", "1/2"], False), (["--base", base], False)):
    run = gate("--only", "mutants", *extra, "--allow", str(SCRATCH / "rows.txt"), "--time-floor", "2", "--workers", "1")
    if (STALE in run.stdout.split("\n")) != want:
        errors.append(f"a row that matches no mutant, run with {extra}: stale line shown is {not want}\n{run.stdout}{run.stderr}")
(SCRATCH / "rows.txt").write_text(WINDOWS_ROW + "\n", encoding="utf-8")
run = gate("--only", "mutants", "--windows", "--mutants", "full", "--allow", str(SCRATCH / "rows.txt"), "--time-floor", "2")
if run.returncode != 1 or "- SURVIVED (a windows: row, which this job must kill) tools/lint.cmake:7" not in run.stdout.split("\n"):
    errors.append(f"a windows: row that survives the Windows job: exit {run.returncode}, want 1\n{run.stdout}{run.stderr}")
(SCRATCH / "rows.txt").write_text(WINDOWS_KILLED + "\n", encoding="utf-8")
results.unlink(missing_ok=True)
run = gate("--only", "mutants", "--windows", "--mutants", "full", "--allow", str(SCRATCH / "rows.txt"), "--time-floor", "2")
done = json.loads(results.read_text(encoding="utf-8"))["results"] if results.is_file() else []
if run.returncode != 0 or [(x["file"], x["line"], x["new"], x["outcome"], x["row"]) for x in done] != [
        ("tools/lint.cmake", 4, "  math(EXPR n ${n}+2)", "killed by tests", True)]:
    errors.append(f"a windows: row that a lint test kills: exit {run.returncode}, want 0, results {done}\n{run.stdout}{run.stderr}")
if MODE == "stub":
    (SCRATCH / "crlf.txt").write_text(KILLED[0] + "\n", encoding="utf-8")
    lone = "int add(int a, int b) {\r\n  return a + b;\r\n}\rint twice(int a) {\r\n  return a + a;\r\n}\r\n"
    (REPO / "src/calc.cpp").write_bytes(lone.encode())
    git(REPO, "commit", "-q", "-a", "-m", "carriage returns")
    gate("--proofs", str(SCRATCH / "crlf.txt"), "--time-floor", "2")
    left = (SCRATCH / "work" / "proofs" / "src/calc.cpp").read_bytes()
    if left != lone.encode():
        errors.append(f"after a proofs run the edited file holds {left!r}, want {lone.encode()!r}")
    commit({"CMakeLists.txt": [*FILES["CMakeLists.txt"], "set(NOTARGETS 1)"]}, "no targets")
    run = gate("--proofs", str(SCRATCH / "crlf.txt"), "--time-floor", "2")
    want = "- gate error: RuntimeError: ninja cannot list the targets:"
    if run.returncode != 1 or want not in run.stdout.split("\n"):
        errors.append(f"a failing ninja: exit {run.returncode}, want 1 and the line {want}\n{run.stdout}{run.stderr}")
    commit({"CMakeLists.txt": FILES["CMakeLists.txt"], "src/calc.cpp": CHANGES["src/calc.cpp"]}, "targets again")
commit({"tests/calc_test.cpp": ["int add(int a, int b);", "int main() {", "  return add(2, 3) == 6 ? 0 : 1;", "}"]}, "broken")
run = gate("--only", "mutants", "--base", base, "--time-floor", "2", "--workers", "1")
broken = "- gate error: RuntimeError: the unmutated tests fail (-E ^(lint|gate)\\.), so no mutant can be judged:"
if run.returncode != 1 or broken not in run.stdout.split("\n"):
    errors.append(f"a failing clean run: exit {run.returncode}, want 1 and the line {broken}\n{run.stdout}{run.stderr}")
sys.exit(1 if errors else 0)
