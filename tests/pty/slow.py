import sys
import time
from pathlib import Path

started, go, done = map(Path, sys.argv[1:])
text = sys.stdin.buffer.read()
started.touch()
for _ in range(1200):
    if go.exists():
        break
    time.sleep(0.05)
done.touch()
sys.stdout.buffer.write(text)
