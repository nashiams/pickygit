import random
import re
import sys

sys.path.insert(0, sys.argv[1])
from scans.scan import scan_cpp

POINTER = "pointer type, which rule 9 allows only in main's argv and the fuzz entry point"
HIDDEN = "pointer held without a written *, which rule 9 forbids"
TWO = "two levels of indirection"
APPLE = "missing from Apple clang's libc++ on macos-15, so the macOS CI build fails (CI run 48951705967)"
WORDS = ["int", "char", "core::Plan", "const char", "std::uint8_t", "Hunk"]
TEMPLATES = ["std::vector<int>", "std::optional<Plan>", "std::array<int, 2>"]
NAMES = ["value", "plan", "hunks", "text", "out", "at"]
RELS = ["src/core/plan/plan.cpp", "tests/unit/git/repo_test.cpp", "fuzz/replay.cpp", "src/core/include/core/base.hpp",
        "tests/main_test.cpp"]
KEEP = ["int main(int argc, char* argv[]) {",
        'extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {',
        "  int area = width * height;",
        "  std::span<char*> args(argv, count);",
        "  Plan& operator*() const;"]
FUNCTIONS = ["getenv", "strchr", "strrchr", "strstr", "strpbrk", "memchr", "fopen", "tmpfile", "setlocale", "strerror",
             "localtime", "gmtime", "asctime", "ctime"]
CALLS = ["source.c_str()", "buffer.data()", "tree_sitter_python()", "tree_sitter_typescript()"] + [
    f"{space}{name}(arg)" for name in FUNCTIONS for space in ("std::", "")]
HIDDEN_FORMS = [(f"  auto at{start}{call}{end};", f"  std::string at{start}{call}{end};")
                for call in CALLS for start, end in ((" = ", ""), ("{", "}"), ("(", ")"))] + [
    ("  std::add_pointer_t<int> at = nullptr;", "  std::add_const_t<int> at = 0;"),
    ("  using At = std::add_pointer<int>::type;", "  using At = std::add_const<int>::type;"),
    ("  decltype(source.c_str()) at = source.c_str();", "  decltype(source.size()) at = source.size();"),
    ("  decltype(buffer.data()) at{};", "  decltype(buffer.size()) at{};")]
LEXED = [('  auto s = "a\\"b"; int* p = make();', 'auto s = "    "; int* p = make();'),
         ("  int n = 1'000; int* p = make();", "int n = 1'000; int* p = make();"),
         ("  char q = '\"'; int* p = make();", "char q = ' '; int* p = make();"),
         ("  int n = 0xFF'FF; int* p = make();", "int n = 0xFF'FF; int* p = make();"),
         ("  unsigned n = 0xDE'AD; int* p = make();", "unsigned n = 0xDE'AD; int* p = make();"),
         ("  int n = 0b1'0; int* p = make();", "int n = 0b1'0; int* p = make();"),
         ("  double d = 1.5e+09; int* p = make();", "double d = 1.5e+09; int* p = make();"),
         ("  double d = 1e-5; int* p = make();", "double d = 1e-5; int* p = make();"),
         ("  double d = 0x1p3; int* p = make();", "double d = 0x1p3; int* p = make();"),
         ("  auto c = u8'a'; int* p = make();", "auto c = u8' '; int* p = make();"),
         ('  auto s = u8"a"; int* p = make();', 'auto s = u8" "; int* p = make();'),
         ('  auto r = R"(x)"; int* p = make();', 'auto r = R"( )"; int* p = make();'),
         ("  auto c = L'a'; int* p = make();", "auto c = L' '; int* p = make();"),
         ('  auto r = R"x(a)"b)x"; int* p = make();', 'auto r = R"x(    )x"; int* p = make();')]
WIDE = ["int wmain(int argc, wchar_t* argv[]) {", "  const std::span<wchar_t*> args(argv, count);"]


def pointer_forms(rng):
    word, any_type, name = rng.choice(WORDS), rng.choice(WORDS + TEMPLATES), rng.choice(NAMES)
    var = rng.choice(["HOME", "PATH", "GIT_DIR"])
    return [
        (f"  {any_type}* {name} = make();", f"  {any_type}& {name} = make();", [POINTER]),
        (f"void use_{name}({any_type}* {name});", f"void use_{name}({any_type}& {name});", [POINTER]),
        (f"std::vector<{word}*> {name};", f"std::vector<{word}> {name};", [POINTER]),
        (f"{any_type}* find_{name}();", f"{any_type}& find_{name}();", [POINTER]),
        (f"  {word}** {name} = make();", f"  {word} {name} = make();", [TWO, POINTER]),
        (f"  auto {name} = source.c_str();", f"  auto {name} = source.size();", [HIDDEN]),
        (f"  const auto {name} = buffer.data();", f"  const auto {name} = buffer.size();", [HIDDEN]),
        (f'  auto {name} = std::getenv("{var}");', f'  auto {name} = std::string("{var}");', [HIDDEN]),
        ("int main(int argc, char** argv) {", "int main(int argc, char* argv[]) {", [POINTER]),
        (f"  goto {name};", "  break;", ["goto"]),
        (f"  setjmp({name});", f"  set_mode({name});", ["setjmp/longjmp"]),
        (f"  longjmp({name}, 1);", f"  long_jump({name}, 1);", ["setjmp/longjmp"]),
        (f"  auto {name} = std::malloc(4);", f"  auto {name} = make(4);", ["malloc/free"]),
        (f"  auto {name} = calloc(1, 4);", f"  auto {name} = clear(1, 4);", ["malloc/free"]),
        (f"  {name} = realloc({name}, 8);", f"  {name} = grow({name}, 8);", ["malloc/free"]),
        (f"  free({name});", f"  freed({name});", ["malloc/free"]),
        (f"  auto {name} = new Plan;", f"  auto {name} = make_plan();", ["raw new"]),
        (f"  delete {name};", "  Plan(Plan&&) = delete;", ["raw delete"]),
        (f"  auto {name} = reinterpret_cast<int&>(x);", f"  auto {name} = static_cast<int>(x);", ["reinterpret_cast/const_cast"]),
        (f"  auto {name} = const_cast<int&>(x);", f"  auto {name} = std::as_const(x);", ["reinterpret_cast/const_cast"]),
        ("  while (true) {", "  while (i < n) {", ["loop without a bound"]),
        ("  while (1) {", "  while (i < 1) {", ["loop without a bound"]),
        ("  for (;;) {", f"  for (auto& {name} : all) {{", ["loop without a bound"]),
        (f"  void (*{name})(int) = f;", f"  void {name}(int);", ["function pointer"]),
        (f"  (void)f({name});", f"  f({name});", ["(void) discards a value"]),
        (f"  auto {name} = std::views::stride(all, 2);", f"  auto {name} = std::views::take(all, 2);", [APPLE]),
        (f"  std::ranges::stride_view {name};", f"  std::ranges::take_view {name};", [APPLE]),
    ]


def rule_forms(rng, rel):
    name, src, here = rng.choice(NAMES), rel.startswith("src/"), rel.rsplit("/", 1)[0]
    return [
        (f"  throw {name};", f"  return {name};", [], [f"throw: throw {name};"] if src else []),
        ("  } catch (...) {", "  } catch (const Error& e) {", [], ["catch (...): } catch (...) {"] if src else []),
        (f"  int {name} = 1;  // note", f"  int {name} = 1;", ["comment"], []),
        (f"  int {name} = 1;  /* note */", f"  int {name} = 1;", ["comment"], []),
        (f"  int {name} = 1; \\", f"  int {name} = 1;", [], ["line splice"]),
        ('  _Pragma("once")', "  pragma_free();", [], ["_Pragma or __pragma"]),
        ("  __pragma(warning)", "  pragma_free();", [], ["_Pragma or __pragma"]),
        ("#if 1", "#pragma once", [], ["preprocessor directive #if 1"]),
        ("%:if 1", "%:include <vector>", [], ["preprocessor directive #if 1"]),
        ("#define LIMIT 3", "#include <vector>", [], ["preprocessor directive #define LIMIT"]),
        ("#define PICKYGIT_ASSERT(c) check(c)", "#include <vector>", [],
         [] if rel.endswith("base.hpp") else ["preprocessor directive #define PICKYGIT_ASSERT(c)"]),
        ("#define CAT(a, b) a##b", "#include <cat>", [], ["preprocessor directive #define CAT(a,", "token pasting or __VA_ARGS__"]),
        ("#define VA(...) __VA_ARGS__", "#include <va>", [], ["preprocessor directive #define VA(...)", "token pasting or __VA_ARGS__"]),
        ('#include "../x.hpp"', '#include "x.hpp"', [], ["#include reaches outside the scanned folders: ../x.hpp"]),
        ('#include "..\\x.hpp"', '#include "x\\y.hpp"', [], ["#include reaches outside the scanned folders: ../x.hpp"]),
        ('#include "/x.hpp"', '#include "x/y.hpp"', [], ["#include reaches outside the scanned folders: /x.hpp"]),
        ('#include "C:/x.hpp"', '#include "c/x.hpp"', [], ["#include reaches outside the scanned folders: C:/x.hpp"]),
        ('#include "fixtures/x.hpp"', '#include "fixture/x.hpp"', [],
         ["#include reaches outside the scanned folders: fixtures/x.hpp"] if here == "tests" else []),
        ('#include "x.cmake"', '#include "x.ipp"', [], ["#include names a file that is not C++: x.cmake"]),
        ("#include <x.json>", "#include <x.hpp>", [], ["#include names a file that is not C++: x.json"]),
    ]


def forms(rng, rel):
    found = [(wrong, right, [], [f"{what}: {shown(wrong)}" for what in whats]) for wrong, right, whats in pointer_forms(rng)]
    return found + rule_forms(rng, rel)


def shown(line):
    return re.sub(r'"[^"]*"', lambda m: '"' + " " * (len(m.group(0)) - 2) + '"', line).strip()[:100]


def case(seed):
    rng = random.Random(seed)
    rel = rng.choice(RELS)
    bad, good, first, rest = [], [], [], []
    for _ in range(rng.randint(1, 12)):
        if rng.random() < 0.3:
            line = rng.choice(KEEP)
            bad.append(line)
            good.append(line)
            continue
        wrong, right, comments, findings = rng.choice(forms(rng, rel))
        bad.append(wrong)
        good.append(right)
        first += [f"{rel}:{len(bad)}: {what}" for what in comments]
        rest += [f"{rel}:{len(bad)}: {what}" for what in findings]
    if not first + rest:
        wrong, right, _, findings = forms(rng, rel)[0]
        bad.append(wrong)
        good.append(right)
        rest += [f"{rel}:{len(bad)}: {what}" for what in findings]
    return rel, "\n".join(bad) + "\n", "\n".join(good) + "\n", first + rest


def fixed():
    found = [("src/core/plan/plan.cpp", bad, [f"{HIDDEN}: {bad.strip()}"], good) for bad, good in HIDDEN_FORMS]
    found += [("src/core/plan/plan.cpp", bad, [f"{POINTER}: {masked}"], bad.replace("int*", "int&")) for bad, masked in LEXED]
    found += [(rel, line, [f"{POINTER}: {line.strip()}"], None) for line in WIDE
              for rel in ("src/core/plan/plan.cpp", "src/streams_windows.cpp", "tests/unit/git/repo_test.cpp", "tests/bin/windows.cpp")]
    return found + [("tests/bin/missing_handle_windows.cpp", line, [], None) for line in WIDE]


failed = 0
for rel, bad, whats, good in fixed():
    want, got_bad = [f"{rel}:1: {what}" for what in whats], scan_cpp(rel, bad + "\n")
    got_good = scan_cpp(rel, good + "\n") if good else []
    if got_bad != want or got_good:
        failed += 1
        print(f"{rel}: {bad}\nwant {want}\ngot {got_bad}\nclean twin {good!r} gave {got_good}")
for seed in range(400):
    rel, bad, good, want = case(seed)
    got_bad, got_good = scan_cpp(rel, bad), scan_cpp(rel, good)
    if got_bad != want or got_good:
        failed += 1
        print(f"seed {seed}: {rel}\n{bad}want {want}\ngot {got_bad}\nclean twin gave {got_good}")
sys.exit(1 if failed else 0)
