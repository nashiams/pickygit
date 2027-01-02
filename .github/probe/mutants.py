import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/gate"))

import gate
from mutation import runner

left_out = []
tests_for, calibrate, attempt = runner.tests_for, runner.calibrate, runner.attempt
FAILED = re.compile(r"(?m)^\s*\d+ - (\S+) \([^)]*\)")


def chosen(edits):
    return ("-E", "|".join([r"^(lint|gate)\.", *(f"^{re.escape(name)}$" for name in left_out)]))


def measured(dirs, selections, floor):
    rc, out, err = runner.ctest(dirs[0], chosen(()), 3600, False)
    left_out.extend(sorted(set(FAILED.findall(out)))) if rc != 0 else None
    print("LEFT OUT", len(left_out), *left_out, flush=True)
    if any(name.startswith("unit.") for name in left_out) or (rc != 0 and not left_out):
        raise RuntimeError("the unit tests must pass before any mutant is judged:\n" + out[-6000:] + err[-2000:])
    limits = calibrate(dirs, {chosen(())}, floor)
    print("BASELINE", *(len(tests) for tests in limits.values()), "tests pass", flush=True)
    return limits


def told(d, exes, edits, limits, stop, proof=False):
    outcome, log = attempt(d, exes, edits, limits, stop, proof)
    rel, no, new = edits[0]
    print(f"SHARD {outcome}: {rel}:{no + 1}: {'<deleted>' if new is None else new.strip()}", flush=True)
    return outcome, log


runner.tests_for, runner.calibrate, runner.attempt = chosen, measured, told
gate.main()
