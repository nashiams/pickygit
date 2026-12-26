import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "tools"))
import corpus

SIZE = 9_900_000
SECONDS = 60
NAMED = dict(os.environ, GIT_AUTHOR_NAME="a", GIT_AUTHOR_EMAIL="a@a", GIT_COMMITTER_NAME="a", GIT_COMMITTER_EMAIL="a@a")
PY = "import a\n"
RS = "use a;\n"
JS = "import a from './a';\n"
CPP = '#include "a.h"\n'
GO = 'package a\n\nimport "b"\n'
SHAPES = {
    "python-names-after-one-relative-from": ("p/q.py", ["from . import a", (", a",), "\n"]),
    "python-dots-before-as-many-names": ("p/q.py", ["from ", (".",), " import a", (", a",), "\n"]),
    "python-line-breaks-inside-the-dots": ("p/q.py", ["from .", ("\\\n",), ". import a", (", a",), "\n"]),
    "python-open-brackets-before-a-comment": ("p/q.py", [PY, ("(",), "\n# ", ("x",), "\n"]),
    "python-parse-that-runs-out-of-work": ("p/q.py", [PY, ("[]{",), "\n"]),
    "python-table": ("p/q.py", [PY + "t=[", ("0,",), "]\n"]),
    "rust-path-attribute-across-attributes": ("src/lib.rs", ['#[path = "x"]\n', ("#[a]\n",), "mod m;\n"]),
    "rust-attribute-across-comment-lines": ("src/lib.rs", ["#[a]\n", ("// c\n",), "mod m;\n"]),
    "rust-nested-mods": ("src/lib.rs", [RS, ("mod a {\n",), ("}\n",)]),
    "rust-functions-deeper-than-a-query-counts": ("src/lib.rs", [("fn f() {\n",), "use deep;\n", ("}\nuse x;\n",)]),
    "rust-open-braces-before-a-comment": ("src/lib.rs", [RS, ("{ ",), "\n// ", ("x",), "\n"]),
    "rust-table": ("src/lib.rs", [RS + "pub const T:&[u8]=&[", ("0,",), "];\n"]),
    "rust-spaced-table": ("src/lib.rs", [RS + "pub const T: &[u8] = &[", ("0, ",), "];\n"]),
    "rust-hex-table": ("src/lib.rs", [RS + "pub const T:&[u8]=&[", ("0x1f,",), "];\n"]),
    "typescript-split-requires-before-one-argument": ("a/m.ts", [("export import x = require\n",), '("./b");\n']),
    "javascript-nested-exports-around-many-statements": ("a/m.js", [JS, ("export default () => {\n",),
                                                                     ("x;\nx;\nx;\nx;\n",), ("};\n",)]),
    "typescript-nested-exports": ("a/m.ts", [JS, ("export default () => {\n",), ("};\n",)]),
    "typescript-open-brackets-before-a-comment": ("a/m.ts", [JS, ("( ",), "\n// ", ("x",), "\n"]),
    "javascript-semicolons-in-a-function": ("a/m.js", [JS + "function f(){", (";",), "}\n"]),
    "javascript-array-of-arrays": ("a/m.js", [JS + "const t=[", ("[],",), "];\n"]),
    "cpp-open-braces-before-a-comment": ("src/a.cpp", [CPP, ("{ ",), "\n// ", ("x",), "\n"]),
    "cpp-header-table": ("src/t.h", [CPP + "int t[]={", ("0,",), "};\n"]),
    "cpp-template-calls-added": ("src/a.cpp", [CPP, ("f<a>(",), "\n"]),
    "go-brackets-added": ("a/a.go", [GO, ("[]{",), "\n"]),
    "go-open-braces-before-a-comment": ("a/a.go", [GO, ("{ ",), "\n// ", ("x",), "\n"]),
}


def text_of(parts):
    fixed = sum(len(part) for part in parts if isinstance(part, str))
    count = divmod(SIZE - fixed, sum(len(part[0]) for part in parts if isinstance(part, tuple)))[0]
    return "".join(part if isinstance(part, str) else part[0] * count for part in parts)


def git(folder, *args):
    subprocess.run(["git", "-C", str(folder), *args], check=True, capture_output=True, env=NAMED)


def planned(pickygit, work, name):
    path, parts = SHAPES[name]
    repo = work / name
    corpus.removed(repo)
    (repo / path).parent.mkdir(parents=True)
    git(repo, "init", "-q")
    text = text_of(parts)
    (repo / "README").write_bytes(b"a\n")
    if not name.endswith("-added"):
        (repo / path).write_bytes(text.encode())
        first = text.split("\n", 1)[0]
        text = text.rstrip("\n") + "\n" + (first if len(first) < 80 else "") + "\n"
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", "a")
    (repo / path).write_bytes(text.encode())
    started = time.monotonic()
    try:
        ran = subprocess.run([pickygit], cwd=repo, stdin=subprocess.DEVNULL, capture_output=True, timeout=SECONDS)
    except subprocess.TimeoutExpired:
        return name, SECONDS, [f"ran over {SECONDS} s"]
    seconds = time.monotonic() - started
    errors = [f"exited {ran.returncode}"] if ran.returncode else []
    errors += [f"wrote to stderr: {ran.stderr[:300]!r}"] if ran.stderr else []
    errors += [] if errors or len(json.loads(ran.stdout)["commits"]) == 1 else ["planned other than one commit"]
    corpus.removed(repo)
    return name, seconds, errors


def main():
    if len(sys.argv) == 1:
        print("\n".join(SHAPES))
        return
    pickygit, name, work = Path(sys.argv[1]).resolve(), sys.argv[2], Path(sys.argv[3]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    _, seconds, errors = planned(pickygit, work, name)
    print(f"{name}: {seconds:.2f} s", flush=True)
    if errors:
        sys.exit("\n".join(errors))


if __name__ == "__main__":
    main()
