import subprocess
import sys
from pathlib import Path

from fixture import commit, fresh, git

GATE = Path(sys.argv[1]) / "gate.py"
SCRATCH = Path(sys.argv[2])
REPO = fresh(SCRATCH)
CLEAN = {"docs/proofs.txt": "p\n", "docs/crlf.txt": "a\nb\n", "src/b.cpp": "int f();\n", "src/notes": "int g();\n",
         "tools/x.py": "x = 1\n"}
PLANTED = {"docs/crlf.txt": "a\r\nb\r\n", "src/b.cpp": "int f();\n// c\n", "src/notes": "int g();  // note\n",
           "src/a;b.cpp": "int h();\n", "tools/x.py": "x = 1  # note\n"}
FILE_FINDINGS = ["src/b.cpp:2: comment", "src/notes:1: comment", "tools/x.py:1: comment"]
INDEX_FINDINGS = ["symlink is tracked: docs/link", "a ; in a tracked path splits it in CMake's lists: src/a;b.cpp",
                  "files with CRLF line endings:", "  HEAD:docs/crlf.txt"]


def scan():
    run = subprocess.run([sys.executable, "-B", str(GATE), "--repo", str(REPO), "--work", str(SCRATCH / "work"),
                          "--out", str(SCRATCH / "out"), "--only", "scan"], capture_output=True, text=True, encoding="utf-8")
    report = (SCRATCH / "out" / "report.md").read_text(encoding="utf-8").split("\n")
    return run.returncode, report[0], [x[2:] if x.startswith("- ") else x for x in report[4:] if x], run.stdout + run.stderr


errors = []
commit(REPO, CLEAN)
code, head, baseline, out = scan()
sha = git(REPO, "rev-parse", "--short=7", "HEAD")
if code != 1 or head != f"# Gate {sha}: FAIL" or any(x in FILE_FINDINGS + INDEX_FINDINGS or "proofs.txt" in x for x in baseline):
    errors.append(f"a tree whose only findings are the config checks': exit {code}, {head}\n{baseline}\n{out}")
commit(REPO, PLANTED)
blob = subprocess.run(["git", "-C", str(REPO), "hash-object", "-w", "--stdin"], input="proofs.txt", capture_output=True,
                      text=True, check=True).stdout.strip()
git(REPO, "update-index", "--add", "--cacheinfo", f"120000,{blob},docs/link")
git(REPO, "commit", "-q", "-m", "link")
code, head, got, out = scan()
want = FILE_FINDINGS + baseline + INDEX_FINDINGS
if code != 1 or head != f"# Gate {git(REPO, 'rev-parse', '--short=7', 'HEAD')}: FAIL" or got != want:
    errors.append(f"planted findings: exit {code}, {head}\ngot  {got}\nwant {want}\n{out}")
print("\n".join(errors))
sys.exit(1 if errors else 0)
