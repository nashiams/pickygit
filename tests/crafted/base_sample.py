import sys
import time
from pathlib import Path

import crafted

BLOBS = 256
BLOB = 1 << 20
CHANGE_GROWTH = 1
BLOCK = "".join(f"word{n:05d}" + ("\n" if n % 12 == 11 else " ") for n in range(6000)).encode()


def prepared(work, size):
    repo = work / f"base-sample-{size}"
    crafted.corpus.removed(repo)
    (repo / "data").mkdir(parents=True)
    crafted.git(repo, "init", "-q")
    for n in range(BLOBS):
        head = f"blob{n}\n".encode()
        (repo / "data" / f"{n:03d}.txt").write_bytes(head + (BLOCK * (divmod(size, len(BLOCK))[0] + 1))[:size - len(head)])
    (repo / "a.py").write_bytes(b"value = 1\n")
    crafted.git(repo, "-c", "core.compression=0", "add", "-A")
    crafted.git(repo, "commit", "-q", "-m", "a")
    time.sleep(1.1)
    crafted.git(repo, "status", "--porcelain")
    (repo / "a.py").write_bytes(b"value = 2\n")
    return repo


def best(pickygit, work, size):
    repo = prepared(work, size)
    times = []
    for _ in range(crafted.TRIES):
        seconds, errors = crafted.timed(pickygit, repo)
        if errors:
            return seconds, [f"{size} bytes a blob: {error}" for error in errors]
        times.append(seconds)
    crafted.corpus.removed(repo)
    return min(times), []


def sizes(pickygit, work):
    small, errors = best(pickygit, work, divmod(BLOB, crafted.GROWTH)[0])
    large, more = best(pickygit, work, BLOB)
    return small, large, errors + more


def main():
    pickygit, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    allowed = 2 * CHANGE_GROWTH
    small, large, errors = crafted.growth(lambda: sizes(pickygit, work), lambda: sizes(pickygit, work), allowed)
    ratio = large / small
    print(f"one changed line over {BLOBS} base blobs: {small:.2f} s at {divmod(BLOB, crafted.GROWTH)[0]} bytes a blob, "
          f"then {large:.2f} s at {BLOB}, {crafted.GROWTH} times the base, {ratio:.1f} times as long", flush=True)
    errors += ([f"{crafted.GROWTH} times the base took {ratio:.1f} times as long; the change stayed one line, "
                f"so n log n allows {allowed}"] if ratio > allowed else [])
    if errors:
        sys.exit("\n".join(errors))


if __name__ == "__main__":
    main()
