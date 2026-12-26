import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from fixture import Errors, commit, fresh, gate, git, stubbed

TOOLS = Path(sys.argv[1])
SCRATCH = Path(sys.argv[2])
REPO = fresh(SCRATCH)
OUT = SCRATCH / "out"
GOTO = "int gate_probe_goto{}(int n) {{\n  int i = 0;\nagain:\n  i = i + 1;\n  if (i < n) {{\n    goto again;\n  }}\n  return i;\n}}"
REC = "{0}int gate_probe_{1}(int n) {{\n  if (n <= 0) {{\n    return 0;\n  }}\n  return gate_probe_{1}(n - 1) + 1;\n}}"
PRAGMA = '#pragma GCC diagnostic ignored "-W{}conversion"\n{} gate_probe_{}({} value) {{\n  return value;\n}}'
TIDY = "{rel}:1:1: warning: probe [%s]"
COMMENT = "{rel}:1: comment: probe"
PRE = "{rel}:1: preprocessor: probe"
LINT = {
    "c": (COMMENT, "int gate_probe_c();  // gate probe"),
    "c2": (COMMENT, "/* gate probe */\nint gate_probe_c2();"),
    "n": ("{rel}:1: nolint: probe", "int gate_probe_n();  // NOLIN" "T"),
    "if": (PRE, "#if 1\nint gate_probe_if();\n#endif"),
    "cat": (PRE, "#define GATE_PROBE_CAT(a, b) a##b"),
    "va": (PRE, "#define GATE_PROBE_VA(...) __VA_ARGS__"),
    "open": ("{rel}:1: fixture: probe", '#include <fstream>\nTEST_CASE("gate probe fixture") {\n  std::ifstream in("README.md");\n'
                                        '  CHECK(in.good());\n}'),
    "prag": (PRE, PRAGMA.format("", "int", "prag", "long long")),
    "bom": (PRE, "\ufeff" + PRAGMA.format("", "int", "bom", "long long") + "\n"),
    "tprag": (PRE, PRAGMA.format("sign-", "unsigned", "tprag", "int")),
    "inc": (PRE, '#include "gate_probe_inc.cmake"'),
    "vi": ("{rel}:0: path: probe", "#pragma once\nint gate_probe_vi();\n"),
    "if0": (PRE, "#if 0\nint gate_probe_tif();\n#endif"),
    "spl": (PRE, "int gate_probe_spl\\\nice = 1;"),
    "forever": (PRE, "#define GATE_PROBE_FOREVER for (;;)"),
    "in": (COMMENT, "int gate_probe_in();  // gate probe"),
    "raw": (COMMENT, 'const char* gate_probe_raw = R"(a"b)";  // gate probe'),
    "hex": (COMMENT, "int gate_probe_hex = 0xA'B;  // gate probe"),
    "own": ("{rel}:1: fixture: probe", '#include <fstream>\n#include <string>\nstd::string fixture(const char* name) {\n'
                                       '  std::ifstream in(name);\n  return in.good() ? "y" : "n";\n}'),
    "macro": (TIDY % "cppcoreguidelines-macro-usage", "#define GATE_PROBE_LIMIT 3"),
    "rec": (TIDY % "misc-no-recursion", REC.format("", "rec")),
    "hrec": (TIDY % "misc-no-recursion", REC.format("inline ", "hrec")),
    "goto": (TIDY % "cppcoreguidelines-avoid-goto", GOTO.format("")),
    "gotot": (TIDY % "cppcoreguidelines-avoid-goto", GOTO.format("t")),
    "late": (TIDY % "cppcoreguidelines-avoid-goto", "int main() {\n  return 0;\n}\n" + GOTO.format("l") + "\n",
             "add_executable(gate_probe_late tests/gate_probe_late.cpp)"),
    "bare": (TIDY % "-Wconversion", "int gate_probe_bare(long long value) {\n  return value;\n}\nint main() {\n  return gate_probe_bare(0);\n}\n",
             "add_executable(gate_probe_bare tests/gate_probe_bare.cpp)"),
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
UNIT = {"asan": ("AddressSanitizer: heap-buffer-overflow", '  int* data = values.data();\n  CHECK(data[2] == 0);'),
        "ubsan": ("x.cpp:3: runtime error: signed integer overflow", "  volatile int big = INT_MAX;\n  int sum = big + 1;")}
PASS = ["control: harmless code builds and passes", "url and #if inside strings pass", "400-line file passes",
        "folder of 1,000 lines passes, its subfolder counts on its own"]
RUNS = [("heap overflow in a test", 2, "AddressSanitizer"), ("signed overflow in a test", 3, "runtime error")]
NESTED = [("nested .clang-format turning formatting off", "nfmt", ": format:", ": format:"),
          ("ignore file beside the lint", "ign", r"gate_probe_ign\.cpp:\d+: format:", "gate_probe_ign.cpp:1: format:"),
          ("nested .clang-tidy turning checks off", "goton", r"\[cppcoreguidelines-avoid-goto", "[cppcoreguidelines-avoid-goto")]
MARKED = [(r"\[" + key, "[" + key) for key in ("cppcoreguidelines-macro-usage", "misc-no-recursion")]
BUILDS = [
    ("// comment in src", "c", ": comment:", ": comment:"), ("/* */ comment in tests", "c2", ": comment:", ": comment:"),
    ("lint suppression in tests", "n", ": nolint:", ": nolint:"),
    *[(name, key, ": preprocessor:", ": preprocessor:") for name, key in (("#if in src", "if"), ("## in src", "cat"), ("__VA_ARGS__ in src", "va"))],
    ("bad formatting", "fmt", ": format:", ": format:"), ("test opens a file itself", "open", ": fixture:", ": fixture:"),
    ("#pragma in src", "prag", ": preprocessor:", ": preprocessor:"),
    ("byte order mark then #pragma in src", "bom", r"gate_probe_bom\.cpp:1: preprocessor:", "gate_probe_bom.cpp:1: preprocessor:"),
    *[(name, key, ": preprocessor:", ": preprocessor:") for name, key in (("#pragma in tests", "tprag"), ("test includes a .cmake script", "inc"))],
    ("header named vcpkg_installed", "vi", r"vcpkg_installed\.hpp:0: path:", "vcpkg_installed.hpp:0: path:"),
    *[(name, key, ": preprocessor:", ": preprocessor:") for name, key in (("#if 0 in tests", "if0"), ("line splice in tests", "spl"),
                                                                          ("object-like #define in src", "forever"))],
    ("comment in version.cpp.in", "in", r"version\.cpp\.in:\d+: comment:", "version.cpp.in:1: comment:"),
    ("comment after a raw string", "raw", ": comment:", ": comment:"),
    ("hex digit separator then a comment", "hex", ": comment:", ": comment:"),
    ("test defines its own fixture()", "own", ": fixture:", ": fixture:"),
    ("401-line file", "file-lines", r"gate_probe_long\.cpp:\d+: file-lines:", "gate_probe_long.cpp:401: file-lines:"),
    ("folder over 1,000 lines", "folder-lines", "src/core/gate_probe_fl:0: folder-lines:", "src/core/gate_probe_fl:0: folder-lines:"),
    ("src/core over its budget", "folder-budget", "folder-budget", "folder-budget"),
    ("stray macro", "macro", *MARKED[0]), ("recursion", "rec", *MARKED[1]),
    ("recursion in a header", "hrec", r"base\.hpp:\d+:\d+: \w+: .*\[misc-no-recursion", "base.hpp:1:1: warning: probe [misc-no-recursion"),
    *[(name, key, r"\[cppcoreguidelines-avoid-goto", "[cppcoreguidelines-avoid-goto") for name, key in (("goto", "goto"), ("goto in tests", "gotot"))],
    ("goto in a target added last", "late", r"gate_probe_late\.cpp:\d+:\d+: \w+: .*\[cppcoreguidelines-avoid-goto",
     "gate_probe_late.cpp:1:1: warning: probe [cppcoreguidelines-avoid-goto"),
    ("narrowing in a target added last", "bare", r"gate_probe_bare\.cpp(:\d+:\d+: .*(conversion|shorten-64-to-32)|\(\d+\).*C4244)",
     "gate_probe_bare.cpp:1:1: warning: probe [-Wconversion"),
    *[(name, key, r"\[" + check, "[" + check) for name, key, check in (
        ("61-line function", "big", "readability-function-size"), ("uninitialised variable", "init", "cppcoreguidelines-init-variables"),
        ("malloc", "malloc", "cppcoreguidelines-no-malloc"), ("ignored std::expected", "expected", "bugprone-unused-return-value"),
        ("use after move", "move", "bugprone-use-after-move"), ("infinite loop", "spin", "bugprone-infinite-loop"),
        ("dangling string_view", "view", "bugprone-dangling-handle"))],
    ("narrowing warning in src", "narrow", r"Werror=conversion|\[-Wconversion|Wshorten-64-to-32|clang-diagnostic-(conversion|shorten-64-to-32)|C4244",
     "[-Wconversion"),
    ("sign warning in tests", "sign", "sign-conversion", "sign-conversion"),
    ("missing switch case", "switch", r"Werror=switch|\[-Wswitch|clang-diagnostic-switch|C4062", "[-Wswitch"),
]
COMMENT_RULE = ["c", "c2", "in", "raw", "hex"]
BASE = {"CMakeLists.txt": "project(fixture LANGUAGES CXX)\n", "src/core/a.cpp": "int a();\r\n",
        "tools/lint.cmake": "set(limits 9000 2000)\n", "src/core/version.cpp.in": "int version();\n",
        "src/core/include/core/base.hpp": "int base();\n", "tests/unit/a_test.cpp": '#include "doctest.h"\nTEST_CASE("a") {\n  CHECK(true);\n}\n'}


def log(name):
    return OUT / name


def expected(quiet):
    found = [(True, f"{name}: built and tests passed (batch 1, log {log('bite-batch-1.log')})") for name in PASS]
    found += [(True, f"{name}: tests failed with {hit!r}") for name, _, hit in RUNS]
    for number, rows in ((4, NESTED), (5, BUILDS)):
        for name, key, marker, hit in rows:
            slug = re.sub(r"\W+", "-", name).strip("-")[:40]
            found.append((False, f"{name}: build PASSED but {marker!r} was not reported (log {log(f'bite-{slug}.log')})"
                                 f" (alone, after batch {number} showed no evidence)") if key in quiet else
                         (True, f"{name}: build failed with {hit!r} (batch {number}, log {log(f'bite-batch-{number}.log')})"))
    errs = [text for ok, text in found if not ok]
    return errs + [f"ok: {text}" for ok, text in found if ok] if errs else [text for _, text in found]


FAKE = stubbed(SCRATCH, (Path(__file__).resolve().parent / "fake.py").read_text(encoding="utf-8"))
commit(REPO, BASE)
errors = Errors()
for name, quiet, code, verdict in (("every guardrail on", [], 0, "PASS"), ("the comment rule off", COMMENT_RULE, 1, "FAIL")):
    (FAKE / "fake.json").write_text(json.dumps({"lint": LINT, "unit": UNIT, "quiet": quiet}), encoding="utf-8")
    got_code, head, sections, out = gate(TOOLS, SCRATCH, "--only", "bite", fake=FAKE)
    want = (code, f"# Gate {git(REPO, 'rev-parse', '--short=7', 'HEAD')}: {verdict}", [verdict, *expected(quiet)])
    if (got_code, head, sections.get("bite")) != want:
        got = sections.get("bite", ["missing"])
        errors.append(f"{name}: exit {got_code}, {head}\nmissing {[x for x in want[2] if x not in got]}\n"
                      f"extra {[x for x in got if x not in want[2]]}\n{out[-3000:]}")
left = (SCRATCH / "work" / "head" / "src" / "core" / "a.cpp").read_bytes()
if left != BASE["src/core/a.cpp"].encode():
    errors.append(f"after the probes src/core/a.cpp holds {left!r}")
(FAKE / "fake.json").write_text(json.dumps({"lint": LINT, "unit": UNIT, "quiet": [], "unformatted": True}), encoding="utf-8")
got_code, _, sections, out = gate(TOOLS, SCRATCH, "--only", "bite", fake=FAKE)
want = ["FAIL", "gate error: RuntimeError: clang-format failed on the probes:\nclang-format: broken"]
if (got_code, sections.get("bite")) != (1, want):
    errors.append(f"a failing clang-format: exit {got_code}, {sections.get('bite')}\n{out[-3000:]}")
sys.exit(1 if errors else 0)
