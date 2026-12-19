import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

GATE = Path(sys.argv[1]) / "gate.py"
SCRATCH = Path(sys.argv[2])
REPO = SCRATCH / "repo"
ENV = dict(os.environ, GIT_AUTHOR_NAME="g", GIT_AUTHOR_EMAIL="g@g", GIT_COMMITTER_NAME="g", GIT_COMMITTER_EMAIL="g@g")
PRESETS = ('{"version": 6, "configurePresets": [{"name": "check", "generator": "Ninja", "binaryDir": "build/check",'
           ' "cacheVariables": {"CMAKE_BUILD_TYPE": "Debug"}}], "buildPresets": [{"name": "check", "configurePreset": "check"}]}')
FILES = {
    "CMakePresets.json": [PRESETS],
    "CMakeLists.txt": ["cmake_minimum_required(VERSION 3.29)", "project(fixture LANGUAGES CXX)",
                       "set(CMAKE_CXX_STANDARD 17)", "enable_testing()",
                       "add_executable(calc_test tests/calc_test.cpp src/calc.cpp)", "add_test(NAME unit COMMAND calc_test)",
                       "add_test(NAME lint.loop COMMAND ${CMAKE_COMMAND} -P ${PROJECT_SOURCE_DIR}/tools/lint.cmake)"],
    "tests/calc_test.cpp": ["int add(int a, int b);", "int main() {", "  return add(2, 3) == 5 ? 0 : 1;", "}"],
    "src/calc.cpp": ["int add(int a, int b) {", "  return b + a;", "}", "int twice(int a) {", "  return a;", "}"],
    "tools/lint.cmake": ["cmake_minimum_required(VERSION 3.29)", "set(n 0)", "while(n LESS 3)", '  math(EXPR n "${n}+1")',
                         "endwhile()", "if(NOT n EQUAL 3)", "  message(FATAL_ERROR wrong)", "endif()"],
}
CHANGES = {
    "src/calc.cpp": ["int add(int a, int b) {", "  return a + b;", "}", "int twice(int a) {", "  return a + a;", "}",
                     "static_assert(sizeof(char) == 1);"],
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
    ["tools/lint.cmake", 4, MATH, None, "killed by timeout"],
    ["tools/lint.cmake", 4, MATH, "  math(EXPR n ${n}+0)", "killed by timeout"],
    ["tools/lint.cmake", 4, MATH, "  math(EXPR n ${n}+2)", "killed by tests"],
]

KILLED = ["add subtracts | src/calc.cpp | return a + b; | return a - b;",
          "lint never ends | tools/lint.cmake | math(EXPR n ${n}+1) | math(EXPR n ${n}+0)"]
SURVIVOR = ["twice is once | src/calc.cpp | return a + a; | return a;"]
PROOFS = ["- add subtracts: killed by tests; failed unit", "- lint never ends: killed by timeout after ",
          "- twice is once: SURVIVED"]


def git(*args):
    return subprocess.run(["git", "-C", str(REPO), *args], env=ENV, check=True, capture_output=True, text=True).stdout.strip()


def commit(files, message):
    for rel, lines in files.items():
        (REPO / rel).parent.mkdir(parents=True, exist_ok=True)
        (REPO / rel).write_text("\n".join(lines) + "\n", encoding="utf-8", newline="")
    git("add", "-A")
    git("commit", "-q", "-m", message)
    return git("rev-parse", "HEAD")


def gate(*args):
    return subprocess.run([sys.executable, str(GATE), "--repo", str(REPO), "--work", str(SCRATCH / "work"),
                           "--out", str(SCRATCH / "out"), *args], capture_output=True, text=True)


shutil.rmtree(SCRATCH, ignore_errors=True)
REPO.mkdir(parents=True)
git("init", "-q", "-b", "main")
base = commit(FILES, "base")
commit(CHANGES, "change")
errors = []
run = gate("--only", "mutants", "--base", base, "--time-floor", "5", "--workers", "1")
results = SCRATCH / "out" / "mutants.json"
got = [[x["file"], x["line"], x["old"], x["new"], x["outcome"]]
       for x in json.loads(results.read_text(encoding="utf-8"))["results"]] if results.is_file() else None
if run.returncode != 1 or got != WANT:
    report = (SCRATCH / "out" / "report.md").read_text(encoding="utf-8") if (SCRATCH / "out" / "report.md").is_file() else ""
    errors.append(f"mutation run: exit {run.returncode}, want 1\n{run.stdout}{run.stderr}{report}\ngot  {got}\nwant {WANT}")
elif "SURVIVED src/calc.cpp:5" not in run.stdout or "killed by timeout after " not in run.stdout:
    errors.append(f"the report does not name the survivor and the timeout kills:\n{run.stdout}")
for name, programs, code in [("killed", KILLED, 0), ("survivor", KILLED + SURVIVOR, 1)]:
    (SCRATCH / f"{name}.txt").write_text("\n".join(programs) + "\n", encoding="utf-8")
    run = gate("--proofs", str(SCRATCH / f"{name}.txt"), "--time-floor", "5")
    lines = sorted(x for x in run.stdout.split("\n") if x.startswith("- ") and "clean run" not in x)
    want = sorted(PROOFS[: len(programs)])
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
print("\n".join(errors))
sys.exit(1 if errors else 0)
