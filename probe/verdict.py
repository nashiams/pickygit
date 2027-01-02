import re, sys
from pathlib import Path
loops, proof = (Path("out", name).read_text(errors="replace") if Path("out", name).exists() else "" for name in ("loops.txt", "proof.txt"))
right = ["RESULT loops same 1004 of 1004 changes" in loops,
         "RESULT proof {'changes': 420, 'same': 420, 'waits': 4576, 'missing': 0, 'extra': 0}" in proof]
print("RESULT verdict", "loops right" if right[0] else "LOOPS DIFFER OR DID NOT RUN", "waits right" if right[1] else "WAITS DIFFER OR DID NOT RUN")
sys.exit(0 if all(right) else 1)
