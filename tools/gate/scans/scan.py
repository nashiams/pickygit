import re
from pathlib import Path

from scans.config import scan_config
from text import STRING, blank, cpp_lex, hash_comment_lines, kind_of, line_count, line_of, line_starts, masked
from text import python_comments
from tree import git, read

MAX_FOLDER_LINES = 1000
MAX_FUNCTION_LINES = 60
TEST_BODY = re.compile(r"(?m)^TEST_CASE\w*\s*\((?:.*\}$|.*(?:\n(?!\}).*)*\n\})")
LINTED = ("src/", "tests/", "fuzz/")
ARGV_POINTERS = re.compile(
    r"\bint\s+main\s*\(\s*int\s+\w+\s*,\s*char\*\s+argv\[\]\s*\)"
    r"|\bstd::span<char\*>\s+\w+\(argv,"
    r"|\bLLVMFuzzerTestOneInput\s*\(\s*const\s+(std::)?uint8_t\*\s+\w+\s*,\s*(std::)?size_t\s+\w+\s*\)")
WIDE_ARGV_POINTERS = re.compile(
    r"\bint\s+wmain\s*\(\s*int\s+\w+\s*,\s*wchar_t\*\s+argv\[\]\s*\)|\bstd::span<wchar_t\*>\s+\w+\(argv,")
WINDOWS_TEST = re.compile(r"tests/.+_windows\.cpp")
POINTER_FUNCTIONS = (r"(std::)?(getenv|strchr|strrchr|strstr|strpbrk|memchr|fopen|tmpfile|setlocale|strerror|localtime"
                     r"|gmtime|asctime|ctime)|tree_sitter_\w+")
HIDDEN_POINTERS = re.compile(
    r"\badd_pointer(_t)?\b"
    r"|\b(addressof|to_address)\b|\bstd::data\s*\("
    r"|=\s*(?:[({]\s*)*&(?![&=])"
    r"|\bauto\b[^=({]*[({]\s*&(?![&=])"
    r"|\bdecltype\s*\(\s*&(?!&)"
    r"|\bdecltype\s*\([^;]*\.(c_str|data)\s*\(\s*\)"
    r"|\bauto\b\s*&{0,2}\s*\[[^\]]*\]\s*[=({:]\s*"
    r"(?:std::(?:make_)?(?:pair|tuple)\b[^;(){]*)?[({][^;()]*\.(c_str|data)\s*\("
    r"|\bauto\b[^;=({:)]*(=|\{|\()\s*[^;]*\.(c_str|data)\s*\(\s*\)\s*[)}]?\s*$"
    r"|\bauto\b[^;=({:)]*(=|\{|\()\s*(" + POINTER_FUNCTIONS + r")\s*\(")
HELD_POINTERS = [
    (re.compile(r"[=!]=\s*nullptr\b|\bnullptr\s*[=!]="), "compares with nullptr, which only a pointer needs"),
    (re.compile(r"(?:(?:[-(\[{,;?:!=&|+<~%^/]|\s(?:>>?|\*)\s|\b(?:return|co_return|co_yield|throw|else))\s*|[)}]\s*(?=\*\S))"
                r"(\*)(?:\s*\*)*\s*(?:\(|(?:::)?\w+"
                r"(?:\s*(?:::|\.|->)\s*~?\w+|\[[^\]\[]*\])*\s*(?:<[^<>;{}()]*(?:<[^<>;{}()]*>[^<>;{}()]*)*>)?\s*\()"),
     "dereferences a call's result, where a pointer can hide"),
    (re.compile(r"(?:(?:\.|->)(?:data|c_str)\s*\(\s*\)|(?<![\w>)\]])\((?:[\w:.\[\]]|->)*(?:\.|->)(?:data|c_str)\s*\(\s*\)\s*\))"
                r"\s*(?:[-+](?![-+>])|\[(?!\[))"
                r"|(?<![-+])[-+](?![-+=>])\s*(?:[\w:.\[\]]|->)*(?:\.|->)(?:data|c_str)\s*\(\s*\)"),
     "arithmetic on .data() or .c_str(), which is pointer arithmetic"),
]
ALWAYS = r"(?:true|1|!\s*false|!\s*0)"
UNBOUNDED = re.compile(rf"\bwhile\s*\(\s*{ALWAYS}\s*\)|\bfor\s*\((?:[^;()]|\([^()]*\))*;\s*(?:{ALWAYS}\s*)?;")
APPLE_MISSING = re.compile(r"\bstride_view\b|::stride\b")
RULES = [
    (r"\bgoto\b", "goto"), (r"\b(setjmp|longjmp)\b", "setjmp/longjmp"),
    (r"\b(malloc|calloc|realloc|free)\b\s*\)?\s*\(", "malloc/free"),
    (r"\bnew\b", "raw new"), (r"(?<!=)(?<!= )\bdelete\b", "raw delete"),
    (r"\b(reinterpret_cast|const_cast)\b", "reinterpret_cast/const_cast"),
    (r"\(\s*\*\s*\w*\s*\)\s*\(", "function pointer"),
    (r"\(\s*void\s*\)\s*[\w:(]", "(void) discards a value"),
]
SRC_RULES = [(r"\bthrow\b", "throw"), (r"catch\s*\(\s*\.\.\.\s*\)", "catch (...)")]
CORE_RESULT = re.compile(r"\bstd\s*::\s*(?:un)?expected\b|\bResult\s*<")
RESULT_HOME = ("src/core/include/core/base.hpp", "using Result = std::expected<T, Error>;")


def scan_cpp(rel, text):
    text = text.removeprefix("\ufeff")
    starts = line_starts(text)
    code = re.sub(r"(?m)^[ \t]*(?:#|%:).*$", blank, masked(text, cpp_lex(text)[0]))
    hidden = {line_of(starts, statement.start() + m.start())
              for statement in re.finditer(r"[^;]+", code) for m in HIDDEN_POINTERS.finditer(statement.group(0))}
    unbounded = {line_of(starts, m.start()) for m in UNBOUNDED.finditer(code)}
    held = {(line_of(starts, m.start(1) if pattern.groups else m.start()), what)
            for pattern, what in HELD_POINTERS for m in pattern.finditer(code)}
    rules = RULES + (SRC_RULES if rel.startswith("src/") else [])
    wide = WINDOWS_TEST.fullmatch(rel)
    errs = []
    for no, line in enumerate(code.split("\n"), 1):
        s = line.strip()
        found = [what for pattern, what in rules if re.search(pattern, line)]
        found += ["loop without a bound"] if no in unbounded else []
        if re.search(r"\w\s*\*\s*\*\s*\w", line) and "argv" not in line:
            found.append("two levels of indirection")
        allowed = ARGV_POINTERS.sub("", WIDE_ARGV_POINTERS.sub("", line) if wide else line)
        if re.search(r"(?<!operator)(?<=[\w>\]])\*", allowed):
            found.append("pointer type, which rule 9 allows only in main's argv and the fuzz entry point")
        if no in hidden:
            found.append("pointer held without a written *, which rule 9 forbids")
        found += [what for _, what in HELD_POINTERS if (no, what) in held]
        if rel.startswith("src/core/") and CORE_RESULT.search(line) and (rel, s) != RESULT_HOME:
            found.append("core returns plain values, so rule 7 keeps Result and std::expected out of src/core")
        if APPLE_MISSING.search(line):
            found.append("missing from Apple clang's libc++ on macos-15, so the macOS CI build fails "
                         "(CI run 48951705967)")
        errs += [f"{rel}:{no}: {what}: {s[:100]}" for what in found]
    return errs


def scan_tests(root, files):
    errs = []
    corpus_call = re.compile(r"\breal_(?:diff|commit)\s*\([^;()]*\)")
    corpus_readme = re.compile(r'"(?:[\w.-]+/)*README(?:\.\w+)?"')
    prose = re.compile(r"README|CHANGELOG|SECURITY|LICENSE|CMakeLists|plan\.txt")
    source = re.compile(r"README|CHANGELOG|SECURITY|LICENSE|\.md\b|CMakeLists|plan\.txt|\.cpp\b|\.hpp\b|src/")
    for rel in files:
        if not rel.startswith("tests/") or rel.startswith("tests/fixtures/"):
            continue
        text = read(root / rel)
        kind = kind_of(Path(rel))
        if kind == "cpp":
            code = masked(text, cpp_lex(text)[0])
            carried = [call.span() for call in corpus_call.finditer(code)]
            literals = [text[m.start():m.end()] for m in re.finditer(r'"[^"]*"', code)
                        if not (corpus_readme.fullmatch(text[m.start():m.end()])
                                and any(first <= m.start() < end for first, end in carried))]
            errs += [f"{rel}: test names a prose or source file: {x[:80]}" for x in literals if prose.search(x)]
            if re.match(r"tests/(unit|bin)/", rel) and not rel.endswith("_test.cpp") and re.search(r"\bTEST_CASE\w*\s*\(", code):
                errs.append(f"{rel}: a TEST_CASE outside a *_test.cpp file, so no ctest entry runs it")
            for chunk in re.split(r"\bTEST_CASE\s*\(", text)[1:]:
                if not re.search(r"\b(CHECK|REQUIRE)\w*\s*\(", chunk):
                    errs.append(f"{rel}: TEST_CASE({chunk.split(chr(10), 1)[0][:60]} has no CHECK or REQUIRE")
            errs += [f"{rel}: a TEST_CASE of {held} lines, limit {MAX_FUNCTION_LINES}: {text[m.start():].split(chr(10), 1)[0][:60]}"
                     for m in TEST_BODY.finditer(code) if (held := line_count(m.group(0))) > MAX_FUNCTION_LINES]
            errs += [f"{rel}: assertion that cannot fail: {m.group(0)}"
                     for m in re.finditer(r"\b(CHECK|REQUIRE)\s*\(\s*(true|1|!false)\s*\)", text)]
        elif kind == "cmake":
            errs += [f"{rel}: test reads a prose or source file: {m.group(0)[:80]}"
                     for m in re.finditer(r"file\s*\(\s*(READ|STRINGS)\s+([^\s)]+)", text) if source.search(m.group(2))]
    return errs


def scan_file(rel, text, kind, floor):
    errs = []
    linted = rel.startswith(LINTED)
    if Path(rel).name == ".clang-format-ignore":
        errs.append(f"{rel}: .clang-format-ignore would switch off the format rule")
    if (not linted or kind == "cmake") and re.search(r"NOLIN[T]", text):
        errs.append(f"{rel}: NOLIN" "T")
    if kind == "cpp" and not linted:
        errs.append(f"{rel}: C++ outside src/, tests/ and fuzz/, where no lint looks")
    elif kind == "cpp":
        errs += scan_cpp(rel, text)
    elif kind in ("cmake", "yaml", "sh", "hashline"):
        errs += [f"{rel}:{no}: comment" for no in hash_comment_lines(text, kind)]
    elif kind == "python":
        errs += [f"{rel}:{no}: {what}" for no, what in python_comments(text)]
    elif kind == "md" and "<!--" in text:
        errs.append(f"{rel}: html comment")
    elif kind == "lua":
        quoted = STRING.pattern + r"|'(?:[^'\\]|\\.)*'"
        lines = enumerate(text.split("\n"), 1)
        errs += [f"{rel}:{no}: comment" for no, line in lines if "--" in re.sub(quoted, "", line)]
    if kind in ("cmake", "yaml", "sh", "json"):
        starts = line_starts(text)
        loose = r"-Wno-|/wd\d|(?<![\w-])-w(?![\w-])|CLANG_TIDY\"?\s*[:\s]\s*\"\"|SKIP_LINTING|--no-warnings"
        errs += [f"{rel}:{line_of(starts, m.start())}: loosens a warning or tidy: {m.group(0)}"
                 for m in re.finditer(loose, text)]
    if kind == "cmake" and re.search(r"(?is)include_directories\s*\([^)]*fixtures", text):
        errs.append(f"{rel}: an include folder points into tests/fixtures")
    want = f"cmake_minimum_required(VERSION {floor})" if floor else None
    if want and rel.startswith(("tools/", "tests/")) and rel.endswith(".cmake") and text.split("\n", 1)[0] != want:
        errs.append(f"{rel}: a cmake -P script must start with {want}, or older CMake runs it with OLD policies")
    if not linted and "vcpkg_installed" in rel.lower():
        errs.append(f"{rel}: vcpkg_installed in a path hides the file from clang-tidy")
    return errs


def scan_sizes(root, files):
    direct = {}
    for rel in files:
        data = (root / rel).read_bytes()
        folder = rel.rsplit("/", 1)[0] if "/" in rel else "."
        linted = f"{folder}/".startswith(LINTED) and not f"{folder}/".startswith("tests/fixtures/")
        if b"\0" not in data and not linted:
            direct[folder] = direct.get(folder, 0) + line_count(data.decode("latin-1"))
    return [f"{folder}: its files hold {total} lines, limit {MAX_FOLDER_LINES} per folder"
            for folder, total in sorted(direct.items()) if total > MAX_FOLDER_LINES]


def scan_index(repo):
    errs = []
    for line in git(repo, "ls-files", "-s").split("\n"):
        path = line.split("\t", 1)[-1]
        if line.startswith("120000 "):
            errs.append(f"symlink is tracked: {path}")
        if ";" in path:
            errs.append(f"a ; in a tracked path splits it in CMake's lists: {path}")
        if path == "proofs.txt":
            errs.append("proofs.txt is tracked: it belongs only in the top commit of a wip/**-proof* branch, "
                        "which runs only the proofs")
    crlf = git(repo, "grep", "-I", "-l", "\r", "HEAD", ok=(0, 1))
    if crlf.strip():
        errs.append("files with CRLF line endings:\n" + crlf.rstrip())
    return errs


def scan(repo, root, files):
    errs = []
    top = root / "CMakeLists.txt"
    floor = re.search(r"cmake_minimum_required\(VERSION ([\d.]+)\)", read(top)) if top.is_file() else None
    for rel in files:
        if rel.startswith("tests/fixtures/"):
            continue
        kind = kind_of(root / rel)
        if kind is None and rel.startswith(LINTED):
            kind = "cpp"
        try:
            text = read(root / rel)
        except UnicodeDecodeError as e:
            errs.append(f"{rel}: not UTF-8: {e.reason} at byte {e.start}")
            continue
        errs += scan_file(rel, text, kind, floor.group(1) if floor else None)
    errs += scan_sizes(root, files) + scan_tests(root, files) + scan_config(root, files) + scan_index(repo)
    return not errs, errs
