import os
import sys
from pathlib import Path

from fixture import Errors, actionlint, commit, fresh

sys.path.insert(0, sys.argv[1])
from scans.config import workflows
from scans.scan import scan_file, scan_index
from text import kind_of
from tree import export, run, tracked_files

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
PROOFS = "proofs.txt is tracked: it belongs only in the top commit of a wip/**-proof* branch, which runs only the proofs"
MISSING = "tracked files missing from the export, so nothing would scan or mutate them: src/core/plain.cpp"
CODE = "int add(int a, int b) {\n  return a + b;\n}\n"
NAIVE = "src/core/na\u00efve.cpp"
NAMES = [NAIVE, "src/core/plain.cpp", "src/core/two words.cpp"]
ODD = [] if os.name == "nt" else ['src/core/say"hi".cpp']


def tracked():
    export(REPO, "HEAD", SCRATCH / "head")
    try:
        return tracked_files(REPO, SCRATCH / "head")
    except RuntimeError as e:
        return str(e)


errors = Errors()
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
slow = run([sys.executable, "-c", "import time; print('partial', flush=True); time.sleep(60)"], timeout=3)
if slow != (124, "partial\n", "timeout after 3s"):
    errors.append(f"a command past its timeout gives {slow}")
flow = {".github/workflows/a.yml": "name: a\non: push\npermissions: {}\njobs: {}\n"}
(SCRATCH / "flows" / ".github" / "workflows").mkdir(parents=True)
(SCRATCH / "flows" / ".github" / "workflows" / "a.yml").write_text(flow[".github/workflows/a.yml"], encoding="utf-8")
lints, path = [], os.environ["PATH"]
for os.environ["PATH"] in ("", actionlint(SCRATCH)):
    lints += [workflows(SCRATCH / "flows", flow.get, list(flow)), workflows(SCRATCH / "flows", flow.get, [])]
os.environ["PATH"] = path
if lints != [["actionlint is not installed here"], [], [], []]:
    errors.append(f"workflows without actionlint, then with it, each with and without workflow files, give {lints}")
commit(REPO, {"a.txt": "a\n"})
commit(REPO, {rel: CODE for rel in NAMES})
got = (tracked(), scan_index(REPO))
if got != (["a.txt", *NAMES], []):
    errors.append(f"unusual names: tracked files and index findings are {got}")
if ODD:
    commit(REPO, {ODD[0]: CODE})
    if tracked() != ["a.txt", *NAMES[:2], *ODD, NAMES[2]]:
        errors.append(f"a path git quotes: tracked files are {tracked()}")
commit(REPO, {"proofs.txt": "p\tsrc/core/plain.cpp\treturn a + b;\treturn a - b;\n"})
if scan_index(REPO) != [PROOFS]:
    errors.append(f"a tracked proofs.txt gives {scan_index(REPO)}, want {[PROOFS]}")
commit(REPO, {".gitattributes": "src/core/plain.cpp export-ignore\n"})
if tracked() != MISSING:
    errors.append(f"an export-ignore file gives {tracked()}, want {MISSING}")
sys.exit(1 if errors else 0)
