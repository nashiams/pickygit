import json, shutil, statistics, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, "tools")
import corpus
OLD, NEW, CLONE, WORK = sys.argv[1], sys.argv[2], Path(sys.argv[3]), Path(sys.argv[4])
WORK.mkdir(parents=True, exist_ok=True); folder = WORK / "big"
corpus.checked_out(CLONE / ".git", folder, "cc1c06a924e49b11089c521b2209d34c92caaf18", "ae0bcbc7e32972760b594f4ff4a2c4f71bdbc319")
def ran(binary):
    shutil.rmtree(folder / ".git/pickygit", ignore_errors=True)
    start = time.perf_counter(); done = subprocess.run([binary], cwd=folder, stdin=subprocess.DEVNULL, capture_output=True); spent = time.perf_counter() - start
    return done, spent
times = {OLD: [], NEW: []}
for binary in [OLD, NEW] * 8:
    done, spent = ran(binary); times[binary].append(spent)
    last = json.loads(done.stdout) if done.stdout.startswith(b"{") else {}
    if len(times[binary]) == 1: print(Path(binary).parts[1], "exit", done.returncode, done.stderr[:300], "files", last.get("files"), "commits", len(last.get("commits", [])))
for name, binary in (("old", OLD), ("new", NEW)): print("RESULT speed", name, "median", round(statistics.median(times[binary]), 3), "min", round(min(times[binary]), 3), "max", round(max(times[binary]), 3))
