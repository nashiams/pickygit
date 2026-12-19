import random
import re
import sys

sys.path.insert(0, sys.argv[1])
from scans.scan import scan_cpp

POINTER = "pointer type, which rule 9 allows only in main's argv and the fuzz entry point"
HIDDEN = "pointer held without a written *, which rule 9 forbids"
TWO = "two levels of indirection"
WORDS = ["int", "char", "core::Plan", "const char", "std::uint8_t", "Hunk"]
TEMPLATES = ["std::vector<int>", "std::optional<Plan>", "std::array<int, 2>"]
NAMES = ["value", "plan", "hunks", "text", "out", "at"]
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
         ("  char q = '\"'; int* p = make();", "char q = ' '; int* p = make();")]
WIDE = ["int wmain(int argc, wchar_t* argv[]) {", "  const std::span<wchar_t*> args(argv, count);"]


def forms(rng):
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
    ]


def shown(line):
    return re.sub(r'"[^"]*"', lambda m: '"' + " " * (len(m.group(0)) - 2) + '"', line).strip()[:100]


def case(seed):
    rng = random.Random(seed)
    rel = rng.choice(["src/core/plan/plan.cpp", "tests/unit/git/repo_test.cpp", "fuzz/replay.cpp"])
    bad, good, want = [], [], []
    for _ in range(rng.randint(1, 12)):
        if rng.random() < 0.3:
            line = rng.choice(KEEP)
            bad.append(line)
            good.append(line)
            continue
        wrong, right, whats = rng.choice(forms(rng))
        bad.append(wrong)
        good.append(right)
        want += [f"{rel}:{len(bad)}: {what}: {shown(wrong)}" for what in whats]
    if not want:
        wrong, right, whats = forms(rng)[0]
        bad.append(wrong)
        good.append(right)
        want += [f"{rel}:{len(bad)}: {what}: {shown(wrong)}" for what in whats]
    return rel, "\n".join(bad) + "\n", "\n".join(good) + "\n", want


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
for seed in range(200):
    rel, bad, good, want = case(seed)
    got_bad, got_good = scan_cpp(rel, bad), scan_cpp(rel, good)
    if got_bad != want or got_good:
        failed += 1
        print(f"seed {seed}: {rel}\n{bad}want {want}\ngot {got_bad}\nclean twin gave {got_good}")
sys.exit(1 if failed else 0)
