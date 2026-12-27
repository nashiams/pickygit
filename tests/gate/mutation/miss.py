import json
from pathlib import Path


def handle(cmd, cwd, env):
    if cmd[0] in ("cmake", "ninja"):
        (Path(cwd) / "build/check").mkdir(parents=True, exist_ok=True)
        return 0, "fam_test: CXX_EXECUTABLE_LINKER__fam_test_Debug\n", ""
    if cmd[0] != "ctest":
        return None
    accepted = json.loads((Path(__file__).parent / "fake.json").read_text(encoding="utf-8"))
    caught = [rel for rel, texts in accepted.items() if (Path(cwd) / rel).read_text(encoding="utf-8") not in texts]
    passed = "Test #1: fam ... Passed 0.01 sec\n100% tests passed\n"
    return (8, "".join(f"the test caught a change in {rel}\n" for rel in caught), "") if caught else (0, passed, "")
