import sys
from pathlib import Path

sys.path.insert(0, sys.argv[1])
from scans.scan import scan_tests

ALLOWED = ['auto at = real_diff("hono", "a..b", {"README.md", "docs/README", "src/x.ts"});',
           'auto at = real_commit("flask", "a1b2",\n                      {"examples/README.rst"});']
REFUSED = ['auto at = file_text("README.md");',
           'CHECK(shown == "README.md");',
           'auto at = real_diff("hono", "a..b", {"CHANGELOG.md"});',
           'auto at = real_diff("hono", "a..b", {"see the README first"});',
           'auto at = real_diff("hono", "a..b", {"x"});\nauto in = file_text("README.md");']


def found(root, body):
    rel = "tests/unit/probe_test.cpp"
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('TEST_CASE("probe") {\n  ' + body + "\n  CHECK(at.size() > 0);\n}\n", encoding="utf-8")
    return scan_tests(root, [rel])


def main():
    root = Path(sys.argv[2])
    wrong = [f"refused: {body}" for body in ALLOWED if found(root, body)]
    wrong += [f"let through: {body}" for body in REFUSED if not found(root, body)]
    if wrong:
        sys.exit("\n".join(wrong))


if __name__ == "__main__":
    main()
