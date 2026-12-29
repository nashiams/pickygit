import os
import re
import time
from pathlib import Path

EXES = ["calc_test", "grow_test", "pickygit_unit"]
NAMES = ["unit", "unit.twin.half", "nap", "gate.probe", "lint.loop", "lint.nap", "grow"]
WARNINGS = ["maybe-uninitialized", "array-bounds", "stringop-overflow", "stringop-overread", "stringop-truncation", "dangling-pointer",
            "use-after-free", "restrict", "free-nonheap-object", "null-dereference"]
POSIX = ["-DCMAKE_CXX_CLANG_TIDY=", "-DPICKYGIT_SANITIZE=OFF", "-DCMAKE_CXX_FLAGS_DEBUG=-g -O1 "]
CHECK = ["-DCMAKE_CXX_CLANG_TIDY="] if os.name == "nt" else POSIX[:2] + [POSIX[2] + " ".join(f"-Wno-error={w}" for w in WARNINGS)]
LAX = ["-DCMAKE_CXX_CLANG_TIDY="] if os.name == "nt" else POSIX[:2] + [POSIX[2] + "-w"]


def text(d, rel):
    return (d / rel).read_text(encoding="utf-8") if (d / rel).is_file() else ""


def broken(d):
    return "FATAL_ERROR broken" in text(d, "CMakeLists.txt")


def compiled(d):
    code = [x.strip() for x in text(d, "src/calc.cpp").split("\n")]
    error = any(x.startswith("return") and not x.endswith(";") for x in code)
    error = error or any(x.startswith("static_assert") and x != "static_assert(sizeof(char) == 1);" for x in code)
    return error, any("int unused;" in x for x in code)


def snapshot(d):
    for rel in ("src/calc.cpp", "src/twin/half.cpp", "tests/calc_test.cpp", "tests/grow_test.cpp"):
        (d / "build/check" / Path(rel).name).write_text(text(d, rel), encoding="utf-8")


def outcome(d, name, limit):
    calc = [x.strip() for x in text(d, "build/check/calc.cpp").split("\n")]
    step = [x.strip() for x in text(d, "tools/lint.cmake").split("\n") if x.strip().startswith("math(")]
    half = [x.strip() for x in text(d, "build/check/half.cpp").split("\n")]
    if name == "unit.twin.half":
        return "Passed" if half[1:2] == ["return a / 2;"] else "Failed"
    if name == "unit":
        tested = "== 5" in text(d, "build/check/calc_test.cpp") and half[4:5] == ["return a / 3;"]
        return "Passed" if calc[1:2] in (["return a + b;"], ["return b + a;"]) and tested else "Failed"
    if name in ("nap", "lint.nap"):
        time.sleep(1.05)
        return "Passed" if limit > 1.05 else "***Timeout"
    if name == "grow":
        return "Passed" if "i < 4" in text(d, "build/check/grow_test.cpp") else "Failed"
    if name == "gate.probe":
        return "Passed" if "set(ok 1)" in text(d, "tests/gate/probe.cmake") else "Failed"
    if not step or step[0].endswith("+0)"):
        return "***Timeout" if limit < 3 else "Passed"
    return "Passed" if step[0] == "math(EXPR n ${n}+1)" else "Failed"


def cmake(d, args, env):
    if args[:1] == ["-P"]:
        bad = [no for no, x in enumerate(Path(args[1]).read_text(encoding="utf-8").split("\n"), 1) if x.count("(") != x.count(")")]
        return (1, f"CMake Error at parse.cmake:{bad[0]}: Parse error", "") if bad else (0, "", "")
    if args[:2] == ["--preset", "check"]:
        lax = args[2:4] == ["-B", "build/lax"]
        out = d / ("build/lax" if lax else "build/check")
        out.mkdir(parents=True, exist_ok=True)
        if args[4 if lax else 2:] != (LAX if lax else CHECK):
            return 1, f"cmake: unexpected flags {args}", ""
        if broken(d):
            return 1, "CMake Error at CMakeLists.txt:4 (message): broken", ""
        (out / "build.ninja").write_text("", encoding="utf-8")
        return 0, "", ""
    if args == ["--build", "--preset", "check"] and not any(compiled(d)):
        snapshot(d)
        return 0, "", ""
    return 1, f"cmake: cannot {args}", ""


def ninja(d, args, env):
    if args == ["-C", "build/check", "-t", "targets", "all"]:
        if "NOTARGETS" in text(d, "CMakeLists.txt"):
            return 1, "", "ninja: error: no targets"
        return 0, "".join(f"{exe}: CXX_EXECUTABLE_LINKER__{exe}_Debug\n" for exe in EXES) + "all: phony\n", ""
    lax = args[:2] == ["-C", "build/lax"]
    if args[2:] not in (["-k", "0", *EXES], ["-k", "0", EXES[-1]]) or not (d / args[1] / "build.ninja").is_file() or broken(d):
        return 1, f"ninja: cannot {args}", ""
    error, warning = compiled(d)
    if error or (warning and not (lax and (os.name != "nt" or (env or {}).get("_CL_") == "/WX-"))):
        return 1, "FAILED: calc.cpp.o\nsrc/calc.cpp:4: error: x", ""
    if not lax:
        snapshot(d)
    return 0, "", ""


def ctest(d, args, env):
    limit = float(args[args.index("--timeout") + 1])
    own = re.findall(r"(?m)^set_tests_properties\(\[==\[(\S+)\]==\] PROPERTIES TIMEOUT (\d+)\)$", text(d, "build/check/CTestTestfile.cmake"))
    rest = args[args.index("--output-on-failure") + 1:]
    stop = rest[:1] == ["--stop-on-failure"]
    rest = rest[1:] if stop else rest
    found = []
    for n in [n for n in NAMES if not rest or (re.search(rest[1], n) is not None) == (rest[0] == "-R")]:
        started = time.monotonic()
        found.append((n, outcome(d, n, float(dict(own).get(n, limit))), time.monotonic() - started))
        if stop and found[-1][1] != "Passed":
            break
    out = "".join(f"Test #{NAMES.index(n) + 1}: {n} ... {r} {s:.2f} sec\n" for n, r, s in found)
    out += "".join(f"  {NAMES.index(n) + 1} - {n} ({r.strip('*')}){'    quick' * (n == 'lint.loop')}\n" for n, r, _ in found if r != "Passed")
    return (8 if any(r != "Passed" for _, r, _ in found) else 0), out, ""


def handle(cmd, cwd, env):
    tools = {"cmake": cmake, "ninja": ninja, "ctest": ctest}
    return tools[cmd[0]](Path(cwd), cmd[1:], env) if cmd[0] in tools else None
