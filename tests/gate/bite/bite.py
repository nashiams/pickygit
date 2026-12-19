import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from fixture import Errors, calls, commit, fresh, gate, git, stubbed

TOOLS = Path(sys.argv[1])
SCRATCH = Path(sys.argv[2])
MODE = sys.argv[3]
REPO = fresh(SCRATCH)
OUT = SCRATCH / "out"
GOTO = "int gate_probe_goto{}(int n) {{\n  int i = 0;\nagain:\n  i = i + 1;\n  if (i < n) {{\n    goto again;\n  }}\n  return i;\n}}"
REC = "{0}int gate_probe_{1}(int n) {{\n  if (n <= 0) {{\n    return 0;\n  }}\n  return gate_probe_{1}(n - 1) + 1;\n}}"
LATE = "int main() {\n  return 0;\n}\n" + GOTO.format("l") + "\n"
BARE = "int gate_probe_bare(long long value) {\n  return value;\n}\nint main() {\n  return gate_probe_bare(0);\n}\n"
PRAGMA = '#pragma GCC diagnostic ignored "-W{}conversion"\n{} gate_probe_{}({} value) {{\n  return value;\n}}'
ASAN = '#include <vector>\nTEST_CASE("gate probe asan") {\n  std::vector<int> values(1, 0);\n  int* data = values.data();\n  CHECK(data[2] == 0);\n}'
UBSAN = '#include <climits>\nTEST_CASE("gate probe ubsan") {\n  volatile int big = INT_MAX;\n  int sum = big + 1;\n  CHECK(sum != 0);\n}'
URL = 'const char* gate_probe_url = R"({"url":"http://x"})";\nconst char* gate_probe_hash = "#if ## heading";'
OK = 'TEST_CASE("gate probe ok") {\n  CHECK(1 + 1 == 2);\n}'
TIDY = "{rel}:1:1: warning: probe [%s]"
LINT = {
    "c": ("{rel}:1: comment: probe", "int gate_probe_c();  // gate probe"),
    "c2": ("{rel}:1: comment: probe", "/* gate probe */\nint gate_probe_c2();"),
    "n": ("{rel}:1: nolint: probe", "int gate_probe_n();  // NOLIN" "T"),
    "if": ("{rel}:1: preprocessor: probe", "#if 1\nint gate_probe_if();\n#endif"),
    "cat": ("{rel}:1: preprocessor: probe", "#define GATE_PROBE_CAT(a, b) a##b"),
    "va": ("{rel}:1: preprocessor: probe", "#define GATE_PROBE_VA(...) __VA_ARGS__"),
    "open": ("{rel}:1: fixture: probe", '#include <fstream>\nTEST_CASE("gate probe fixture") {\n  std::ifstream in("README.md");\n'
                                        '  CHECK(in.good());\n}'),
    "prag": ("{rel}:1: preprocessor: probe", PRAGMA.format("", "int", "prag", "long long")),
    "bom": ("{rel}:1: preprocessor: probe", "\ufeff" + PRAGMA.format("", "int", "bom", "long long") + "\n"),
    "tprag": ("{rel}:1: preprocessor: probe", PRAGMA.format("sign-", "unsigned", "tprag", "int")),
    "inc": ("{rel}:1: preprocessor: probe", '#include "gate_probe_inc.cmake"'),
    "vi": ("{rel}:0: path: probe", "#pragma once\nint gate_probe_vi();\n"),
    "if0": ("{rel}:1: preprocessor: probe", "#if 0\nint gate_probe_tif();\n#endif"),
    "spl": ("{rel}:1: preprocessor: probe", "int gate_probe_spl\\\nice = 1;"),
    "forever": ("{rel}:1: preprocessor: probe", "#define GATE_PROBE_FOREVER for (;;)"),
    "in": ("{rel}:1: comment: probe", "int gate_probe_in();  // gate probe"),
    "raw": ("{rel}:1: comment: probe", 'const char* gate_probe_raw = R"(a"b)";  // gate probe'),
    "hex": ("{rel}:1: comment: probe", "int gate_probe_hex = 0xA'B;  // gate probe"),
    "own": ("{rel}:1: fixture: probe", '#include <fstream>\n#include <string>\nstd::string fixture(const char* name) {\n'
                                       '  std::ifstream in(name);\n  return in.good() ? "y" : "n";\n}'),
    "macro": (TIDY % "cppcoreguidelines-macro-usage", "#define GATE_PROBE_LIMIT 3"),
    "rec": (TIDY % "misc-no-recursion", REC.format("", "rec")),
    "hrec": (TIDY % "misc-no-recursion", REC.format("inline ", "hrec")),
    "goto": (TIDY % "cppcoreguidelines-avoid-goto", GOTO.format("")),
    "gotot": (TIDY % "cppcoreguidelines-avoid-goto", GOTO.format("t")),
    "late": (TIDY % "cppcoreguidelines-avoid-goto", LATE, "add_executable(gate_probe_late tests/gate_probe_late.cpp)"),
    "bare": (TIDY % "-Wconversion", BARE, "add_executable(gate_probe_bare tests/gate_probe_bare.cpp)"),
    "goton": (TIDY % "cppcoreguidelines-avoid-goto", GOTO.format("n")),
    "big": (TIDY % "readability-function-size", "int gate_probe_big(int value) {\n" + "".join(f"  value = value + {i};\n" for i in range(1, 62))
            + "  return value;\n}"),
    "init": (TIDY % "cppcoreguidelines-init-variables", "int gate_probe_init(int n) {\n  int value;\n  value = n;\n  return value;\n}"),
    "malloc": (TIDY % "cppcoreguidelines-no-malloc", "#include <cstdlib>\nvoid gate_probe_malloc() {\n  void* block = std::malloc(4);\n"
               "  std::free(block);\n}"),
    "expected": (TIDY % "bugprone-unused-return-value", "#include <expected>\nstd::expected<int, int> gate_probe_result(int n) {\n"
                 "  return n;\n}\nvoid gate_probe_ignore() {\n  gate_probe_result(1);\n}"),
    "move": (TIDY % "bugprone-use-after-move", "#include <string>\n#include <utility>\nstd::size_t gate_probe_move(std::string text) {\n"
             "  std::string other = std::move(text);\n  return text.size() + other.size();\n}"),
    "spin": (TIDY % "bugprone-infinite-loop", "void gate_probe_spin(int n) {\n  int i = 0;\n  while (i < n) {\n  }\n}"),
    "view": (TIDY % "bugprone-dangling-handle", "#include <string>\n#include <string_view>\nstd::size_t gate_probe_view() {\n"
             '  std::string_view view = std::string("abc");\n  return view.size();\n}'),
    "narrow": (TIDY % "-Wconversion", "int gate_probe_narrow(long long value) {\n  return value;\n}"),
    "sign": (TIDY % "-Wsign-conversion", "unsigned gate_probe_sign(int value) {\n  return value;\n}"),
    "switch": (TIDY % "-Wswitch", "enum class GateProbeKind { a, b };\nint gate_probe_switch(GateProbeKind kind) {\n  switch (kind) {\n"
               "    case GateProbeKind::a:\n      return 1;\n  }\n  return 0;\n}"),
}
UNIT = {"asan": ("AddressSanitizer: heap-buffer-overflow", ASAN), "ubsan": ("x.cpp:3: runtime error: signed integer overflow", UBSAN)}
PASS = ["control: harmless code builds and passes", "url and #if inside strings pass", "400-line file passes",
        "folder of 1,000 lines passes, its subfolder counts on its own"]
RUNS = [("heap overflow in a test", 2, "asan", "AddressSanitizer"), ("signed overflow in a test", 3, "ubsan", "runtime error")]
BUILDS = [
    ("nested .clang-format turning formatting off", 4, "nfmt", ": format:", ": format:"),
    ("ignore file beside the lint", 4, "ign", r"gate_probe_ign\.cpp:\d+: format:", "gate_probe_ign.cpp:1: format:"),
    ("nested .clang-tidy turning checks off", 4, "goton", r"\[cppcoreguidelines-avoid-goto", "[cppcoreguidelines-avoid-goto"),
    ("// comment in src", 5, "c", ": comment:", ": comment:"),
    ("/* */ comment in tests", 5, "c2", ": comment:", ": comment:"),
    ("lint suppression in tests", 5, "n", ": nolint:", ": nolint:"),
    *[(name, 5, key, ": preprocessor:", ": preprocessor:") for name, key in (("#if in src", "if"), ("## in src", "cat"),
                                                                             ("__VA_ARGS__ in src", "va"))],
    ("bad formatting", 5, "fmt", ": format:", ": format:"),
    ("test opens a file itself", 5, "open", ": fixture:", ": fixture:"),
    ("#pragma in src", 5, "prag", ": preprocessor:", ": preprocessor:"),
    ("byte order mark then #pragma in src", 5, "bom", r"gate_probe_bom\.cpp:1: preprocessor:", "gate_probe_bom.cpp:1: preprocessor:"),
    *[(name, 5, key, ": preprocessor:", ": preprocessor:") for name, key in (("#pragma in tests", "tprag"), ("test includes a .cmake script", "inc"))],
    ("header named vcpkg_installed", 5, "vi", r"vcpkg_installed\.hpp:0: path:", "vcpkg_installed.hpp:0: path:"),
    *[(name, 5, key, ": preprocessor:", ": preprocessor:") for name, key in (("#if 0 in tests", "if0"), ("line splice in tests", "spl"),
                                                                             ("object-like #define in src", "forever"))],
    ("comment in version.cpp.in", 5, "in", r"version\.cpp\.in:\d+: comment:", "version.cpp.in:1: comment:"),
    ("comment after a raw string", 5, "raw", ": comment:", ": comment:"),
    ("hex digit separator then a comment", 5, "hex", ": comment:", ": comment:"),
    ("test defines its own fixture()", 5, "own", ": fixture:", ": fixture:"),
    ("401-line file", 5, "file-lines", r"gate_probe_long\.cpp:\d+: file-lines:", "gate_probe_long.cpp:401: file-lines:"),
    ("folder over 1,000 lines", 5, "folder-lines", "src/core/gate_probe_fl:0: folder-lines:", "src/core/gate_probe_fl:0: folder-lines:"),
    ("src/core over its budget", 5, "folder-budget", "folder-budget", "folder-budget"),
    ("stray macro", 5, "macro", r"\[cppcoreguidelines-macro-usage", "[cppcoreguidelines-macro-usage"),
    ("recursion", 5, "rec", r"\[misc-no-recursion", "[misc-no-recursion"),
    ("recursion in a header", 5, "hrec", r"base\.hpp:\d+:\d+: \w+: .*\[misc-no-recursion", "base.hpp:1:1: warning: probe [misc-no-recursion"),
    ("goto", 5, "goto", r"\[cppcoreguidelines-avoid-goto", "[cppcoreguidelines-avoid-goto"),
    ("goto in tests", 5, "gotot", r"\[cppcoreguidelines-avoid-goto", "[cppcoreguidelines-avoid-goto"),
    ("goto in a target added last", 5, "late", r"gate_probe_late\.cpp:\d+:\d+: \w+: .*\[cppcoreguidelines-avoid-goto",
     "gate_probe_late.cpp:1:1: warning: probe [cppcoreguidelines-avoid-goto"),
    ("narrowing in a target added last", 5, "bare", r"gate_probe_bare\.cpp(:\d+:\d+: .*(conversion|shorten-64-to-32)|\(\d+\).*C4244)",
     "gate_probe_bare.cpp:1:1: warning: probe [-Wconversion"),
    ("61-line function", 5, "big", r"\[readability-function-size", "[readability-function-size"),
    ("uninitialised variable", 5, "init", r"\[cppcoreguidelines-init-variables", "[cppcoreguidelines-init-variables"),
    ("malloc", 5, "malloc", r"\[cppcoreguidelines-no-malloc", "[cppcoreguidelines-no-malloc"),
    ("ignored std::expected", 5, "expected", r"\[bugprone-unused-return-value", "[bugprone-unused-return-value"),
    ("use after move", 5, "move", r"\[bugprone-use-after-move", "[bugprone-use-after-move"),
    ("infinite loop", 5, "spin", r"\[bugprone-infinite-loop", "[bugprone-infinite-loop"),
    ("dangling string_view", 5, "view", r"\[bugprone-dangling-handle", "[bugprone-dangling-handle"),
    ("narrowing warning in src", 5, "narrow", r"Werror=conversion|\[-Wconversion|Wshorten-64-to-32|clang-diagnostic-(conversion|shorten-64-to-32)|C4244",
     "[-Wconversion"),
    ("sign warning in tests", 5, "sign", "sign-conversion", "sign-conversion"),
    ("missing switch case", 5, "switch", r"Werror=switch|\[-Wswitch|clang-diagnostic-switch|C4062", "[-Wswitch"),
]
SLUGS = {"c": "comment-in-src", "in": "comment-in-version-cpp-in", "folder-lines": "folder-over-1-000-lines", "goto": "goto",
         "late": "goto-in-a-target-added-last", "goton": "nested-clang-tidy-turning-checks-off", "ubsan": "signed-overflow-in-a-test",
         "asan": "heap-overflow-in-a-test", "file-lines": "401-line-file", "nfmt": "nested-clang-format-turning-formatting-o",
         "ign": "ignore-file-beside-the-lint"}
QUIET = ["c", "in", "folder-lines", "goto", "late", "goton", "ubsan"]
COMPILED = ["../../../outside.cpp", "../../src/app/m.cpp", "../../src/core/0.cc", "../../src/core/a.cpp", "../../tests/unit/a.cpp",
            "../../tests/unit/a_test.cpp"]
SETUP = {"lint": LINT, "unit": UNIT, "quiet": [], "configure": 0, "build": 0, "reconfigure": 0, "compiled": COMPILED,
         "limits": [400, 1000, 2800], "recursive": False, "honor": [], "limit": 1000, "style": 2 if MODE == "stub" else 1}
FAKE = (Path(__file__).resolve().parent / "fake.py").read_text(encoding="utf-8")
PRESETS = ('{"version": 6, "configurePresets": [{"name": "check", "generator": "Ninja", "binaryDir": "build/check",'
           ' "cacheVariables": {"CMAKE_BUILD_TYPE": "Debug"}}], "buildPresets": [{"name": "check", "configurePreset": "check"}]}\n')
CMAKE = ("cmake_minimum_required(VERSION 3.29)\nproject(fixture LANGUAGES CXX)\nfind_package(Python3 REQUIRED COMPONENTS Interpreter)\n"
         "add_library(probed OBJECT EXCLUDE_FROM_ALL src/app/m.cpp src/core/0.cc src/core/a.cpp tests/unit/a.cpp tests/unit/a_test.cpp)\n"
         "add_custom_target(lint ALL COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/fake.py lint ${PROJECT_SOURCE_DIR})\n"
         "enable_testing()\nadd_test(NAME unit COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/fake.py unit ${PROJECT_SOURCE_DIR})\n")


def log(name):
    return OUT / name


def outcome(name, batch, marker, hit, how, slug):
    if batch == 1:
        return True, f"{name}: built and tests passed (batch 1, log {log('bite-batch-1.log')})"
    if batch < 4 and how == "quiet":
        return False, f"{name}: tests PASSED without {marker!r} (log {log(f'bite-{slug}.log')})"
    if batch < 4:
        return True, f"{name}: tests failed with {hit!r}"
    if how == "quiet":
        return False, (f"{name}: build PASSED but {marker!r} was not reported (log {log(f'bite-{slug}.log')})"
                       f" (alone, after batch {batch} showed no evidence)")
    if how == "alone":
        return True, f"{name}: build failed with {hit!r} (alone, after batch {batch} showed no evidence)"
    return True, f"{name}: build failed with {hit!r} (batch {batch}, log {log(f'bite-batch-{batch}.log')})"


def report(how, swap=None):
    rows = [(name, 1, None, None, None) for name in PASS] + [(n, b, k, m, m) for n, b, k, m in RUNS] + BUILDS
    found = [(swap or {}).get(n, outcome(n, b, m, h, how.get(k), SLUGS.get(k))) for n, b, k, m, h in rows]
    errs = [text for ok, text in found if not ok]
    return errs + [f"ok: {text}" for ok, text in found if ok] if errs else [text for _, text in found]


def tree(root):
    return {p.relative_to(root).as_posix(): p.read_bytes() if p.is_file() else None for p in root.rglob("*")
            if p.relative_to(root).parts[0] not in ("build", ".git")}


def run(setup, files=None):
    commit(REPO, {"tools/fake.json": json.dumps(dict(SETUP, **setup)), **(files or {})})
    code, head, sections, out = gate(TOOLS, SCRATCH, "--only", "bite", fake=FAKES)
    head = head.replace(git(REPO, "rev-parse", "--short=7", "HEAD"), "<sha>")
    head += ", the tree changed" if tree(SCRATCH / "work" / "head") != tree(REPO) else ""
    head += ", clang-format with no file" if FAKES and ["clang-format", "-i"] in calls(FAKES) else ""
    status, *found = sections.get("bite", ["missing"])
    return code, head, status, found, out


def alone(probe, slug=None, detail=""):
    text = "built and tests passed" if slug is None else f"the probe should build but did not (log {log(f'bite-{slug}.log')}):\n{detail}"
    return slug is None, f"{probe}: {text} (alone, after batch 1 showed no evidence)"


FAKES = stubbed(SCRATCH, FAKE) if MODE == "stub" else None
commit(REPO, {"CMakePresets.json": PRESETS, "CMakeLists.txt": CMAKE, ".clang-format": "DisableFormat: true\n" if MODE == "build" else "BasedOnStyle: LLVM\n",
              "src/app/m.cpp": "int m();\n", "src/core/0.cc": "int zero();\n", "src/core/a.cpp": "int a();\n",
              "src/core/version.cpp.in": "int version();\n", "src/core/include/core/base.hpp": "int base();\n",
              "tests/unit/a.cpp": "int unit_a();\n", "tests/unit/a_test.cpp": '#include "doctest.h"\nTEST_CASE("a") {\n  CHECK(true);\n}\n',
              "tools/fake.py": FAKE})
errors = Errors()
CONTROL = "control: harmless code builds and passes"
UNIT_FAIL = dict(UNIT, ok=("unit: gate probe ok failed", OK))
HEADS = {0: "# Gate <sha>: PASS", 1: "# Gate <sha>: FAIL"}
got = run({"quiet": QUIET})
if got[:4] != (1, HEADS[1], "FAIL", report(dict.fromkeys(QUIET, "quiet"))):
    errors.append(f"seven probes unreported: exit {got[0]}, {got[1]}\n{got[3]}\n{got[4][-3000:]}")
got = run({"unit": UNIT_FAIL})
tail = got[3][0] if got[3] else ""
if MODE == "stub":
    ok = got[3][:1] == [f"{CONTROL}: tests failed:\nunit: gate probe ok failed\n0% tests passed, 1 tests failed out of 1 (alone, after batch 1 showed no evidence)"]
else:
    ok = tail.startswith(f"{CONTROL}: tests failed:\n") and "unit: gate probe ok failed" in tail and tail.endswith(" (alone, after batch 1 showed no evidence)")
if not ok or got[:3] != (1, HEADS[1], "FAIL") or got[3][1:] != ["control probe failed, so the other probes mean nothing"]:
    errors.append(f"a failing control probe: exit {got[0]}, {got[1]}, {got[3]}\n{got[4][-3000:]}")
EDGE = "tests/unit/gate_probe_edge/gate_probe_edge.cpp:400: file-lines: 400 lines"
FOLDER = "".join(f"tests/unit/gate_probe_fo/{f}:400: file-lines: 400 lines\n" for f in ("gate_probe_fo0.cpp", "gate_probe_fo1.cpp", "sub/gate_probe_fs.cpp"))
PASSES = {name: alone(name) for name in PASS}
EDGE_LOG, FOLDER_LOG = "400-line-file-passes", "folder-of-1-000-lines-passes-its-subfold"
STUBBED = [
    ("every probe reported", {}, 0, "PASS", report({})),
    ("a failed configure", {"configure": 1}, 1, "FAIL", [f"the check build failed (log {log('check.log')}):\nCMake Error: configure failed"]),
    ("a failed build", {"build": 1}, 1, "FAIL", [f"the check build failed (log {log('check.log')}):\nFAILED: the check build"]),
    ("a failed reconfigure", {"reconfigure": 1}, 1, "FAIL", ["gate error: RuntimeError: reconfigure failed: CMake Error: reconfigure failed"]),
    ("no test file", {"compiled": COMPILED[:-1]}, 1, "FAIL",
     ["gate error: RuntimeError: no compiled src/core .cpp or tests/unit test file (src=src/core/a.cpp, test=None)"]),
    ("no src file", {"compiled": COMPILED[:3] + COMPILED[4:]}, 1, "FAIL",
     ["gate error: RuntimeError: no compiled src/core .cpp or tests/unit test file (src=None, test=tests/unit/a_test.cpp)"]),
    ("probes that fail some other way", {"lint": dict(LINT, url=("{rel}:1: other: url", URL.replace("char* ", "char *")),
                                                     if0=("{rel}:1: other: if0", LINT["if0"][1]), asan=("{rel}:1: other: asan", ASAN)),
                                         "unit": dict(UNIT, ubsan=("other failure", UBSAN))}, 1, "FAIL",
     report({}, {**PASSES, PASS[1]: alone(PASS[1], "url-and-if-inside-strings-pass", "src/core/a.cpp:1: other: url"),
                 RUNS[0][0]: (False, f"{RUNS[0][0]}: the probe should build but did not (log {log('bite-heap-overflow-in-a-test.log')}):\n"
                                     "tests/unit/a_test.cpp:1: other: asan"),
                 RUNS[1][0]: (False, f"{RUNS[1][0]}: tests failed without 'runtime error' (log {log('bite-signed-overflow-in-a-test.log')})"),
                 "#if 0 in tests": (False, f"#if 0 in tests: build failed but ': preprocessor:' was not reported (log {log('bite-if-0-in-tests.log')})\n"
                                           "tests/unit/a_test.cpp:1: other: if0 (alone, after batch 5 showed no evidence)")})),
    ("a lint one line too strict", {"limits": [399, 999, 2799]}, 1, "FAIL",
     report({}, {**PASSES, PASS[2]: alone(PASS[2], EDGE_LOG, EDGE),
                 PASS[3]: alone(PASS[3], FOLDER_LOG, FOLDER + "tests/unit/gate_probe_fo:0: folder-lines: 1000 lines")})),
    ("a lint that adds subfolders to their parents", {"recursive": True}, 1, "FAIL",
     report({}, {**PASSES, PASS[3]: alone(PASS[3], FOLDER_LOG, "tests:0: folder-lines: 1405 lines\ntests/unit:0: folder-lines: 1405 lines\n"
                                                               "tests/unit/gate_probe_fo:0: folder-lines: 1400 lines")})),
    ("a lint one line too lax that obeys the files that hide checks", {"limits": [401, 1001, 2801], "honor": ["ignore", "format", "tidy"]}, 1, "FAIL",
     report(dict.fromkeys(["file-lines", "folder-lines", "nfmt", "ign", "goton"], "quiet"))),
    ("a lint that stops at its first finding", {"limit": 1}, 0, "PASS", report({k: "alone" for _, _, k, _, _ in BUILDS if k not in ("c", "goton")})),
]
for name, setup, code, verdict, want in STUBBED if MODE == "stub" else []:
    got = run(setup)
    if got[:4] != (code, HEADS[code], verdict, want):
        errors.append(f"{name}: exit {got[0]}, {got[1]}\nmissing {[x for x in want if x not in got[3]]}\nextra {[x for x in got[3] if x not in want]}"
                      f"\n{got[4][-3000:]}")
    if name == "every probe reported" and [c[0] for c in calls(FAKES) if c[0] != "git"] != ["cmake"] * 3 + ["clang-format", "cmake", "ctest"] * 3 + ["clang-format", "cmake"] * 2:
        errors.append(f"every probe reported: the tools ran as {[c[0] for c in calls(FAKES) if c[0] != 'git']}")
sys.exit(1 if errors else 0)
