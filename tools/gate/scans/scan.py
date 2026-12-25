import os
import re
from pathlib import Path

from scans.config import scan_config
from text import cpp_lex, hash_comment_lines, kind_of, line_of, line_starts, masked, python_comments
from tree import git

MAX_FOLDER_LINES = 1000
BUDGETS = {"src/core": 2800, "src/tui": 2000, "src/git": 600, "src/app": 600, "src/lang": 750,
           "src/cli": 300, "src/check": 250, "nvim": 150}
ARGV_POINTERS = re.compile(
    r"\bint\s+main\s*\(\s*int\s+\w+\s*,\s*char\*\s+argv\[\]\s*\)"
    r"|\bstd::span<char\*>\s+\w+\(argv,"
    r"|\bLLVMFuzzerTestOneInput\s*\(\s*const\s+(std::)?uint8_t\*\s+\w+\s*,\s*(std::)?size_t\s+\w+\s*\)")
WIDE_ARGV_POINTERS = re.compile(r"\bint\s+wmain\s*\(\s*int\s+\w+\s*,\s*wchar_t\*\s+argv\[\]\s*\)|\bstd::span<wchar_t\*>\s+\w+\(argv,")
WINDOWS_TEST = re.compile(r"tests/.+_windows\.cpp")
POINTER_FUNCTIONS = (r"(std::)?(getenv|strchr|strrchr|strstr|strpbrk|memchr|fopen|tmpfile|setlocale|strerror|localtime|gmtime"
                     r"|asctime|ctime)|tree_sitter_\w+")
HIDDEN_POINTERS = re.compile(
    r"\badd_pointer(_t)?\b"
    r"|\bdecltype\s*\([^;]*\.(c_str|data)\s*\(\s*\)"
    r"|\bauto\b[^;=({]*(=|\{|\()\s*[^;]*\.(c_str|data)\s*\(\s*\)\s*[)}]?\s*;"
    r"|\bauto\b[^;=({]*(=|\{|\()\s*(" + POINTER_FUNCTIONS + r")\s*\(")
APPLE_MISSING = re.compile(r"\bstride_view\b|::stride\b")
RULES = [
    (r"\bgoto\b", "goto"), (r"\b(setjmp|longjmp)\b", "setjmp/longjmp"),
    (r"\b(malloc|calloc|realloc)\s*\(|\bfree\s*\(", "malloc/free"),
    (r"(?<![\w:])new\b", "raw new"), (r"(?<!=)(?<!= )\bdelete\b", "raw delete"),
    (r"\b(reinterpret_cast|const_cast)\b", "reinterpret_cast/const_cast"),
    (r"while\s*\(\s*(true|1)\s*\)|for\s*\(\s*;\s*;\s*\)", "loop without a bound"),
    (r"\(\s*\*\s*\w*\s*\)\s*\(", "function pointer"),
    (r"\(\s*void\s*\)\s*[\w:(]", "(void) discards a value"),
]
SRC_RULES = [(r"\bthrow\b", "throw"), (r"catch\s*\(\s*\.\.\.\s*\)", "catch (...)")]


def directive(rel, no, s, raw):
    errs = []
    d = re.match(r"#\s*(\w+)\s*(\S*)", s)
    inc = re.match(r"\s*(?:#|%:)\s*include\s*[<\"]([^>\"]*)", raw)
    if inc:
        target = inc.group(1).replace("\\", "/")
        resolved = os.path.normpath(os.path.join(os.path.dirname(rel), target)).replace("\\", "/")
        if (".." in target.split("/") or target.startswith("/") or re.match(r"[A-Za-z]:", target)
                or resolved.startswith("tests/fixtures/")):
            errs.append(f"{rel}:{no}: #include reaches outside the scanned folders: {target}")
        if not re.fullmatch(r"[^.]+|.*\.(cpp|hpp|h|cc|cxx|ipp)", target.rsplit("/", 1)[-1].lower()):
            errs.append(f"{rel}:{no}: #include names a file that is not C++: {target}")
    name, arg = (d.group(1), d.group(2)) if d else ("", "")
    if not (name == "include" or (name == "pragma" and arg == "once") or (
            name == "define" and arg.startswith("PICKYGIT_ASSERT(") and rel.endswith("base.hpp"))):
        errs.append(f"{rel}:{no}: preprocessor directive #{name} {arg}".rstrip())
    if "##" in s or "__VA_ARGS__" in s:
        errs.append(f"{rel}:{no}: token pasting or __VA_ARGS__")
    return errs


def scan_cpp(rel, text):
    text = text.removeprefix("\ufeff")
    kinds, comments = cpp_lex(text)
    starts = line_starts(text)
    errs = [f"{rel}:{line_of(starts, pos)}: comment" for pos in comments]
    rules = RULES + (SRC_RULES if rel.startswith("src/") else [])
    wide = WINDOWS_TEST.fullmatch(rel)
    raw_lines = text.split("\n")
    for no, line in enumerate(masked(text, kinds).split("\n"), 1):
        s = line.strip()
        if line.rstrip("\r").endswith("\\"):
            errs.append(f"{rel}:{no}: line splice")
        if re.search(r"\b(_Pragma|__pragma)\b", line):
            errs.append(f"{rel}:{no}: _Pragma or __pragma")
        if s.startswith("%:"):
            s = "#" + s[2:]
        if s.startswith("#"):
            errs += directive(rel, no, s, raw_lines[no - 1])
            continue
        errs += [f"{rel}:{no}: {what}: {s[:100]}" for pattern, what in rules if re.search(pattern, line)]
        if re.search(r"\w\s*\*\s*\*\s*\w", line) and "argv" not in line:
            errs.append(f"{rel}:{no}: two levels of indirection: {s[:100]}")
        if re.search(r"(?<!operator)(?<=[\w>\]])\*", ARGV_POINTERS.sub("", WIDE_ARGV_POINTERS.sub("", line) if wide else line)):
            errs.append(f"{rel}:{no}: pointer type, which rule 9 allows only in main's argv and the fuzz entry point: {s[:100]}")
        if HIDDEN_POINTERS.search(line):
            errs.append(f"{rel}:{no}: pointer held without a written *, which rule 9 forbids: {s[:100]}")
        if APPLE_MISSING.search(line):
            errs.append(f"{rel}:{no}: missing from Apple clang's libc++ on macos-15, so the macOS CI build fails "
                        f"(CI run 48951705967): {s[:100]}")
    return errs


def scan_tests(root, files):
    errs = []
    prose = re.compile(r"README|CHANGELOG|SECURITY|LICENSE|CMakeLists|plan\.txt")
    source = re.compile(r"README|CHANGELOG|SECURITY|LICENSE|\.md\b|CMakeLists|plan\.txt|\.cpp\b|\.hpp\b|src/")
    for rel in files:
        if not rel.startswith("tests/") or rel.startswith("tests/fixtures/"):
            continue
        text = (root / rel).read_text(encoding="utf-8", errors="replace")
        kind = kind_of(Path(rel))
        if kind == "cpp":
            kinds, _ = cpp_lex(text)
            errs += [f"{rel}: test names a prose or source file: {m.group(0)[:80]}" for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', text)
                     if kinds[m.start()] == "c" and prose.search(m.group(1))]
            for chunk in re.split(r"\bTEST_CASE\s*\(", text)[1:]:
                if not re.search(r"\b(CHECK|REQUIRE)\w*\s*\(", chunk):
                    errs.append(f"{rel}: TEST_CASE({chunk.split(chr(10), 1)[0][:60]} has no CHECK or REQUIRE")
            errs += [f"{rel}: assertion that cannot fail: {m.group(0)}" for m in re.finditer(r"\b(CHECK|REQUIRE)\s*\(\s*(true|1|!false)\s*\)", text)]
        elif kind == "cmake":
            errs += [f"{rel}: test reads a prose or source file: {m.group(0)[:80]}"
                     for m in re.finditer(r"file\s*\(\s*(READ|STRINGS)\s+([^\s)]+)", text) if source.search(m.group(2))]
    return errs


def scan_file(rel, text, kind, floor):
    errs = []
    if Path(rel).name == ".clang-format-ignore":
        errs.append(f"{rel}: .clang-format-ignore would switch off the format rule")
    if re.search(r"NOLIN[T]", text):
        errs.append(f"{rel}: NOLIN" "T")
    if kind == "cpp":
        errs += scan_cpp(rel, text)
    elif kind in ("cmake", "yaml", "sh", "hashline"):
        errs += [f"{rel}:{no}: comment" for no in hash_comment_lines(text, kind)]
    elif kind == "python":
        errs += [f"{rel}:{no}: {what}" for no, what in python_comments(text)]
    elif kind == "md" and "<!--" in text:
        errs.append(f"{rel}: html comment")
    elif kind == "lua":
        errs += [f"{rel}:{no}: comment" for no, line in enumerate(text.split("\n"), 1)
                 if re.search(r"--", re.sub(r'"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'', "", line))]
    if kind in ("cmake", "yaml", "sh", "json"):
        starts = line_starts(text)
        errs += [f"{rel}:{line_of(starts, m.start())}: loosens a warning or tidy: {m.group(0)}" for m in re.finditer(
            r"-Wno-|/wd\d|(?<![\w-])-w(?![\w-])|CLANG_TIDY\"?\s*[:\s]\s*\"\"|SKIP_LINTING|--no-warnings", text)]
    if kind == "cmake" and re.search(r"(?is)include_directories\s*\([^)]*fixtures", text):
        errs.append(f"{rel}: an include folder points into tests/fixtures")
    want = f"cmake_minimum_required(VERSION {floor})" if floor else None
    if want and rel.startswith(("tools/", "tests/")) and rel.endswith(".cmake") and text.split("\n", 1)[0] != want:
        errs.append(f"{rel}: a cmake -P script must start with {want}, or older CMake runs it with OLD policies")
    if "vcpkg_installed" in rel.lower():
        errs.append(f"{rel}: vcpkg_installed in a path hides the file from clang-tidy")
    if rel.startswith(("src/", "tests/", "fuzz/")) and text.count("\n") > 400:
        errs.append(f"{rel}: {text.count(chr(10))} lines > 400")
    return errs


def scan_sizes(root, files):
    errs, direct = [], {}
    for rel in files:
        data = (root / rel).read_bytes()
        if b"\0" not in data:
            folder = rel.rsplit("/", 1)[0] if "/" in rel else "."
            direct[folder] = direct.get(folder, 0) + data.count(b"\n") + (1 if data and not data.endswith(b"\n") else 0)
    errs += [f"{folder}: its files hold {total} lines, limit {MAX_FOLDER_LINES} per folder"
             for folder, total in sorted(direct.items()) if total > MAX_FOLDER_LINES]
    for folder, budget in BUDGETS.items():
        total = sum((root / f).read_text(encoding="utf-8", errors="replace").count("\n") for f in files if f.startswith(folder + "/"))
        if total > budget:
            errs.append(f"{folder}: {total} lines > budget {budget}")
    return errs


def scan_index(repo):
    errs = []
    for line in git(repo, "ls-files", "-s")[1].split("\n"):
        path = line.split("\t", 1)[-1]
        if line.startswith("120000 "):
            errs.append(f"symlink is tracked: {path}")
        if ";" in path:
            errs.append(f"a ; in a tracked path splits it in CMake's lists: {path}")
        if path == "proofs.txt":
            errs.append("proofs.txt is tracked: it belongs only in the top commit of a wip/**-proof* branch, which runs only the proofs")
    crlf = git(repo, "grep", "-I", "-l", "\r", "HEAD")[1]
    if crlf.strip():
        errs.append("files with CRLF line endings:\n" + crlf.rstrip())
    return errs


def scan(repo, root, files):
    errs = []
    top = root / "CMakeLists.txt"
    floor = re.search(r"cmake_minimum_required\(VERSION ([\d.]+)\)", top.read_text(encoding="utf-8", errors="replace")) if top.is_file() else None
    for rel in files:
        if rel.startswith("tests/fixtures/"):
            continue
        kind = kind_of(root / rel)
        if kind is None and rel.startswith(("src/", "tests/")):
            kind = "cpp"
        errs += scan_file(rel, (root / rel).read_text(encoding="utf-8", errors="replace"), kind, floor.group(1) if floor else None)
    errs += scan_sizes(root, files) + scan_tests(root, files) + scan_config(root, files) + scan_index(repo)
    return not errs, errs
