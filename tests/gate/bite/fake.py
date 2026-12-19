import fnmatch
import json
import re
import sys
from pathlib import Path

STYLE = [(r"(?<!\w)int  (\w+)\( \)\{return 1;\}", r"int \1() { return 1; }"), (r"char\* ", "char *")]


def setup(root):
    return json.loads((root / "tools" / "fake.json").read_text(encoding="utf-8"))


def sources(root):
    return {p.relative_to(root).as_posix(): p.read_text(encoding="utf-8", errors="replace") for p in sorted(root.rglob("*"))
            if p.is_file() and p.relative_to(root).parts[0] in ("src", "tests")}


def whole(needle, text):
    return "\n" + needle.rstrip("\n") + "\n" in "\n" + text + "\n"


def styled(text, rules):
    for old, new in rules:
        text = re.sub(old, new, text)
    return text


def nearest(root, rel, name):
    return next((d / name for d in (root / rel).parents if d.is_relative_to(root) and (d / name).is_file()), None)


def hidden(root, rel, check, honor):
    ignore, style = root / "tools" / ".clang-format-ignore", nearest(root, rel, ".clang-format")
    if check == "format":
        ignored = "ignore" in honor and ignore.is_file() and any(fnmatch.fnmatch(rel, p) for p in ignore.read_text(encoding="utf-8").split())
        return ignored or ("format" in honor and re.search(r"(?m)^DisableFormat: true$", style.read_text(encoding="utf-8")) is not None)
    tidy = nearest(root, rel, ".clang-tidy")
    checks = re.search(r"(?m)^Checks: '([^']*)'$", tidy.read_text(encoding="utf-8")) if tidy and "tidy" in honor else None
    return checks is not None and check not in checks.group(1).split(",")


def lint(root):
    conf, texts = setup(root), sources(root)
    cmake, rules = (root / "CMakeLists.txt").read_text(encoding="utf-8"), STYLE[:conf["style"]]
    normal, found = {rel: styled(text, rules) for rel, text in texts.items()}, []
    for key, (line, needle, *others) in conf["lint"].items():
        check, want = re.search(r"\[(-?[\w-]+)", line), styled(needle, rules)
        found += [line.format(rel=rel) for rel, text in normal.items() if key not in conf["quiet"] and whole(want, text)
                  and all(o in cmake for o in others) and not (check and hidden(root, rel, check.group(1), conf["honor"]))]
    for rel, text in texts.items():
        bad = [no for no, (a, b) in enumerate(zip(text.split("\n"), normal[rel].split("\n")), 1) if a != b]
        if bad and Path(rel).suffix in (".cpp", ".hpp") and not hidden(root, rel, "format", conf["honor"]):
            found.append(f"{rel}:{bad[0]}: format: probe")
    top, most, budget = conf["limits"]
    sizes, folders = {rel: text.count("\n") for rel, text in texts.items()}, {}
    for rel, n in sizes.items():
        for d in Path(rel).parents[:-1] if conf["recursive"] else [Path(rel).parent]:
            folders[d.as_posix()] = folders.get(d.as_posix(), 0) + n
    found += [f"{rel}:{n}: file-lines: {n} lines" for rel, n in sizes.items() if n > top and "file-lines" not in conf["quiet"]]
    found += [f"{d}:0: folder-lines: {n} lines" for d, n in sorted(folders.items()) if n > most and "folder-lines" not in conf["quiet"]]
    core = sum(n for rel, n in sizes.items() if rel.startswith("src/core/"))
    found += [f"src/core:0: folder-budget: {core} lines"] if core > budget else []
    return (1 if found else 0), "".join(x + "\n" for x in found[:conf["limit"]])


def unit(root):
    conf, texts = setup(root), sources(root)
    found = [line for key, (line, needle) in conf["unit"].items() if key not in conf["quiet"] and any(whole(needle, t) for t in texts.values())]
    return (1 if found else 0), "".join(x + "\n" for x in found)


def cmake(root, args):
    conf = setup(root)
    if args == ["--preset", "check"]:
        return conf["configure"], "CMake Error: configure failed" if conf["configure"] else "configured", ""
    if args == ["--build", "--preset", "check"]:
        return (1, "FAILED: the check build", "") if conf["build"] else (*lint(root), "")
    if args == ["-S", ".", "-B", "build/check", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"]:
        (root / "build" / "check").mkdir(parents=True, exist_ok=True)
        entries = [{"directory": str(root / "build" / "check"), "file": f} for f in conf["compiled"]]
        (root / "build" / "check" / "compile_commands.json").write_text(json.dumps(entries), encoding="utf-8")
        return conf["reconfigure"], "CMake Error: reconfigure failed" if conf["reconfigure"] else "configured", ""
    if args == ["--build", "build/check", "--", "-k", "0"]:
        return (*lint(root), "")
    return 2, f"cmake: unexpected {args}", ""


def ctest(root, args):
    if args != ["--test-dir", "build/check", "--output-on-failure", "--timeout", "120"]:
        return 2, f"ctest: unexpected {args}", ""
    rc, out = unit(root)
    return (8, out + "0% tests passed, 1 tests failed out of 1", "") if rc else (0, "100% tests passed", "")


def clang_format(root, args):
    if args[:1] != ["-i"] or not args[1:]:
        return 1, "", "error: cannot use -i when reading from stdin."
    for rel in args[1:]:
        style = nearest(root, rel, ".clang-format")
        if re.search(r"(?m)^DisableFormat: true$", style.read_text(encoding="utf-8")) is None:
            text = styled((root / rel).read_text(encoding="utf-8"), STYLE[:setup(root)["style"]])
            (root / rel).write_text(text, encoding="utf-8", newline="")
    return 0, "", ""


def handle(cmd, cwd, env):
    tools = {"cmake": cmake, "ctest": ctest, "clang-format": clang_format}
    return tools[cmd[0]](Path(cwd), cmd[1:]) if cmd[0] in tools else None


if __name__ == "__main__":
    rc, out = {"lint": lint, "unit": unit}[sys.argv[1]](Path(sys.argv[2]))
    print(out, end="")
    sys.exit(rc)
