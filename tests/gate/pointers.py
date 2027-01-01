import random
import re
import sys

sys.path.insert(0, sys.argv[1])
from scans.scan import scan_cpp

POINTER = "pointer type, which rule 9 allows only in main's argv and the fuzz entry point"
HIDDEN = "pointer held without a written *, which rule 9 forbids"
TWO = "two levels of indirection"
NULLED = "compares with nullptr, which only a pointer needs"
CALLED = "dereferences a call's result, where a pointer can hide"
SHIFTED = "arithmetic on .data() or .c_str(), which is pointer arithmetic"
APPLE = "missing from Apple clang's libc++ on macos-15, so the macOS CI build fails (CI run 48951705967)"
PLAIN = "core returns plain values, so rule 7 keeps Result and std::expected out of src/core"
WORDS = ["int", "char", "core::Plan", "const char", "std::uint8_t", "Hunk"]
TEMPLATES = ["std::vector<int>", "std::optional<Plan>", "std::array<int, 2>"]
NAMES = ["value", "plan", "hunks", "text", "out", "at"]
RELS = ["src/core/plan/plan.cpp", "tests/unit/git/repo_test.cpp", "fuzz/replay.cpp", "src/core/include/core/base.hpp",
        "tests/main_test.cpp"]
KEEP = ["int main(int argc, char* argv[]) {",
        'extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {',
        "  int area = width * height;",
        "  std::span<char*> args(argv, count);",
        "  Plan& operator*() const;",
        "  flags &= mask;",
        "  auto&& front = items.front();",
        "  auto size = [&] { return items.size(); };",
        "  bool both = left && right;",
        "  const auto [written, error] = process.write(rest.data(), rest.size());",
        "  for (auto& item : items) {",
        "  for (std::size_t i = 0; i < items.size(); ++i) {",
        "  const std::size_t total = count * size(items);",
        "  const std::size_t area = (width) * height(x);",
        "  const int tail = items[at] * scale(x);",
        "  const std::size_t room = length(text.c_str()) + 1;",
        "  const std::size_t past = text.size() + offset(x) - text.size();",
        "  const bool same = left == right;",
        "  options.redirect.err.path = log.empty() ? nullptr : log.c_str();"]
FUNCTIONS = ["getenv", "strchr", "strrchr", "strstr", "strpbrk", "memchr", "fopen", "tmpfile", "setlocale", "strerror",
             "localtime", "gmtime", "asctime", "ctime"]
CALLS = ["source.c_str()", "buffer.data()", "tree_sitter_python()", "tree_sitter_typescript()"] + [
    f"{space}{name}(arg)" for name in FUNCTIONS for space in ("std::", "")]
HIDDEN_FORMS = [(f"  auto at{start}{call}{end};", f"  std::string at{start}{call}{end};")
                for call in CALLS for start, end in ((" = ", ""), ("{", "}"), ("(", ")"))] + [
    ("  std::add_pointer_t<int> at = nullptr;", "  std::add_const_t<int> at = 0;"),
    ("  using At = std::add_pointer<int>::type;", "  using At = std::add_const<int>::type;"),
    ("  decltype(source.c_str()) at = source.c_str();", "  decltype(source.size()) at = source.size();"),
    ("  decltype(buffer.data()) at{};", "  decltype(buffer.size()) at{};"),
    ("  auto at = &value;", "  auto at = value;"),
    ("  auto at{&value};", "  auto at{value};"),
    ("  auto at(&value);", "  auto at(value);"),
    ("  at = &other;", "  at = other;"),
    ("  auto at = std::addressof(value);", "  auto at = std::ref(value);"),
    ("  auto at = std::to_address(it);", "  auto at = std::next(it);"),
    ("  auto at = std::data(buffer);", "  auto at = std::size(buffer);"),
    ("  using At = decltype(&value);", "  using At = decltype(value);"),
    ("  auto [at, size] = std::pair(source.data(), 1);", "  auto [at, size] = std::pair(source.size(), 1);"),
    ("  auto [at, size] = {source.data(), 1};", "  auto [at, size] = {source.size(), 1};"),
    ("  auto at =\n      source.data();", "  auto at =\n      source.size();")]
LOOPS = [("  while (!false) {", "  while (!done) {"), ("  while (!0) {", "  while (!n) {"),
         ("  for (;true;) {", "  for (; i < n;) {"), ("  for (int i = 0;; ++i) {", "  for (int i = 0; i < n; ++i) {"),
         ("  for (;\n       ;) {", "  for (;\n       i < n;) {")]
CALL_FORMS = [("  auto at = ::new Plan;", "  auto at = Plan{};", "raw new"),
              ("  (malloc)(4);", "  (make)(4);", "malloc/free")]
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
HELD_FORMS = [
    ("  if (entries[at] == nullptr) {", "  if (entries.empty()) {", NULLED),
    ("  if (nullptr != found) {", "  if (found) {", NULLED),
    ("  const bool gone = at ==\n      nullptr;", "  const bool gone = at ==\n      0;", NULLED),
    ("  return environment_of(*_NSGetEnviron());", "  return environment_of(own_environment());", CALLED),
    ("  const TSLanguage& language = *tree_sitter_go();", "  const Language& language = go_language();", CALLED),
    ("  planned.plan = *std::move(saved);", "  planned.plan = std::move(*saved);", CALLED),
    ("  return *items.begin();", "  return items.front();", CALLED),
    ("  use(**table());", "  use(table());", CALLED),
    ("  use(*(make()));", "  use(make());", CALLED),
    ("  const int first = *std::get<0>(pair);", "  const int first = std::get<0>(pair);", CALLED),
    ("  const bool full = !*ready->all.at(key)();", "  const bool full = !ready->all.at(key)();", CALLED),
    ("  if (full) {} *next() = 1;", "  if (full) {} next() = 1;", CALLED),
    ("  if (full) *next() = 1;", "  if (full) next() = 1;", CALLED),
    ("  else *next() = 1;", "  else next() = 1;", CALLED),
    ("  const bool more = count > *next();", "  const bool more = count > next();", CALLED),
    ("  const int half = count >> *next();", "  const int half = count >> next();", CALLED),
    ("  const int area = sizes[at] * *next();", "  const int area = sizes[at] * next();", CALLED),
    ("  entry = std::wstring_view(entry.data() + entry.size() + 1);", "  entry = entry.substr(entry.size() + 1);", SHIFTED),
    ("  std::string_view rest(text.data() + at, size);", "  std::string_view rest = text.substr(at, size);", SHIFTED),
    ("  const std::size_t gap = end.data() - start.data();", "  const std::size_t gap = end.size() - start.size();", SHIFTED),
    ("  view = std::string_view((text.data()) + 1);", "  view = std::string_view(text).substr(1);", SHIFTED),
    ("  text.data() += 1;", "  text = text.substr(1);", SHIFTED),
    ("  const char first = name.c_str()[0];", "  const char first = name[0];", SHIFTED),
    ("  view = std::string_view(1 + name.c_str());", "  view = std::string_view(name).substr(1);", SHIFTED),
    ("  const char last = buffer->data()[size - 1];", "  const char last = buffer->back();", SHIFTED),
    ("  view = std::string_view(at +\n      items[0]->data());", "  view = std::string_view(at +\n      items[0]->size());", SHIFTED)]
RESULT_FORMS = [
    ("std::expected<Plan, std::string> plan_of(int count);", "Plan plan_of(int count);"),
    ("  return std::unexpected(diff.new_path);", "  return TreeSteps{.cannot_split = diff.new_path};"),
    ("Result<Plan> plan_of(int count);", "std::optional<Plan> plan_of(int count);"),
    ("std::vector<Result <int>> counts;", "std::vector<int> counts;"),
    ("  const std :: expected<int, Error> count = 1;", "  const int expected = 1;")]
RESULT_HOME = "using Result = std::expected<T, Error>;"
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
        (f"  if ({name} == nullptr) {{", f"  if ({name}.empty()) {{", [NULLED]),
        (f"  use(*make_{name}());", f"  use(make_{name}());", [CALLED]),
        (f"  view = std::string_view({name}.data() + 1);", f"  view = std::string_view({name}).substr(1);", [SHIFTED]),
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
    name, src = rng.choice(NAMES), rel.startswith("src/")
    wrong, right = rng.choice(RESULT_FORMS)
    return [
        (wrong, right, [f"{PLAIN}: {wrong.strip()}"] if rel.startswith("src/core/") else []),
        (f"  throw {name};", f"  return {name};", [f"throw: throw {name};"] if src else []),
        ("  } catch (...) {", "  } catch (const Error& e) {", ["catch (...): } catch (...) {"] if src else []),
    ]


def forms(rng, rel):
    found = [(wrong, right, [f"{what}: {shown(wrong)}" for what in whats]) for wrong, right, whats in pointer_forms(rng)]
    return found + rule_forms(rng, rel)


def shown(line):
    return re.sub(r'"[^"]*"', lambda m: '"' + " " * (len(m.group(0)) - 2) + '"', line).strip()[:100]


def case(seed):
    rng = random.Random(seed)
    rel = rng.choice(RELS)
    bad, good, want = [], [], []
    for _ in range(rng.randint(1, 12)):
        if rng.random() < 0.3:
            line = rng.choice(KEEP)
            bad.append(line)
            good.append(line)
            continue
        wrong, right, findings = rng.choice(forms(rng, rel))
        bad.append(wrong)
        good.append(right)
        want += [f"{rel}:{len(bad)}: {what}" for what in findings]
    if not want:
        wrong, right, findings = forms(rng, rel)[0]
        bad.append(wrong)
        good.append(right)
        want += [f"{rel}:{len(bad)}: {what}" for what in findings]
    return rel, "\n".join(bad) + "\n", "\n".join(good) + "\n", want


def fixed():
    plan = "src/core/plan/plan.cpp"
    found = [(plan, bad, [f"{HIDDEN}: {bad.split(chr(10))[0].strip()}"], good) for bad, good in HIDDEN_FORMS]
    found += [(plan, bad, [f"loop without a bound: {bad.split(chr(10))[0].strip()}"], good) for bad, good in LOOPS]
    found += [(plan, bad, [f"{what}: {bad.split(chr(10))[0].strip()}"], good) for bad, good, what in HELD_FORMS]
    found += [(plan, bad, [f"{what}: {bad.strip()}"], good) for bad, good, what in CALL_FORMS]
    found += [("src/core/plan/plan.cpp", bad, [f"{POINTER}: {masked}"], bad.replace("int*", "int&")) for bad, masked in LEXED]
    found += [(rel, line, [f"{POINTER}: {line.strip()}"], None) for line in WIDE
              for rel in ("src/core/plan/plan.cpp", "src/streams_windows.cpp", "tests/unit/git/repo_test.cpp", "tests/bin/windows.cpp")]
    found += [(rel, bad, [f"{PLAIN}: {bad.strip()}"], good) for bad, good in RESULT_FORMS
              for rel in ("src/core/apply/steps.cpp", "src/core/include/core/base.hpp")]
    found += [(rel, bad, [], None) for bad, _ in RESULT_FORMS
              for rel in ("src/git/repo.cpp", "tests/unit/core/apply/steps_test.cpp")]
    twice = f"{RESULT_HOME} Result<int> count();"
    found += [("src/core/include/core/base.hpp", twice, [f"{PLAIN}: {twice}"], RESULT_HOME),
              ("src/core/include/core/plan/plan.hpp", RESULT_HOME, [f"{PLAIN}: {RESULT_HOME}"], None)]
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
