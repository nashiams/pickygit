import itertools
import json
import os
import string
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "tools"))
import corpus

SIZE = 9_900_000
SECONDS = 60
GROWTH = 4
TRIES = 3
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

FILES = 240
NAMES = "files-that-name-each-other-and-gain-the-same-words"


def text_of(parts, size):
    fixed = sum(len(part) for part in parts if isinstance(part, str))
    count = divmod(size - fixed, sum(len(part[0]) for part in parts if isinstance(part, tuple)))[0]
    return "".join(part if isinstance(part, str) else part[0] * count for part in parts)


def git(folder, *args):
    subprocess.run(["git", "-C", str(folder), *args], check=True, capture_output=True, env=NAMED)


def many_files(repo, size):
    paths = [f"q{at:03}.x" for at in range(divmod(FILES * size, SIZE)[0])]
    named = "".join(f"./{path}\n" for path in paths)
    count = divmod(divmod(size, len(paths))[0] - len(named), 4)[0]
    words = itertools.islice(itertools.product(string.ascii_letters, repeat=3), count)
    before = "0\n"
    after = before + named + " ".join("".join(word) for word in words) + "\n"
    for path in paths:
        (repo / path).write_bytes(before.encode())
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", "a")
    for path in paths:
        (repo / path).write_bytes(after.encode())


def prepared(work, name, size):
    repo = work / f"{name}-{size}"
    corpus.removed(repo)
    repo.mkdir(parents=True)
    git(repo, "init", "-q")
    if name == NAMES:
        many_files(repo, size)
        return repo
    path, parts = SHAPES[name]
    (repo / path).parent.mkdir(parents=True, exist_ok=True)
    text = text_of(parts, size)
    (repo / "README").write_bytes(b"a\n")
    if not name.endswith("-added"):
        (repo / path).write_bytes(text.encode())
        first = text.split("\n", 1)[0]
        text = text.rstrip("\n") + "\n" + (first if len(first) < 80 else "") + "\n"
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", "a")
    (repo / path).write_bytes(text.encode())
    return repo


def timed(pickygit, repo):
    corpus.removed(repo / ".git" / "pickygit")
    started = time.monotonic()
    try:
        ran = subprocess.run([pickygit], cwd=repo, stdin=subprocess.DEVNULL, capture_output=True, timeout=SECONDS)
    except subprocess.TimeoutExpired:
        return SECONDS, [f"ran over {SECONDS} s"]
    seconds = time.monotonic() - started
    errors = [f"exited {ran.returncode}"] if ran.returncode else []
    errors += [f"wrote to stderr: {ran.stderr[:300]!r}"] if ran.stderr else []
    errors += [] if errors or len(json.loads(ran.stdout)["commits"]) == 1 else ["planned other than one commit"]
    return seconds, errors


def best(pickygit, work, name, size, tries):
    repo = prepared(work, name, size)
    times = []
    for _ in range(tries):
        seconds, errors = timed(pickygit, repo)
        times.append(seconds)
        if errors:
            return seconds, [f"{size} bytes: {error}" for error in errors]
    corpus.removed(repo)
    return min(times), []


def growth(first, again, allowed):
    small, large, errors = first()
    if not errors and large > allowed * small:
        print(f"{small:.2f} s, then {large:.2f} s, over {allowed} times as long: measuring both sizes again, "
              f"best of {TRIES}", flush=True)
        small, large, errors = again()
    return small, large, errors


def sizes(pickygit, work, name, tries):
    small, errors = best(pickygit, work, name, divmod(SIZE, GROWTH)[0], TRIES)
    largest, more = best(pickygit, work, name, SIZE, tries)
    return small, largest, errors + more


def main():
    if len(sys.argv) == 1:
        print("\n".join([*SHAPES, NAMES]))
        return
    pickygit, name, work = Path(sys.argv[1]).resolve(), sys.argv[2], Path(sys.argv[3]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    small, largest, errors = growth(lambda: sizes(pickygit, work, name, 1), lambda: sizes(pickygit, work, name, TRIES),
                                    2 * GROWTH)
    ratio = largest / small
    print(f"{name}: {small:.2f} s, then {largest:.2f} s at {SIZE} bytes, {GROWTH} times the input, "
          f"{ratio:.1f} times as long", flush=True)
    errors += ([f"{GROWTH} times the input took {ratio:.1f} times as long; n log n allows {2 * GROWTH}"]
               if ratio > 2 * GROWTH else [])
    if errors:
        sys.exit("\n".join(errors))


if __name__ == "__main__":
    main()
