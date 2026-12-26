import json
import os
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from fixture import Errors, commit, fresh, gate, git, stubbed

sys.path.insert(0, sys.argv[1])
from mutation.listing import pick
from tree import export

TOOLS = Path(sys.argv[1])
SCRATCH = Path(sys.argv[2])
REPO = fresh(SCRATCH)
DELETED = "(line deleted)"
SORTS = "  return v.front() < v.back() ? a <= b : a >= b;"
MINMAX = "    return std::min(a, 0x1f) + std::max(b, 010);"
NUMBERS = "  double d = 1.5e+09 + 0xFF'FF + 2u - a;"
FAM = [
    ('#include "fam.hpp"', []),
    ("enum class Kind { a, b, c = 4 };", ["enum class Kind { a, b, c = 5 };", "enum class Kind { a, b, c = 3 };",
                                          "enum class Kind { b, a, c = 4 };", "enum class Kind { a, c = 4, b };"]),
    ("int f(int a, int b, std::vector<int> v, Kind k) {", []),
    ("  if (a && b) {", ["  if (a || b) {", "  if (!(a && b)) {", "  if (b) {", "  if (a) {"]),
    ("    return v[a];", ["    return v[0];"]),
    ("  } else if (k == Kind::c) {", ["  } else if (k != Kind::c) {", "  } else if (!(k == Kind::c)) {", "  } else if (k == Kind::a) {"]),
    (MINMAX, [MINMAX.replace(" + ", " - "), MINMAX.replace("min", "max"), MINMAX.replace("max", "min"), MINMAX.replace("0x1f", "0x20"),
              MINMAX.replace("0x1f", "0x1e"), MINMAX.replace("010", "011"), MINMAX.replace("010", "07")]),
    ("  }", []),
    ('  // a == b "s"', []),
    ('  log("a b");', ['  log("xa b");', DELETED]),
    ("  v.push_back(!a || false);", ["  v.push_back(!a && false);", "  v.push_back(!a || true);", "  v.push_back(a || false);",
                                     "  v.push_back(false);", "  v.push_back(!a);", DELETED]),
    ('  take(R"(ab)", "e\\n");', ['  take(R"(ab)", "xe\\n");', '  take(R"(ab)", "\\n");', '  take(R"(ab)", "e");', DELETED]),
    ("  while (true) { break; }", ["  while (false) { break; }", "  while (true) { continue; }"]),
    ("  for (;;) { continue; }", ["  for (;;) { break; }"]),
    (NUMBERS, ["  double d = 1.5e+09 - 0xFF'FF + 2u - a;", "  double d = 1.5e+09 + 0xFF'FF - 2u - a;",
               "  double d = 1.5e+09 + 0xFF'FF + 2u + a;", NUMBERS.replace("2u", "3u"), NUMBERS.replace("2u", "1u")]),
    ("  double e = 1e-5 * 0x1p3 + 1;", ["  double e = 1e-5 * 0x1p3 - 1;", "  double e = 1e-5 * 0x1p3 + 2;", "  double e = 1e-5 * 0x1p3 + 0;"]),
    ("  int z[] = {0, 0XAB, 0x0f};", ["  int z[] = {1, 0XAB, 0x0f};", "  int z[] = {0, 0XAC, 0x0f};", "  int z[] = {0, 0XAA, 0x0f};",
                                      "  int z[] = {0, 0XAB, 0x10};", "  int z[] = {0, 0XAB, 0x0e};"]),
    ("  a->run(b != 1);", ["  a->run(b == 1);", "  a->run(b != 2);", "  a->run(b != 0);", DELETED]),
    ("  ::stop(x > y);", ["  ::stop(x >= y);", DELETED]),
    ("  use(w[0]);", ["  use(w[1]);", DELETED]),
    (SORTS, ["  return v.front() < v.back() ? a < b : a >= b;", "  return v.front() < v.back() ? a <= b : a > b;",
             "  return v.front() <= v.back() ? a <= b : a >= b;", SORTS.replace("front", "back"), SORTS.replace("back", "front")]),
    ("}", []),
    ('extern "C" int g();', []),
    ("  s(x, '\"' + \"t\");", ["  s(x, '\"' - \"t\");", "  s(x, '\"' + \"xt\");", "  s(x, '\"' + \"\");", DELETED]),
]
MATCHES = 'if(t MATCHES "^a+$" OR n GREATER_EQUAL 2)'
REGEX = '  string(REGEX MATCH "a\\\\.b" v "${x}")'
LINT = [
    ("if(NOT x LESS 3 AND y)", ["if(NOT x LESS_EQUAL 3 AND y)", "if(x LESS 3 AND y)", "if(NOT x LESS 3 OR y)", "if(NOT x LESS 4 AND y)",
                                "if(NOT x LESS 2 AND y)"]),
    ("  file(READ p t ENCODING UTF-8)", ["  file(READ p t)", "  file(READ p t ENCODING UTF-9)", "  file(READ p t ENCODING UTF-7)", DELETED]),
    ("endif()", []),
    (MATCHES, [MATCHES.replace("GREATER_EQUAL", "GREATER"), MATCHES.replace("OR", "AND"), MATCHES.replace("MATCHES", "STREQUAL"),
               MATCHES.replace("2", "3"), MATCHES.replace("2", "1"), MATCHES.replace('"', '"x', 1)]
     + [MATCHES.replace("^a+$", text) for text in ("a+$", "^a$", "^a+", "^+$")]),
    ('  report(p r "w b")', ['  report(p r "xw b")', DELETED]),
    (REGEX, [REGEX.replace('"a', '"xa'), REGEX.replace("a\\\\.b", "ab")]
     + [REGEX.replace("a\\\\.b", text) for text in ("\\\\.b", "a\\.b", "a\\\\b", "a\\\\.")]
     + [REGEX.replace("${x}", text) for text in ("x${x}", "{x}", "$x}", "${}", "${x")] + [DELETED]),
    ("endif()", []),
    ("# note", []),
    ("", []),
    ("while(a STREQUAL b AND NOT c EQUAL 0)", ["while(a STREQUAL b AND NOT c LESS 0)", "while(a STREQUAL b AND c EQUAL 0)",
                                               "while(a STREQUAL b OR NOT c EQUAL 0)", "while(a MATCHES b AND NOT c EQUAL 0)",
                                               "while(a STREQUAL b AND NOT c EQUAL 1)"]),
    ("  set(n 10)", ["  set(n 11)", "  set(n 9)", DELETED]),
    ("  set(v 1.5)", [DELETED]),
    ("endwhile()", []),
]
INC = [("int f(int x) {", []), ("  x = 1;", ["  x = 2;", "  x = 0;"]), ("  return x;", []), ("}", []), ("int g(int y) {", []),
       ("-- y;", []), ("  return y;", []), ("}", [])]
LISTED = {"src/core/fam.cpp": FAM, "src/core/inc.cpp": INC,
          "src/core/include/core/fam.hpp": [("inline int h() { return 1; }", ["inline int h() { return 2; }", "inline int h() { return 0; }"])],
          "tools/lint.cmake": LINT}
UNLISTED = {"src/core/fam_windows.cpp": [("int w(int a) {", []), ("  return a < 4;", ["  return a <= 4;", "  return a < 5;", "  return a < 3;"]),
                                         ("}", [])],
            "tests/unit/x_test.cpp": [("int t() { return 1 == 2; }", [])], "src/notes.txt": [("a == b", [])]}
CPP, CMAKE = "src/core/fam.cpp", "tools/lint.cmake"
FAMILIES = [
    ("comparison flipped", CPP, "  } else if (k == Kind::c) {", "  } else if (k != Kind::c) {"),
    ("&& and || swapped", CPP, "  if (a && b) {", "  if (a || b) {"),
    ("true and false swapped", CPP, "  while (true) { break; }", "  while (false) { break; }"),
    ("! dropped", CPP, "  v.push_back(!a || false);", "  v.push_back(a || false);"),
    ("+ and - swapped", CPP, MINMAX, MINMAX.replace(" + ", " - ")),
    ("min and max swapped", CPP, MINMAX, MINMAX.replace("min", "max")),
    ("front() and back() swapped", CPP, SORTS, SORTS.replace("front", "back")),
    ("continue and break swapped", CPP, "  for (;;) { continue; }", "  for (;;) { break; }"),
    ("subscript replaced by 0", CPP, "    return v[a];", "    return v[0];"),
    ("if condition negated", CPP, "  if (a && b) {", "  if (!(a && b)) {"),
    ("call statement deleted", CPP, '  log("a b");', None),
    ("enum value moved to the next", CPP, "  } else if (k == Kind::c) {", "  } else if (k == Kind::a) {"),
    ("integer literal moved", CPP, "  int z[] = {0, 0XAB, 0x0f};", "  int z[] = {0, 0XAC, 0x0f};"),
    ("operand of && dropped", CPP, "  if (a && b) {", "  if (b) {"),
    ("x put in a string", CPP, '  log("a b");', '  log("xa b");'),
    ("string character deleted", CPP, '  take(R"(ab)", "e\\n");', '  take(R"(ab)", "e");'),
    ("enum declaration swapped", CPP, "enum class Kind { a, b, c = 4 };", "enum class Kind { b, a, c = 4 };"),
    ("cmake comparison flipped", CMAKE, "if(NOT x LESS 3 AND y)", "if(NOT x LESS_EQUAL 3 AND y)"),
    ("cmake NOT dropped", CMAKE, "if(NOT x LESS 3 AND y)", "if(x LESS 3 AND y)"),
    ("cmake AND and OR swapped", CMAKE, "if(NOT x LESS 3 AND y)", "if(NOT x LESS 3 OR y)"),
    ("cmake STREQUAL and MATCHES swapped", CMAKE, "while(a STREQUAL b AND NOT c EQUAL 0)", "while(a MATCHES b AND NOT c EQUAL 0)"),
    ("cmake ENCODING dropped", CMAKE, "  file(READ p t ENCODING UTF-8)", "  file(READ p t)"),
    ("cmake number moved", CMAKE, "  set(n 10)", "  set(n 11)"),
    ("cmake x put in a string", CMAKE, '  report(p r "w b")', '  report(p r "xw b")'),
    ("cmake regex character deleted", CMAKE, MATCHES, MATCHES.replace("^a+$", "a+$")),
    ("cmake string character deleted", CMAKE, REGEX, REGEX.replace("${x}", "{x}")),
    ("cmake call deleted", CMAKE, "  set(v 1.5)", None),
]
CHANGED = ["src/core/inc.cpp:7:   return y - 2;", "src/core/inc.cpp:7:   return y + 3;", "src/core/inc.cpp:7:   return y + 1;",
           "tools/lint.cmake:11:   set(n 13)", "tools/lint.cmake:11:   set(n 11)", f"tools/lint.cmake:11: {DELETED}"]
CODE = "int add(int a, int b) {\n  return a + b;\n}\n"
NAMES = ["src/core/na\u00efve.cpp", "src/core/plain.cpp", "src/core/two words.cpp"]
ODD = [] if os.name == "nt" else ['src/core/say"hi".cpp']
QUOTED = 'git quotes this changed path, so its lines cannot be read: "b/src/core/say\\"hi\\".cpp"'


def text(rows):
    return "".join(line + "\n" for line, _ in rows)


def listed(files):
    return [f"{rel}:{no}: {new}" for rel, rows in files.items() for no, (_, news) in enumerate(rows, 1) for new in news]


def listing(*args):
    code, _, _, out = gate(TOOLS, SCRATCH, "--list", "--allow", str(SCRATCH / "allow.txt"), *args)
    return code, out.split("\n")


def changed(base):
    export(REPO, "HEAD", SCRATCH / "head")
    try:
        return sorted({m[0] for m in pick(REPO, SCRATCH / "head", base, False)})
    except RuntimeError as e:
        return str(e)


errors = Errors()
(SCRATCH / "allow.txt").write_text("", encoding="utf-8")
base = commit(REPO, {rel: text(rows) for rel, rows in {**LISTED, **UNLISTED}.items()})
for name, args, want in (("every line", ["--mutants", "full"], listed(LISTED)),
                         ("the Windows job", ["--mutants", "full", "--windows"], listed({k: v for k, v in UNLISTED.items() if "_windows" in k})),
                         ("no changed line", ["--base", base], [])):
    got = listing(*args)
    if got != (0, want + [""]):
        errors.append(f"listing {name}: exit {got[0]}\nmissing {[x for x in want if x not in got[1]]}\nextra {[x for x in got[1] if x not in want]}")
        errors.append(f"got  {got[1]}\nwant {want}")
FAKE = stubbed(SCRATCH, (Path(__file__).resolve().parent / "miss.py").read_text(encoding="utf-8"))
for family, rel, old, new in [("none", CPP, None, None), *FAMILIES]:
    files = {r: text(rows) for r, rows in LISTED.items()}
    lines, want = files[rel].split("\n"), []
    if old is not None:
        no = lines.index(old)
        lines[no:no + 1] = [] if new is None else [new]
        want = [f"SURVIVED {rel}:{no + 1}\n    - {old.strip()}\n    + {DELETED if new is None else new.strip()}"]
    (FAKE / "fake.json").write_text(json.dumps({r: [t, "\n".join(lines) if r == rel else t] for r, t in files.items()}), encoding="utf-8")
    code, _, sections, out = gate(TOOLS, SCRATCH, "--only", "mutants", "--mutants", "full", "--workers", "1",
                                  "--allow", str(SCRATCH / "allow.txt"), fake=FAKE)
    results = SCRATCH / "out" / "mutants.json"
    outcomes = Counter(r["outcome"] for r in json.loads(results.read_text(encoding="utf-8"))["results"]) if results.is_file() else {}
    total = len(listed(LISTED))
    if (code, outcomes, sections.get("mutants", [])[2:]) != (1 if want else 0, Counter({"killed by tests": total - len(want), "SURVIVED": len(want)}) - Counter(), want):
        errors.append(f"a test that misses only the mutant of {family}: exit {code}, outcomes {outcomes}, findings {sections.get('mutants')}\nwant {want}\n{out[-2000:]}")
commit(REPO, {"src/core/inc.cpp": "int f(int x) {\n++ x;\n  x = 1;\n  return x;\n}\nint g(int y) {\n  return y + 2;\n}\n",
              "tools/lint.cmake": text(LINT).replace("set(n 10)", "set(n 12)")})
got = listing("--base", base)
if got != (0, CHANGED + [""]):
    errors.append(f"changed lines after an added '++ x;' line and a removed '-- y;' line: exit {got[0]}\ngot  {got[1]}\nwant {CHANGED}")
base = commit(REPO, {"a.txt": "a\n"})
commit(REPO, {rel: CODE for rel in NAMES})
got = (changed(base), sorted({m[0] for m in pick(REPO, SCRATCH / "head", None, False)} - set(LISTED)))
if got != (NAMES, NAMES):
    errors.append(f"unusual names: changed mutants' files and every mutant's file are {got}")
if ODD:
    middle = git(REPO, "rev-parse", "HEAD")
    commit(REPO, {ODD[0]: CODE})
    if changed(middle) != QUOTED:
        errors.append(f"a path git quotes: the changed listing is {changed(middle)}")
sys.exit(1 if errors else 0)
