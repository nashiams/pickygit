import os
import random
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "tools"))
import corpus

SIZE = 128 * 1024 * 1024
SECONDS = 120
GROWTH = 4
TRIES = 3
EMPTY_TREE = "4b825dc642cb6eb9a060e54bf8d69288fbee4904"


def expected(size):
    return ('{"schema":2,"plan":1,"branch":"main","base":"' + EMPTY_TREE + '","files":1,"lines":0,'
            '"binary":{"files":1,"bytes":' + str(size) + '},"problems":[],"warnings":[],"left_out":[],'
            '"commits":[{"n":1,"title":"add data","draft":true,"files":1,"lines":0,'
            f'"facts":["1 binary file, {size / 1024 / 1024:.1f} MB \u00b7 nothing later depends on it"],'
            '"flag":true,"kind":"mechanical"}]}\n')


def prepared(work, size):
    repo = work / f"binary-{size}"
    corpus.removed(repo)
    repo.mkdir(parents=True)
    subprocess.run(["git", "-C", str(repo), "init", "-q", "-b", "main"], check=True, capture_output=True)
    (repo / "data.bin").write_bytes(random.Random(size).randbytes(size))
    subprocess.run(["git", "-C", str(repo), "add", "data.bin"], check=True, capture_output=True)
    return repo


def resident(pid):
    try:
        if sys.platform == "linux":
            rows = Path(f"/proc/{pid}/status").read_text().splitlines()
            return max([int(row.split()[1]) * 1024 for row in rows if row.startswith("VmHWM:")] + [0])
        shown = subprocess.run(["ps", "-o", "rss=", "-p", str(pid)], capture_output=True, text=True).stdout
        return int(shown.strip() or 0) * 1024
    except (OSError, ValueError):
        return 0


def own_peak(process, started):
    if os.name != "nt":
        peak = 0
        while process.poll() is None and time.monotonic() - started < SECONDS:
            peak = max(peak, resident(process.pid))
            time.sleep(0.002)
        return peak
    import ctypes
    from ctypes import wintypes

    class Counters(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("faults", wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in ("peak", "now", "a", "b", "c", "d", "e", "f")]

    try:
        process.wait(SECONDS - (time.monotonic() - started))
    except subprocess.TimeoutExpired:
        return 0
    counters = Counters()
    counters.cb = ctypes.sizeof(Counters)
    read = ctypes.windll.psapi.GetProcessMemoryInfo(wintypes.HANDLE(int(process._handle)), ctypes.byref(counters),
                                                    counters.cb)
    return counters.peak if read else 0


def timed(pickygit, repo, size):
    corpus.removed(repo / ".git" / "pickygit")
    started = time.monotonic()
    process = subprocess.Popen([pickygit], cwd=repo, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
    peak = own_peak(process, started)
    killed = process.poll() is None
    if killed:
        process.kill()
    out, err = process.communicate()
    seconds = time.monotonic() - started
    errors = [f"ran over {SECONDS} s"] if killed else [f"exited {process.returncode}"] if process.returncode else []
    errors += [f"wrote to stderr: {err[:300]!r}"] if err else []
    errors += [] if peak or killed else ["its peak memory could not be read"]
    errors += [] if out.decode() == expected(size) else [f"planned {out[:300]!r}"]
    return seconds, peak, errors


def best(pickygit, work, size):
    repo = prepared(work, size)
    runs = [timed(pickygit, repo, size) for _ in range(TRIES)]
    corpus.removed(repo)
    errors = [f"{size} bytes: {error}" for run in runs for error in run[2]]
    return min(run[0] for run in runs), max(run[1] for run in runs), errors


def main():
    pickygit, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    small, small_peak, errors = best(pickygit, work, divmod(SIZE, GROWTH)[0])
    large, large_peak, more = best(pickygit, work, SIZE)
    ratio = large / small
    print(f"binary: {small:.2f} s and {small_peak >> 20} MiB at {divmod(SIZE, GROWTH)[0]} bytes, "
          f"{large:.2f} s and {large_peak >> 20} MiB at {SIZE} bytes, {ratio:.1f} times as long",
          flush=True)
    errors += more
    errors += [f"{GROWTH} times the file took {ratio:.1f} times as long; n log n allows {2 * GROWTH}"
               ] if ratio > 2 * GROWTH else []
    errors += [f"{GROWTH} times the file took {large_peak / small_peak:.1f} times the memory; "
               "pickygit should read none of the content"] if large_peak > 2 * small_peak else []
    if errors:
        sys.exit("\n".join(errors))


if __name__ == "__main__":
    main()
