import re
from pathlib import Path

from text import cpp_lex, kind_of, masked
from tree import git, tracked_files

CPP_OPS = [(r"==", "!="), (r"!=", "=="), (r"<=", "<"), (r">=", ">"), (r" < ", " <= "), (r" > ", " >= "),
           (r"&&", "||"), (r"\|\|", "&&"), (r"\btrue\b", "false"), (r"\bfalse\b", "true"),
           (r"!(?!=)", ""), (r" \+ ", " - "), (r" - ", " + "), (r"\bmin\b", "max"), (r"\bmax\b", "min"),
           (r"\bfront\(\)", "back()"), (r"\bback\(\)", "front()"), (r"\bcontinue\b", "break"),
           (r"\bbreak\b", "continue")]
CMAKE_OPS = [(r"\bGREATER\b", "GREATER_EQUAL"), (r"\bGREATER_EQUAL\b", "GREATER"), (r"\bLESS\b", "LESS_EQUAL"),
             (r"\bLESS_EQUAL\b", "LESS"), (r"\bEQUAL\b", "LESS"), (r"\bNOT\s+", ""), (r"\bAND\b", "OR"),
             (r"\bOR\b", "AND"), (r"\bSTREQUAL\b", "MATCHES"), (r"\bMATCHES\b", "STREQUAL"),
             (r"\s+ENCODING\s+[\w-]+", "")]
CMAKE_BLOCKS = (r"^(if|elseif|else|endif|foreach|endforeach|while|endwhile|function|endfunction|macro|"
                r"endmacro|block|endblock|cmake_minimum_required|cmake_policy|include_guard)\b")
LINT = "tools/lint.cmake"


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


def cpp_line(rel, no, line, code, enums):
    found = []
    for pat, rep in CPP_OPS:
        for m in re.finditer(pat, code):
            found.append((rel, no, line[:m.start()] + rep + line[m.end():]))
    for m in re.finditer(r"(?<=[\w\])])\[([^\[\]]+)\]", code):
        if m.group(1).strip() not in ("0", ""):
            found.append((rel, no, line[:m.start(1)] + "0" + line[m.end(1):]))
    cond = re.match(r"^(\s*(?:\} else )?if \()(.*)(\) \{)$", code)
    if cond and code.count("(") == code.count(")"):
        found.append((rel, no, line[:cond.end(1)] + "!(" + line[cond.end(1):cond.start(3)] + ")" + line[cond.start(3):]))
    for token in re.finditer(r"[A-Za-z_]\w*|\.?\d(?:[eEpP][+-]|'\w|[\w.])*", code):
        m = re.fullmatch(r"(0[xX]([0-9A-Fa-f]+)|\d+)[uUlLzZ]*", token.group(0))
        if not m:
            continue
        at, end = token.start(), token.start() + m.end(1)
        octal = m.group(2) is None and len(m.group(1)) > 1 and m.group(1).startswith("0")
        n = int(m.group(2), 16) if m.group(2) else int(m.group(1), 8 if octal else 10)
        for v in (n + 1, n - 1) if n > 0 else (n + 1,):
            digits = (f"{v:0{len(m.group(2))}{'x' if m.group(2).islower() else 'X'}}" if m.group(2)
                      else f"0{v:o}" if octal else str(v))
            found.append((rel, no, line[:at] + (m.group(1)[:2] if m.group(2) else "") + digits + line[end:]))
    for start, op, end, stop in operand_drops(code):
        found.append((rel, no, line[:start] + line[end:stop].lstrip() + line[stop:]))
        found.append((rel, no, line[:op].rstrip() + line[stop:]))
    for m in re.finditer(r'"(?:[^"\\]|\\.)*"', line):
        if code[m.start()] == '"' and not line[:m.start()].rstrip().endswith(("R", "extern")):
            found.append((rel, no, line[:m.start() + 1] + "x" + line[m.start() + 1:]))
            if " " not in m.group(0):
                for piece in re.finditer(r"\\.|.", m.group(0)[1:-1]):
                    at = m.start() + 1 + piece.start()
                    found.append((rel, no, line[:at] + line[at + len(piece.group(0)):]))
    for m in re.finditer(r"(?=\b(\w+)::(\w+)\b)", code):
        members = enums.get(m.group(1))
        if members and m.group(2) in members and len(members) > 1:
            nxt = members[(members.index(m.group(2)) + 1) % len(members)]
            found.append((rel, no, line[:m.start(2)] + nxt + line[m.end(2):]))
    s = code.strip()
    if (re.match(r"^(?:::)?[A-Za-z_][\w:]*(?:(?:\.|->)[A-Za-z_]\w*)*\s*\(.*\)\s*;$", s)
            and not re.match(r"^(return|if|while|for|switch|case)\b", s)):
        found.append((rel, no, None))
    em = re.search(r"enum\s+class\s+\w+[^{]*\{([^}]*)\}", code)
    if em:
        names = [x.strip() for x in em.group(1).split(",") if x.strip()]
        for i in range(len(names) - 1):
            swapped = names[:i] + [names[i + 1], names[i]] + names[i + 2:]
            found.append((rel, no, line[:em.start(1)] + " " + ", ".join(swapped) + " " + line[em.end(1):]))
    return found


def cmake_line(rel, no, line):
    found = []
    s = line.strip()
    unq = re.sub(r'"(?:[^"\\]|\\.)*"', lambda m: " " * len(m.group(0)), line)
    for pat, rep in CMAKE_OPS:
        for m in re.finditer(pat, unq):
            found.append((rel, no, line[:m.start()] + rep + line[m.end():]))
    for m in re.finditer(r"(?<![\w.$])(\d+)(?![\w.])", line):
        n = int(m.group(1))
        found.append((rel, no, line[:m.start()] + str(n + 1) + line[m.end():]))
        if n > 0:
            found.append((rel, no, line[:m.start()] + str(n - 1) + line[m.end():]))
    for m in re.finditer(r'"(?:[^"\\]|\\.)*"', line):
        found.append((rel, no, line[:m.start() + 1] + "x" + line[m.start() + 1:]))
        for t in re.finditer(r"\\\\.|\\.|[\^$?*+]", m.group(0)[1:-1]):
            at = m.start() + 1 + t.start()
            found.append((rel, no, line[:at] + line[at + len(t.group(0)):]))
        if re.search(r"\b(MATCHES|REGEX)\b", unq) or not s.startswith("report("):
            for at in range(m.start() + 1, m.end() - 1):
                found.append((rel, no, line[:at] + line[at + 1:]))
    if re.match(r"^\w+\s*\(.*\)$", s) and not re.match(CMAKE_BLOCKS, s, re.I):
        found.append((rel, no, None))
    return found


def every_mutant(root, tracked, windows):
    sources = [r for r in tracked if r.startswith("src/") and kind_of(Path(r)) == "cpp"]
    files = [r for r in sources if r.endswith("_windows.cpp") == windows]
    files += [r for r in [LINT] if (root / r).is_file() and not windows]
    enums = {}
    for rel in sources:
        text = (root / rel).read_text(encoding="utf-8", errors="replace")
        for m in re.finditer(r"enum\s+class\s+(\w+)(?:\s*:\s*[\w:]+)?\s*\{([^}]*)\}", masked(text, cpp_lex(text)[0])):
            enums[m.group(1)] = [x.split("=")[0].strip() for x in m.group(2).split(",") if x.strip()]
    found = []
    for rel in files:
        text = (root / rel).read_text(encoding="utf-8", errors="replace")
        lines = text.split("\n")
        if kind_of(Path(rel)) == "cpp":
            for no, (line, code) in enumerate(zip(lines, masked(text, cpp_lex(text)[0]).split("\n"))):
                if not code.strip().startswith("#"):
                    found += cpp_line(rel, no, line, code, enums)
        else:
            for no, line in enumerate(lines):
                if line.strip() and not line.strip().startswith("#"):
                    found += cmake_line(rel, no, line)
    return list(dict.fromkeys(found))


def changed_lines(repo, base):
    rc, out, _ = git(repo, "diff", "-U0", "--no-renames", "--no-ext-diff", "--src-prefix=a/", "--dst-prefix=b/",
                     base, "HEAD", "--", "src", LINT)
    if rc != 0:
        raise RuntimeError(f"git diff against {base} failed")
    changed, rel, header = {}, None, False
    for line in out.split("\n"):
        if line.startswith("diff --git "):
            rel, header = None, True
        elif header and line.startswith('+++ "'):
            raise RuntimeError(f"git quotes this changed path, so its lines cannot be read: {line[4:]}")
        elif header and line.startswith("+++ b/"):
            rel = line[6:].removesuffix("\t")
        elif line.startswith("@@") and rel:
            header = False
            m = re.search(r"\+(\d+)(?:,(\d+))?", line)
            first, count = int(m.group(1)), int(m.group(2) or 1)
            changed.setdefault(rel, set()).update(range(first, first + count))
    return changed


def pick(repo, root, base, windows):
    found = every_mutant(root, tracked_files(repo, root), windows)
    if base is not None:
        changed = changed_lines(repo, base)
        found = [m for m in found if m[1] + 1 in changed.get(m[0], ())]
    return sorted(found, key=lambda m: (m[0], m[1]))


def shard(mutants, index, count):
    return mutants[index - 1::count]
