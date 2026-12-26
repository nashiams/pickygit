import ast
import bisect
import io
import re
import tokenize
from pathlib import Path

from tree import read

LINT_RULES = Path(__file__).resolve().parents[1] / "lint.cmake"
CPP_EXT = tuple("." + e for e in re.search(r'set\(cpp "([^"]+)"\)', read(LINT_RULES)).group(1).split("|"))
STRING = re.compile(r'"(?:[^"\\]|\\.)*"')


def kind_of(path):
    name = path.name.lower()
    base = name[:-3] if name.endswith(".in") else name
    if base.endswith(CPP_EXT):
        return "cpp"
    if base == "cmakelists.txt" or base.endswith(".cmake"):
        return "cmake"
    if base.endswith((".yml", ".yaml")) or base in (".clang-format", ".clang-tidy"):
        return "yaml"
    if base.endswith(".sh"):
        return "sh"
    if base in (".gitignore", ".gitattributes", "codeowners"):
        return "hashline"
    if base.endswith(".md"):
        return "md"
    if base.endswith(".lua"):
        return "lua"
    if base.endswith(".json"):
        return "json"
    if base.endswith(".py"):
        return "python"
    return None


def cpp_lex(text):
    n = len(text)
    kinds = ["c"] * n
    comments = []
    i = 0
    raw = re.compile(r'(?:u8|u|U|L)?R"([^()\\ \t\n]{0,16})\(')
    word = re.compile(r"\d(?:[eEpP][+-]|'\w|[\w.])*|[A-Za-z_]\w*")
    while i < n:
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            kinds[i:j] = ["k"] * (j - i)
            comments.append(i)
            i = j
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            kinds[i:j] = ["k"] * (j - i)
            comments.append(i)
            i = j
            continue
        m = raw.match(text, i)
        if m:
            close = ")" + m.group(1) + '"'
            end = text.find(close, m.end())
            end = n if end < 0 else end
            kinds[m.end():end] = ["s"] * (end - m.end())
            i = end + len(close)
            continue
        m = word.match(text, i)
        if m:
            i = m.end()
            continue
        ch = text[i]
        if ch in "\"'":
            j = i + 1
            while j < n and text[j] != ch and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            kinds[i + 1:j] = ["s"] * (max(j, i + 1) - (i + 1))
            i = j + 1
            continue
        i += 1
    return kinds, comments


def line_starts(text):
    return [0] + [m.end() for m in re.finditer("\n", text)]


def line_of(starts, pos):
    return bisect.bisect_right(starts, pos)


def masked(text, kinds):
    return "".join(ch if k == "c" or ch == "\n" else " " for ch, k in zip(text, kinds))


def blank(match):
    return " " * len(match.group(0))


def line_count(data):
    return data.count("\n") + (1 if data and not data.endswith("\n") else 0)


def hash_comment_lines(text, kind):
    found = []
    if kind == "cmake":
        text = re.sub(r"\[(=*)\[.*?\]\1\]", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    for no, line in enumerate(text.split("\n"), 1):
        if kind == "sh" and no == 1 and line.startswith("#!"):
            continue
        if kind == "hashline":
            if line.lstrip().startswith("#"):
                found.append(no)
            continue
        stripped = STRING.sub(blank, line)
        if kind in ("yaml", "sh"):
            stripped = re.sub(r"'[^']*'", blank, stripped)
            if re.search(r"(^|\s)#", stripped):
                found.append(no)
        elif "#" in stripped:
            found.append(no)
    return found


def python_comments(text):
    try:
        tree = ast.parse(text)
    except (SyntaxError, ValueError) as e:
        return [(getattr(e, "lineno", None) or 0, f"does not parse: {getattr(e, 'msg', e)}")]
    tokens = tokenize.generate_tokens(io.StringIO(text).readline)
    found = [(t.start[0], "comment") for t in tokens if t.type == tokenize.COMMENT]
    found += [(n.lineno, "docstring") for n in ast.walk(tree) if isinstance(n, ast.Expr) and (
        isinstance(n.value, ast.JoinedStr)
        or isinstance(n.value, ast.Constant) and isinstance(n.value.value, (str, bytes)))]
    return sorted(found)
