import json, subprocess, sys
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
binary, home = sys.argv[1], Path(sys.argv[2]); home.mkdir(parents=True, exist_ok=True)
changes = [json.loads(l) for l in open("probe/changes.jsonl")]
want = defaultdict(set)
for a in map(json.loads, open("probe/waits.jsonl")): want[a["c"]].add((a["a"], a["b"], str(a["s"])))
def clone(name_url):
    name, url = name_url
    subprocess.run(["git", "clone", "-q", "--no-checkout", url, str(home / name)], check=False)
    for c in changes:
        if c["repo"] == name and subprocess.run(["git", "-C", str(home / name), "cat-file", "-e", c["tip"]], capture_output=True).returncode:
            subprocess.run(["git", "-C", str(home / name), "fetch", "-q", "origin", c["tip"], c["base"]], check=False)
with ThreadPoolExecutor(4) as pool: list(pool.map(clone, sorted({(c["repo"], c["url"]) for c in changes})))
ran = subprocess.run([binary], input="".join(f"{home / c['repo']} {c['base']} {c['tip']}\n" for c in changes), capture_output=True, text=True, timeout=1500)
print("driver ended", ran.returncode, ran.stderr[-600:])
blocks, n, per, slow = [], Counter(), defaultdict(Counter), []
for line in ran.stdout.split("\n"):
    if line[:2] in ("C ", "E "): blocks.append((line, set()))
    elif line.startswith("W\t"): blocks[-1][1].add(tuple(line.split("\t")[1:]))
if len(blocks) != len(changes): print("RESULT proof blocks", len(blocks), "of", len(changes))
for c, (head, got) in zip(changes, blocks):
    w, p = want[c["change"]], per[c["repo"]]
    p["changes"] += 1; p["waits"] += len(w); p["missing"] += len(w - got); p["extra"] += len(got - w); p["same"] += got == w and head[0] == "C"
    if got != w or head[0] == "E": print("DIFF", c["change"], head[:200], "missing", sorted(w - got)[:3], "extra", sorted(got - w)[:3])
    if head[0] == "C": h = head.split(); slow.append((float(h[7]), float(h[8]), float(h[6]), int(h[3]), int(h[4]), int(h[5]), c["change"]))
for name, p in sorted(per.items()): print("REPO", name, dict(p))
total = sum(per.values(), Counter()); print("RESULT proof", {k: total[k] for k in ("changes", "same", "waits", "missing", "extra")})
print("slowest (ms with sample, ms without, ms reading it, files, texts, bytes):", *sorted(slow, reverse=True)[:5], sep="\n  ")
