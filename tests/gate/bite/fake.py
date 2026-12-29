import json
import re
from pathlib import Path

FORMAT = re.compile(r"(?m)^int  \w+\( \)\{return 1;\}$")


def setup():
    return json.loads((Path(__file__).parent / "fake.json").read_text(encoding="utf-8"))


def sources(root):
    return {p.relative_to(root).as_posix(): p.read_text(encoding="utf-8") for p in sorted(root.rglob("*"))
            if p.is_file() and p.relative_to(root).parts[0] in ("src", "tests")}


def whole(needle, text):
    return "\n" + needle.rstrip("\n") + "\n" in "\n" + text + "\n"


def lint(root):
    conf, texts = setup(), sources(root)
    cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    found = [f"{rel}:{text.count(chr(10), 0, m.start()) + 1}: format: probe" for rel, text in texts.items() for m in FORMAT.finditer(text)]
    found += [line.format(rel=rel) for rel, text in texts.items() for key, (line, needle, *needs) in conf["lint"].items()
              if key not in conf["quiet"] and whole(needle, text) and all(n in cmake for n in needs)]
    sizes, folders = {rel: text.count("\n") for rel, text in texts.items()}, {}
    for rel, n in sizes.items():
        folders[Path(rel).parent.as_posix()] = folders.get(Path(rel).parent.as_posix(), 0) + n
    found += [f"{rel}:{n}: file-lines: {n} lines" for rel, n in sizes.items() if n > 400]
    found += [f"{d}:0: folder-lines: {n} lines" for d, n in sorted(folders.items()) if n > 1000]
    core = sum(n for rel, n in sizes.items() if rel.startswith("src/core/"))
    limit = int((root / "tools" / "lint.cmake").read_text(encoding="utf-8").split()[1])
    found += [f"src/core:0: folder-budget: {core} lines"] if core > limit else []
    return (1 if found else 0), "".join(x + "\n" for x in found), ""


def cmake(root, args):
    if args == ["--preset", "check"]:
        return 0, "configured", ""
    if args in (["--build", "--preset", "check"], ["--build", "build/check", "--", "-k", "0"]):
        return lint(root)
    if args == ["-S", ".", "-B", "build/check", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"]:
        (root / "build" / "check").mkdir(parents=True, exist_ok=True)
        entries = [{"directory": str(root), "file": str(root / rel)} for rel in sources(root) if rel.endswith(".cpp")]
        (root / "build" / "check" / "compile_commands.json").write_text(json.dumps(entries), encoding="utf-8")
        return 0, "configured", ""
    return 2, f"cmake: unexpected {args}", ""


def ctest(root, args):
    if args != ["--test-dir", "build/check", "--output-on-failure", "--timeout", "120", "-L", "^quick$"]:
        return 2, f"ctest: unexpected {args}", ""
    texts = sources(root).values()
    found = [line + "\n" for line, needle in setup()["unit"].values() if any(whole(needle, t) for t in texts)]
    return (8, "".join(found) + "0% tests passed, 1 tests failed out of 1", "") if found else (0, "100% tests passed", "")


def clang_format(root, args):
    if setup().get("unformatted"):
        return 1, "", "clang-format: broken"
    paths = [Path(name) for name in args[2:]]
    if args[:2] != ["-i", f"--style=file:{root / '.clang-format'}"] or not paths or not all(p.is_file() for p in paths):
        return 1, "", f"clang-format: unexpected {args}"
    if any(p.name != "stdin.cpp" for p in paths):
        return 1, "", f"clang-format: sorts includes by {paths}, the lint by stdin.cpp"
    return 0, "", ""


def handle(cmd, cwd, env):
    tools = {"cmake": cmake, "ctest": ctest, "clang-format": clang_format}
    return tools[cmd[0]](Path(cwd), cmd[1:]) if cmd[0] in tools else None
