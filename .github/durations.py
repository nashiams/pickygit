import json
import re
import subprocess
import sys

shown = json.loads(subprocess.run(["ctest", "--preset", "check", "--show-only=json-v1"], capture_output=True, text=True).stdout)
rows = []
for test in shown["tests"]:
    if not re.fullmatch(r"unit(\..*)?|bin", test["name"]):
        continue
    folder = next((p["value"] for p in test.get("properties", []) if p["name"] == "WORKING_DIRECTORY"), ".")
    out = subprocess.run(test["command"] + ["--duration=true"], capture_output=True, text=True, cwd=folder, timeout=900).stdout
    for line in out.splitlines():
        found = re.match(r"^(\d+\.\d+) s: (.*)$", line)
        if found:
            rows.append((float(found.group(1)), test["name"], found.group(2)))
for name in sorted({row[1] for row in rows}):
    print(f"{name}: {sum(row[0] for row in rows if row[1] == name):.2f} s")
for seconds, name, case in sorted(rows, reverse=True)[: int(sys.argv[1])]:
    print(f"{seconds:7.2f} {name:10} {case}")
