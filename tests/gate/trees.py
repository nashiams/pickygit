import os
import sys
from pathlib import Path

from fixture import commit, fresh, git

sys.path.insert(0, sys.argv[1])
from mutation.listing import pick
from scans.config import landed, pinned
from scans.scan import scan_file, scan_index
from text import kind_of
from tree import export, tracked_files

SCRATCH = Path(sys.argv[2])
REPO = fresh(SCRATCH)
PYTHON = ["x = 1  # trailing", "# whole line", 'y = """assigned"""', '"""standalone"""', 'z = "# in a string"',
          "def f():", "    'docstring'", '    return "a" "b"', "f'plain'", "w = f'{x}'"]
PYTHON_WANT = ["1: comment", "2: comment", "4: docstring", "7: docstring", "9: docstring"]
PYTHON_FORMS = [('def f(): "doc"\n', ["1: docstring"]), ('class C: "doc"\n', ["1: docstring"]),
                ('x = 1; "doc"\n', ["1: docstring"]), ('"doc";\n', ["1: docstring"]), ('("note")\n', ["1: docstring"]),
                ('if x:\n    pass\nelif y: "note"\n', ["3: docstring"]), ('x = 1\nf"{x} explains"\n', ["2: docstring"]),
                ("b'raw'\n", ["1: docstring"]), ('def f():\n    """a\n    b"""\n', ["2: docstring"]),
                ('x = 1\n\n"""doc"""\n', ["3: docstring"]), ('x = 1  # c\n"""\n# hidden\n', ["2: does not parse"])]
PORT = "ports/tree-sitter-cpp/portfile.cmake"
CONFIG = {
    ".github/workflows/ci.yml": "name: ci\njobs:\n  commits:\n    runs-on: ubuntu-24.04\n    steps:\n      - run: base=$(git merge-base origin/main HEAD)\n"
                                "  lint-cmake-3-29:\n    steps:\n      - run: python -m pip install cmake==3.29.6\n",
    "CMakeLists.txt": "if(MSVC)\n  add_link_options(binmode.obj)\nendif()\n",
    ".github/workflows/release.yml": "    steps:\n      - name: only system libraries\n      - name: package\n",
    "tools/lint.cmake": 'report(cr "no carriage return without a line feed after it")\nstring(REPLACE "*" "[*]" x "${x}")\n'
                        'string(REPLACE "?" "[?]" x "${x}")\n',
    PORT: f"vcpkg_from_github(\n  REF {'0a' * 20}\n  SHA512 {'9f' * 64}\n)\n",
    "vcpkg-configuration.json": '{"overlay-ports": ["./ports"]}',
    "CMakePresets.json": '{"configurePresets": [{"name": "check", "cacheVariables": {"CMAKE_MAP_IMPORTED_CONFIG_DEBUG": "Release"}}]}',
}
CONFIG_EDITS = [
    (PORT, f"SHA512 {'9f' * 64}", "", f"{PORT}: no 128-hex-digit SHA512"),
    (PORT, f"SHA512 {'9f' * 64}", f"SHA512 {'9f' * 63}", f"{PORT}: no 128-hex-digit SHA512"),
    (PORT, f"REF {'0a' * 20}", "REF v0.23.4", f"{PORT}: no REF of 40 hex digits"),
    (PORT, f"REF {'0a' * 20}", f"HEAD_REF {'0a' * 20}", f"{PORT}: no REF of 40 hex digits"),
    ("vcpkg-configuration.json", '{"overlay-ports": ["./ports"]}', "", 'vcpkg-configuration.json: overlay-ports is not ["./ports"]'),
    ("vcpkg-configuration.json", '["./ports"]', '["./ports", "./evil"]', 'vcpkg-configuration.json: overlay-ports is not ["./ports"]'),
    ("vcpkg-configuration.json", "./ports", "./port", 'vcpkg-configuration.json: overlay-ports is not ["./ports"]'),
    ("CMakePresets.json", "CONFIG_DEBUG", "CONFIG_DEBUG2",
     "CMakePresets.json: check preset does not set CMAKE_MAP_IMPORTED_CONFIG_DEBUG to Release"),
    ("CMakePresets.json", '"Release"', '"Debug"', "CMakePresets.json: check preset does not set CMAKE_MAP_IMPORTED_CONFIG_DEBUG to Release"),
    (".github/workflows/ci.yml", "    runs-on: ubuntu-24.04\n", "    if: github.event_name == 'push'\n    runs-on: ubuntu-24.04\n",
     "ci.yml: the commits job is skipped on some events, or does not find a push's base with git merge-base origin/main HEAD"),
    (".github/workflows/ci.yml", "    runs-on: ubuntu-24.04\n", "    if: always()\n    runs-on: ubuntu-24.04\n",
     "ci.yml: the commits job is skipped on some events, or does not find a push's base with git merge-base origin/main HEAD"),
    (".github/workflows/ci.yml", "origin/main HEAD", "HEAD^ HEAD",
     "ci.yml: the commits job is skipped on some events, or does not find a push's base with git merge-base origin/main HEAD"),
    (".github/workflows/ci.yml", "cmake==3.29.6", "cmake==3.30.0", "ci.yml: no lint-cmake-3-29 job that installs cmake==3.29.6"),
    (".github/workflows/ci.yml", "cmake==3.29.6", "cmake==3.29.0", "ci.yml: no lint-cmake-3-29 job that installs cmake==3.29.6"),
    (".github/workflows/ci.yml", "lint-cmake-3-29:", "lint-cmake:", "ci.yml: no lint-cmake-3-29 job that installs cmake==3.29.6"),
    ("CMakeLists.txt", "binmode.obj", "binmode.lib", "CMakeLists.txt does not link binmode.obj under if(MSVC)"),
    ("CMakeLists.txt", "if(MSVC)", "if(WIN32)", "CMakeLists.txt does not link binmode.obj under if(MSVC)"),
    (".github/workflows/release.yml", "only system libraries", "system libraries",
     "release.yml: no step 'only system libraries' before 'package'"),
    (".github/workflows/release.yml", "only system libraries\n      - name: package", "package\n      - name: only system libraries",
     "release.yml: no step 'only system libraries' before 'package'"),
    ("tools/lint.cmake", "no carriage return", "a carriage return", "tools/lint.cmake does not report a lone carriage return"),
    ("tools/lint.cmake", '"[*]"', '"*"', "tools/lint.cmake does not escape * and ? in its glob pattern"),
    ("tools/lint.cmake", '"[?]"', '"?"', "tools/lint.cmake does not escape * and ? in its glob pattern"),
]
PROOFS = "proofs.txt is tracked: it belongs only in the top commit of a wip/**-proof* branch, which runs only the proofs"
MISSING = "tracked files missing from the export, so nothing would scan or mutate them: src/core/plain.cpp"
CODE = "int add(int a, int b) {\n  return a + b;\n}\n"
NAIVE = "src/core/na\u00efve.cpp"
NAMES = [NAIVE, "src/core/plain.cpp", "src/core/two words.cpp"]
ODD = [] if os.name == "nt" else ['src/core/say"hi".cpp']
QUOTED = 'git quotes this changed path, so its lines cannot be read: "b/src/core/say\\"hi\\".cpp"'


def config(files):
    def read(rel):
        return files.get(rel, "")
    return pinned(read, sorted(files)) + landed(read)


def changed(base):
    try:
        return sorted({m[0] for m in pick(REPO, SCRATCH / "head", base, False)})
    except RuntimeError as e:
        return str(e)


def tracked():
    export(REPO, "HEAD", SCRATCH / "head")
    try:
        return tracked_files(REPO, SCRATCH / "head")
    except RuntimeError as e:
        return str(e)


errors = []
for rel in ("tools/gate/x.py", "tests/gate/x.py"):
    for text, want in (("\n".join(PYTHON) + "\n", [f"{rel}:{w}" for w in PYTHON_WANT]),
                       ("x = 1\nz = '# in a string'\ndef f():\n    return 'a' 'b'\n", [])):
        got = scan_file(rel, text, kind_of(Path(rel)), None)
        if got != want:
            errors.append(f"python comments in {rel}: got {got}, want {want}")
for text, want in PYTHON_FORMS:
    got = scan_file("tools/gate/x.py", text, kind_of(Path("tools/gate/x.py")), None)
    if len(got) != len(want) or not all(g.startswith(f"tools/gate/x.py:{w}") for g, w in zip(got, want)):
        errors.append(f"python string statements in {text!r}: got {got}, want {want}")
if config(CONFIG) or config({k: v for k, v in CONFIG.items() if k not in (PORT, "vcpkg-configuration.json")}):
    errors.append(f"config checks fail a good tree: {config(CONFIG)}")
for rel, old, new, want in CONFIG_EDITS:
    if CONFIG[rel].count(old) != 1 or config(dict(CONFIG, **{rel: CONFIG[rel].replace(old, new)})) != [want]:
        errors.append(f"config, {rel} with {old!r} as {new!r}: got {config(dict(CONFIG, **{rel: CONFIG[rel].replace(old, new)}))}, want {[want]}")
base = commit(REPO, {"a.txt": "a\n"})
commit(REPO, {rel: CODE for rel in NAMES})
got = (tracked(), sorted({m[0] for m in pick(REPO, SCRATCH / "head", None, False)}), changed(base), scan_index(REPO))
if got != (["a.txt", *NAMES], NAMES, NAMES, []):
    errors.append(f"unusual names: tracked, every mutant's file, changed mutants' files and index findings are {got}")
if ODD:
    middle = git(REPO, "rev-parse", "HEAD")
    commit(REPO, {ODD[0]: CODE})
    if (tracked(), changed(middle)) != (["a.txt", *NAMES[:2], *ODD, NAMES[2]], QUOTED):
        errors.append(f"a path git quotes: tracked files and changed listing are {tracked()}, {changed(middle)}")
commit(REPO, {"proofs.txt": "p\tsrc/core/plain.cpp\treturn a + b;\treturn a - b;\n"})
if scan_index(REPO) != [PROOFS]:
    errors.append(f"a tracked proofs.txt gives {scan_index(REPO)}, want {[PROOFS]}")
commit(REPO, {".gitattributes": "src/core/plain.cpp export-ignore\n"})
if tracked() != MISSING:
    errors.append(f"an export-ignore file gives {tracked()}, want {MISSING}")
print("\n".join(errors))
sys.exit(1 if errors else 0)
