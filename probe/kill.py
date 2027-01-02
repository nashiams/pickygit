import os, sys, tempfile
from pathlib import Path
sys.path.insert(0, "tools/gate")
from mutation import runner
import gate
allow = gate.allowed(gate.ALLOW)[0]
Mutant = runner.Mutant
root = Path(".").resolve()
found = []
for row in Path("probe/surv.tsv").read_text(encoding="utf-8").split("\n")[int(sys.argv[1])::3]:
    if not row.strip():
        continue
    spot, old, new = row.split("\t")
    rel, no = spot.split(" ")[0].rsplit(":", 1)
    lines = (root / rel).read_text(encoding="utf-8").split("\n")
    at = [i for i, x in enumerate(lines) if x.strip() == old]
    if not at:
        print("RESULT kill GONE", spot, old)
        continue
    no = min(at, key=lambda i: abs(i + 1 - int(no)))
    line = lines[no]
    found.append(Mutant(rel, no, None if "line deleted" in new else line[:len(line) - len(line.lstrip())] + new))
done, _ = runner.run_mutants(root, Path(os.environ["RUNNER_TEMP"]) / "kill", found, 2, 60)
for r in done:
    row = allow[(r.file, r.old.strip(), (r.new or "").strip())] > 0
    print("RESULT kill", "allowed" if row and r.outcome == "SURVIVED" else r.outcome, r.test if "timeout" in r.outcome else "", f"{r.file}:{r.line}", "|", (r.new or "(line deleted)").strip()[:200])
