import bisect
import re

CPP_EXT = (".cpp", ".hpp", ".h", ".cc", ".cxx", ".ipp")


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
    return None


def cpp_lex(text):
    n = len(text)
    kinds = ["c"] * n
    comments = []
    i = 0
    raw = re.compile(r'(?:u8|u|U|L)?R"([^()\\ \t\n]{0,16})\(')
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
        if m and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            close = ")" + m.group(1) + '"'
            end = text.find(close, m.end())
            end = n if end < 0 else end
            kinds[m.end():end] = ["s"] * (end - m.end())
            i = end + len(close)
            continue
        ch = text[i]
        if ch == "'" and i > 0 and text[i - 1].isdigit() and i + 1 < n and text[i + 1].isalnum():
            i += 1
            continue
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
        stripped = re.sub(r'"(?:[^"\\]|\\.)*"', lambda m: " " * len(m.group(0)), line)
        if kind in ("yaml", "sh"):
            stripped = re.sub(r"'[^']*'", lambda m: " " * len(m.group(0)), stripped)
            if re.search(r"(^|\s)#", stripped):
                found.append(no)
        elif "#" in stripped:
            found.append(no)
    return found


def operand_drops(code):
    found = []
    for m in re.finditer(r"&&|\|\|", code):
        i, depth = m.start(), 0
        while i > 0:
            c = code[i - 1]
            if c in ")]":
                depth += 1
            elif c in "([" and depth == 0:
                break
            elif c in "([":
                depth -= 1
            elif depth == 0 and (c in ",;{?" or code[i - 2:i] in ("&&", "||") or (
                    c == "=" and code[i - 2:i - 1] not in ("=", "!", "<", ">") and code[i:i + 1] != "=")):
                break
            i -= 1
        j, depth = m.end(), 0
        while j < len(code):
            c = code[j]
            if c in "([":
                depth += 1
            elif c in ")]" and depth == 0:
                break
            elif c in ")]":
                depth -= 1
            elif depth == 0 and (c in ",;}?" or code[j:j + 2] in ("&&", "||")):
                break
            j += 1
        lead = re.match(r"\s*(?:(?:co_)?return\b\s*)?", code[i:m.start()])
        start = i + lead.end()
        if code[start:m.start()].strip() and code[m.end():j].strip():
            found.append((start, m.start(), m.end(), j))
    return found
