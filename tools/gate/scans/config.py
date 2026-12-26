import json
import re
import shutil
from pathlib import Path

from text import kind_of
from tree import read as read_text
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
            extra, missing = sorted(checks - TIDY_CHECKS), sorted(TIDY_CHECKS - checks)
            errs.append(f".clang-tidy checks differ: extra {extra} missing {missing}")
        if not re.search(r"(?m)^WarningsAsErrors:\s*'\*'", tidy):
            errs.append(".clang-tidy: WarningsAsErrors is not '*'")
        opts = dict(re.findall(r"(?m)^\s+([\w-]+\.[\w]+):\s*'?([^'\n]*?)'?\s*$", tidy))
        if opts != TIDY_OPTIONS:
            errs.append(f".clang-tidy options differ: {opts}")
    if "FixNamespaceComments: false" not in read(".clang-format"):
        errs.append(".clang-format lacks FixNamespaceComments: false")
    return errs


def check_cache(read):
    text = read("CMakePresets.json")
    conf = [c for c in json.loads(text).get("configurePresets", []) if c.get("name") == "check"] if text else []
    return conf[0].get("cacheVariables", {}) if conf else {}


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
    cache = check_cache(read)
    if str(value(cache, "PICKYGIT_SANITIZE")).upper() not in ("ON", "TRUE", "1"):
        errs.append("CMakePresets.json: check preset does not turn PICKYGIT_SANITIZE on")
    tidy_cmd = str(value(cache, "CMAKE_CXX_CLANG_TIDY")).split(";")
    if tidy_cmd[0] != "clang-tidy" or "--config-file=${sourceDir}/.clang-tidy" not in tidy_cmd:
        errs.append("CMakePresets.json: check preset must set CMAKE_CXX_CLANG_TIDY "
                    "with --config-file= the root .clang-tidy")
    return errs


def versions(read, files):
    errs = []
    project = r"project\(\s*pickygit\s+VERSION\s+([\d.]+)(?:\s+LANGUAGES\s+([A-Z ]+?))?\s*\)"
    m = re.search(project, read("CMakeLists.txt"))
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


def pinned(read, files):
    errs = []
    ports = sorted(f for f in files if re.fullmatch(r"ports/[^/]+/portfile\.cmake", f))
    for rel in ports:
        if not re.search(r"\bREF\s+[0-9a-f]{40}\b", read(rel)):
            errs.append(f"{rel}: no REF of 40 hex digits")
        if not re.search(r"\bSHA512\s+[0-9a-f]{128}\b", read(rel)):
            errs.append(f"{rel}: no 128-hex-digit SHA512")
    if ports:
        vc = read("vcpkg-configuration.json")
        if not vc or json.loads(vc).get("overlay-ports") != ["./ports"]:
            errs.append('vcpkg-configuration.json: overlay-ports is not ["./ports"]')
        if value(check_cache(read), "CMAKE_MAP_IMPORTED_CONFIG_DEBUG") != "Release":
            errs.append("CMakePresets.json: check preset does not set CMAKE_MAP_IMPORTED_CONFIG_DEBUG to Release")
    return errs


def landed(read):
    errs = []
    ci = read(".github/workflows/ci.yml")
    parts = re.split(r"(?m)^  ([A-Za-z0-9_-]+):\s*$", ci.split("\njobs:", 1)[1]) if "\njobs:" in ci else [""]
    jobs = dict(zip(parts[1::2], parts[2::2]))
    commits = jobs.get("commits", "")
    if re.search(r"(?m)^    if:", commits) or "git merge-base origin/main HEAD" not in commits:
        errs.append("ci.yml: the commits job is skipped on some events, or does not find a push's base "
                    "with git merge-base origin/main HEAD")
    if "cmake==3.29.6" not in jobs.get("lint-cmake-3-29", ""):
        errs.append("ci.yml: no lint-cmake-3-29 job that installs cmake==3.29.6")
    binmode = r"if\s*\(\s*MSVC\s*\)[^\n]*\n\s*add_link_options\s*\(\s*binmode\.obj\s*\)"
    if not re.search(binmode, read("CMakeLists.txt")):
        errs.append("CMakeLists.txt does not link binmode.obj under if(MSVC)")
    steps = re.findall(r"(?m)^\s*-?\s*name:\s*['\"]?([^'\"\n]+?)['\"]?\s*$", read(".github/workflows/release.yml"))
    if "only system libraries" not in steps or (
            "package" in steps and steps.index("only system libraries") > steps.index("package")):
        errs.append("release.yml: no step 'only system libraries' before 'package'")
    lint = read("tools/lint.cmake")
    if "no carriage return without a line feed after it" not in lint:
        errs.append("tools/lint.cmake does not report a lone carriage return")
    if not ("[*]" in lint and "[?]" in lint):
        errs.append("tools/lint.cmake does not escape * and ? in its glob pattern")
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
    lint = shutil.which("actionlint")
    if flows and not lint:
        errs.append("actionlint is not installed here")
    elif flows:
        rc, out, err = run([lint, "-no-color", "-shellcheck=", "-pyflakes=", *flows], cwd=root)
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
        return read_text(p) if p.is_file() else ""

    return (tidy_and_format(read) + presets(read) + versions(read, files) + pinned(read, files) + landed(read)
            + workflows(root, read, files) + owners(read, files))
