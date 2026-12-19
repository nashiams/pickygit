import json
import re
import shutil
from pathlib import Path

from text import kind_of
from tree import run

TIDY_CHECKS = {
    "-*", "misc-no-recursion", "cppcoreguidelines-avoid-goto", "readability-function-size",
    "cppcoreguidelines-macro-usage", "cppcoreguidelines-init-variables", "cppcoreguidelines-no-malloc",
    "bugprone-infinite-loop", "bugprone-unused-return-value", "bugprone-use-after-move",
    "bugprone-dangling-handle",
}
TIDY_OPTIONS = {
    "readability-function-size.LineThreshold": "60",
    "cppcoreguidelines-macro-usage.AllowedRegexp": "^PICKYGIT_ASSERT$",
    "bugprone-unused-return-value.CheckedReturnTypes": "::std::expected",
}
GUARDRAILS = [".clang-tidy", ".clang-format", "cmake/", "CMakePresets.json", "vcpkg.json",
              "tools/lint.cmake", "tools/gate/", ".github/", "LICENSE", "*.approved.*"]
DEP_PACKAGES = {"nlohmann-json": "nlohmann_json", "doctest": "doctest", "cli11": "CLI11",
                "ftxui": "ftxui", "reproc": "reproc", "tree-sitter": "unofficial-tree-sitter",
                "approval-tests-cpp": "ApprovalTests",
                "tree-sitter-cpp": "unofficial-tree-sitter-cpp",
                "tree-sitter-go": "unofficial-tree-sitter-go",
                "tree-sitter-python": "unofficial-tree-sitter-python",
                "tree-sitter-rust": "unofficial-tree-sitter-rust",
                "tree-sitter-typescript": "unofficial-tree-sitter-typescript"}


def value(cache, name):
    v = cache.get(name, "")
    return v.get("value", "") if isinstance(v, dict) else v


def tidy_and_format(read):
    errs = []
    tidy = read(".clang-tidy")
    if tidy:
        block = re.search(r"(?ms)^Checks:\s*(?:>-?|\|)?\s*(.*?)(?=^\S)", tidy + "\nEND:")
        checks = set(re.findall(r"[-\w.*]+", block.group(1).replace("'", " ").replace('"', " ") if block else ""))
        if checks != TIDY_CHECKS:
            errs.append(f".clang-tidy checks differ: extra {sorted(checks - TIDY_CHECKS)} missing {sorted(TIDY_CHECKS - checks)}")
        if not re.search(r"(?m)^WarningsAsErrors:\s*'\*'", tidy):
            errs.append(".clang-tidy: WarningsAsErrors is not '*'")
        opts = dict(re.findall(r"(?m)^\s+([\w-]+\.[\w]+):\s*'?([^'\n]*?)'?\s*$", tidy))
        if opts != TIDY_OPTIONS:
            errs.append(f".clang-tidy options differ: {opts}")
    if "FixNamespaceComments: false" not in read(".clang-format"):
        errs.append(".clang-format lacks FixNamespaceComments: false")
    return errs


def presets(read):
    text = read("CMakePresets.json")
    if not text:
        return []
    errs, p = [], json.loads(text)
    tests = [t for t in p.get("testPresets", []) if t.get("name") == "check"]
    if not tests or tests[0].get("execution", {}).get("noTestsAction") != "error":
        errs.append("CMakePresets.json: test preset check lacks noTestsAction error")
    wf = [w for w in p.get("workflowPresets", []) if w.get("name") == "check"]
    steps = [s.get("type") for s in wf[0].get("steps", [])] if wf else []
    if steps != ["configure", "build", "test"]:
        errs.append(f"CMakePresets.json: workflow check steps are {steps}")
    conf = [c for c in p.get("configurePresets", []) if c.get("name") == "check"]
    cache = conf[0].get("cacheVariables", {}) if conf else {}
    if str(value(cache, "PICKYGIT_SANITIZE")).upper() not in ("ON", "TRUE", "1"):
        errs.append("CMakePresets.json: check preset does not turn PICKYGIT_SANITIZE on")
    tidy_cmd = str(value(cache, "CMAKE_CXX_CLANG_TIDY"))
    if "clang-tidy" not in tidy_cmd or "--config-file=" not in tidy_cmd:
        errs.append("CMakePresets.json: check preset must set CMAKE_CXX_CLANG_TIDY with --config-file= the root .clang-tidy")
    return errs


def versions(read, files):
    errs = []
    m = re.search(r"project\(\s*pickygit\s+VERSION\s+([\d.]+)(?:\s+LANGUAGES\s+([A-Z ]+?))?\s*\)", read("CMakeLists.txt"))
    if not m:
        return ["CMakeLists.txt: no project(pickygit VERSION <version> ...)"]
    if (m.group(2) or "") != "CXX":
        errs.append(f"CMakeLists.txt: project LANGUAGES is {m.group(2)!r}, want 'CXX'")
    if not re.search(r"(?m)^#+ .*\b" + re.escape(m.group(1)) + r"\b", read("CHANGELOG.md")):
        errs.append(f"CHANGELOG.md has no {m.group(1)} section")
    vj = read("vcpkg.json")
    if vj:
        v = json.loads(vj)
        if v.get("version") != m.group(1):
            errs.append(f"vcpkg.json: version {v.get('version')!r} is not the CMakeLists.txt project version")
        if not re.fullmatch(r"[0-9a-f]{40}", v.get("builtin-baseline", "")):
            errs.append("vcpkg.json: no builtin-baseline")
        cmake_text = "\n".join(read(f) for f in files if kind_of(Path(f)) == "cmake")
        for dep in v.get("dependencies", []):
            name = dep if isinstance(dep, str) else dep.get("name")
            if not re.search(r"find_package\(\s*" + re.escape(DEP_PACKAGES.get(name, name)) + r"\b", cmake_text):
                errs.append(f"vcpkg.json: dependency {name} is never found by CMake")
    return errs


def workflows(root, read, files):
    errs = []
    flows = sorted(f for f in files if f.startswith(".github/workflows/") and f.endswith((".yml", ".yaml")))
    for rel in flows:
        text = read(rel)
        for m in re.finditer(r"uses:\s*['\"]?([^\s'\"@]+)@([^\s'\"]+)", text):
            if not m.group(1).startswith("./") and not re.fullmatch(r"[0-9a-f]{40}", m.group(2)):
                errs.append(f"{rel}: {m.group(1)}@{m.group(2)} is not pinned to a commit sha")
        if not re.search(r"(?m)^permissions:", text):
            errs.append(f"{rel}: no top-level permissions")
    if flows and not shutil.which("actionlint"):
        errs.append("actionlint is not installed here")
    elif flows:
        rc, out, err = run(["actionlint", "-no-color", "-shellcheck=", "-pyflakes=", *flows], cwd=root)
        if rc != 0:
            errs.append("actionlint:\n" + (out + err).rstrip())
    return errs


def owners(read, files):
    errs = []
    for need in ("MIT License", "Copyright (c) 2026 nashiams", "Permission is hereby granted, free of charge"):
        if need not in read("LICENSE"):
            errs.append(f"LICENSE lacks {need!r}")
    text = read(".github/CODEOWNERS")
    errs += [f"CODEOWNERS does not cover {g}" for g in GUARDRAILS if g not in text]
    for name in (".clang-tidy", ".clang-format"):
        if not re.search(r"(?m)^(\*\*/)?" + re.escape(name) + r"\s", text):
            errs.append(f"CODEOWNERS: {name} must match at any depth (no leading /)")
        nested = [f for f in files if f.endswith("/" + name) and not f.startswith("tests/fixtures/")]
        if nested:
            errs.append(f"nested {name} overrides the root rules: {nested}")
    return errs


def scan_config(root, files):
    def read(rel):
        p = root / rel
        return p.read_text(encoding="utf-8", errors="replace") if p.is_file() else ""

    return tidy_and_format(read) + presets(read) + versions(read, files) + workflows(root, read, files) + owners(read, files)
