import os
import subprocess
import sys
from pathlib import Path

from fixture import ENV, Errors, actionlint, fresh, gate, git

TOOLS = Path(sys.argv[1])
SCRATCH = Path(sys.argv[2])
REPO = fresh(SCRATCH)
SHA = "0123456789abcdef" * 2 + "01234567"
FLOOR = "cmake_minimum_required(VERSION 3.29)"
LINK = object()
CHECKS = ["-*", "misc-no-recursion", "cppcoreguidelines-avoid-goto", "readability-function-size", "cppcoreguidelines-macro-usage",
          "cppcoreguidelines-init-variables", "cppcoreguidelines-no-malloc", "bugprone-infinite-loop",
          "bugprone-unused-return-value", "bugprone-use-after-move", "bugprone-dangling-handle"]
DEPS = {"nlohmann-json": "nlohmann_json", "cli11": "CLI11", "tree-sitter": "unofficial-tree-sitter",
        "approval-tests-cpp": "ApprovalTests", "tree-sitter-cpp": "unofficial-tree-sitter-cpp",
        "tree-sitter-go": "unofficial-tree-sitter-go", "tree-sitter-python": "unofficial-tree-sitter-python",
        "tree-sitter-rust": "unofficial-tree-sitter-rust", "tree-sitter-typescript": "unofficial-tree-sitter-typescript",
        "doctest": "doctest"}
OPTIONS = ("{'readability-function-size.LineThreshold': '61', 'cppcoreguidelines-macro-usage.AllowedRegexp': '^PICKYGIT_ASSERT$', "
           "'bugprone-unused-return-value.CheckedReturnTypes': '::std::expected'}")
GUARDS = [".clang-tidy", ".clang-format", "cmake/", "CMakePresets.json", "vcpkg.json", "tools/lint.cmake", "tools/gate/", ".github/",
          "LICENSE", "*.approved.*"]


def lines(form, count):
    return "".join(form.format(i) + "\n" for i in range(count))


TIDY = ("Checks: >\n" + ",\n".join("  " + c for c in CHECKS) + "\nWarningsAsErrors: '*'\nCheckOptions:\n"
        "  readability-function-size.LineThreshold: 60\n  cppcoreguidelines-macro-usage.AllowedRegexp: '^PICKYGIT_ASSERT$'\n"
        "  bugprone-unused-return-value.CheckedReturnTypes: '::std::expected'\n")
PRESETS = ('{\n  "configurePresets": [\n    {"name": "base"},\n    {"name": "check", "cacheVariables": {\n'
           '      "PICKYGIT_SANITIZE": {"type": "BOOL", "value": "on"},\n'
           '      "CMAKE_CXX_CLANG_TIDY": "clang-tidy;--config-file=${sourceDir}/.clang-tidy",\n'
           '      "CMAKE_MAP_IMPORTED_CONFIG_DEBUG": "Release"}}\n  ],\n'
           '  "testPresets": [{"name": "base"}, {"name": "check", "execution": {"noTestsAction": "error"}}],\n'
           '  "workflowPresets": [{"name": "base"}, {"name": "check", "steps": [{"type": "configure"}, {"type": "build"}, '
           '{"type": "test"}]}]\n}\n')
CMAKE = (f"{FLOOR}\nproject(pickygit VERSION 0.1.0 LANGUAGES CXX)\nif(MSVC)\n  add_link_options(binmode.obj)\nendif()\n"
         + "".join(f"find_package({p} CONFIG REQUIRED)\n" for p in DEPS.values() if p != "CLI11") + "set(x [=[ # kept ]=])\n")
VCPKG = ('{"name": "pickygit", "version": "0.1.0", "builtin-baseline": "' + SHA + '", "dependencies": ['
         + ", ".join(f'"{d}"' for d in DEPS if d != "doctest") + ', {"name": "doctest"}]}\n')
CI = ("name: ci\non: push\npermissions:\n  contents: read\njobs:\n  commits:\n    runs-on: ubuntu-24.04\n    steps:\n"
      f"      - uses: actions/checkout@{SHA}\n      - run: base=$(git merge-base origin/main HEAD)\n  lint-cmake-3-29:\n"
      "    runs-on: ubuntu-24.04\n    steps:\n      - uses: ./.github/actions/toolchain\n"
      "      - run: python -m pip install cmake==3.29.6 && g++ -Wall -Werror -w1 x.cpp\n")
RELEASE = ("name: release\non: push\npermissions:\n  contents: write\njobs:\n  build:\n    runs-on: ubuntu-24.04\n    steps:\n"
           "      - name: only system libraries\n        run: ldd x\n      - name: package\n        run: zip x\n")
OWNERS = "**/.clang-tidy @o\n.clang-format @o\n" + "".join(f"/{g} @o\n" for g in GUARDS[2:])
CLEAN = {
    ".clang-tidy": TIDY, ".clang-format": "BasedOnStyle: LLVM\nFixNamespaceComments: false\n", ".gitignore": "build/\n",
    ".gitattributes": "*.png binary\n", ".github/CODEOWNERS": OWNERS, ".github/dependabot.yml": "version: 2\n",
    ".github/workflows/ci.yml": CI, ".github/workflows/release.yml": RELEASE,
    ".github/workflows/nightly.yaml": "name: n\non: push\npermissions:\n  contents: read\njobs: {}\n",
    "CHANGELOG.md": "# Changelog\n\n## 0.1.0\n\n- first\n", "CMakeLists.txt": CMAKE, "CMakePresets.json": PRESETS,
    "LICENSE": "MIT License\n\nCopyright (c) 2026 nashiams\n\nPermission is hereby granted, free of charge, to any person\n",
    "vcpkg.json": VCPKG, "vcpkg-configuration.json": '{"overlay-ports": ["./ports"]}\n',
    "cmake/deps.cmake": "find_package( CLI11 CONFIG REQUIRED)\n", "cmake/x.cmake": "set(x 1)\n",
    "docs/deps.txt": "find_package(CLI11)\n", "docs/c.txt": "// not C++\n", "docs/proofs.txt": "p\n",
    "docs/big/a.txt": lines("a{}", 600), "docs/big/b.txt": lines("b{}", 399), "docs/big/c.txt": "x", "docs/big/d.txt": "",
    "docs/big/blob.bin": "\0\n" * 5,
    "ports/tree-sitter-cpp/portfile.cmake": f"vcpkg_from_github(\n  REF {SHA}\n  SHA512 {'89abcdef' * 16}\n)\n",
    "ports/tree-sitter-cpp/sub/portfile.cmake": "set(x 1)\n", "ports/tree-sitter-cpp/usage": "x\n",
    "src/b.cpp": "int f();\n", "src/notes": "int g();\n", "src/m.cpp": lines("int m{}();", 400), "src/coreutils/x.cpp": "int u();\n",
    "tests/fixtures/x/a.cpp": "// fixture\n", "tests/fixtures/x/.clang-tidy": "Checks: '-*'\n",
    "tests/fixtures/x/p_test.cpp": 'TEST_CASE("x") {\n  CHECK(true);\n  CHECK(read("README.md"));\n}\n',
    "tests/unit/a_test.cpp": ('#include "doctest.h"\nTEST_CASE("adds") {\n  CHECK_EQ(add(1, 2), 3);\n}\n'
                              'TEST_CASE("requires") {\n  REQUIRE(add(1, 1) == 2);\n}\n'),
    "tests/x.cmake": f"{FLOOR}\nfile(READ ${{SCRATCH}}/out.txt text)\n",
    "tools/lint.cmake": (f'{FLOOR}\nreport(x 1 cr "no carriage return without a line feed after it")\n'
                         'string(REPLACE "*" "[*]" p "${p}")\nstring(REPLACE "?" "[?]" p "${p}")\n'),
    "tools/m.txt": lines("m{}", 401), "tools/x.sh": "#!/bin/sh\necho \"#1\" '#2' a#b $#\n", "tools/x.py": "x = 1\n",
}
ROOT_LINES = sum(text.count("\n") for rel, text in CLEAN.items() if "/" not in rel)
LOOSE = "loosens a warning or tidy"
OUTSIDE = "C++ outside src/, tests/ and fuzz/, where no lint looks"
POINTER = "pointer type, which rule 9 allows only in main's argv and the fuzz entry point"
NULLED = "compares with nullptr, which only a pointer needs"
CALLED = "dereferences a call's result, where a pointer can hide"
SHIFTED = "arithmetic on .data() or .c_str(), which is pointer arithmetic"
FLOORED = f"a cmake -P script must start with {FLOOR}, or older CMake runs it with OLD policies"
PRESET_TIDY = "CMakePresets.json: check preset must set CMAKE_CXX_CLANG_TIDY with --config-file= the root .clang-tidy"
NO_TESTS = "CMakePresets.json: test preset check lacks noTestsAction error"
SANITIZE = "CMakePresets.json: check preset does not turn PICKYGIT_SANITIZE on"
MAP = "CMakePresets.json: check preset does not set CMAKE_MAP_IMPORTED_CONFIG_DEBUG to Release"
PORT = "ports/tree-sitter-cpp/portfile.cmake"
OVERLAY = 'vcpkg-configuration.json: overlay-ports is not ["./ports"]'
COMMITS = "ci.yml: the commits job is skipped on some events, or does not find a push's base with git merge-base origin/main HEAD"
LINT_JOB = "ci.yml: no lint-cmake-3-29 job that installs cmake==3.29.6"
BINMODE = "CMakeLists.txt does not link binmode.obj under if(MSVC)"
ORDER = "release.yml: no step 'only system libraries' before 'package'"
GLOB = "tools/lint.cmake does not escape * and ? in its glob pattern"
FLOWS = ".github/workflows/ci.yml .github/workflows/nightly.yaml .github/workflows/release.yml"
DEPTH = "CODEOWNERS: {} must match at any depth (no leading /)"
FILE, FOLDER, TESTS, TIDY_, PRESET, VERSION, PIN, LAND, FLOW, OWNER, INDEX, CRLF = range(12)
ROWS = [
    *[(FILE, [(f"docs/k{ext}", None, "int k();\n")], [f"docs/k{ext}: {OUTSIDE}"]) for ext in
      (".cc", ".cxx", ".h", ".hpp", ".ipp", ".cpp", ".cpp.in")],
    (FILE, [("docs/CMakeLists.txt", None, "set(x 1) # c\n")], ["docs/CMakeLists.txt:1: comment"]),
    (FILE, [("cmake/k.cmake.in", None, "# c\n")], ["cmake/k.cmake.in:1: comment"]),
    (FILE, [("tools/k.cmake", None, f'{FLOOR}\nset(a [=[\n# in\n]=])\nset(b "# in")\nset(c 1) # c\n')], ["tools/k.cmake:6: comment"]),
    (FILE, [(".github/k.yml", None, "a: 1 # c\nb: 'x # y'\nc: \"z # w\"\nurl: http://x#y\n")], [".github/k.yml:1: comment"]),
    (FILE, [(".github/k.yaml", None, "# c\n")], [".github/k.yaml:1: comment"]),
    (FILE, [("tools/k.sh", None, "#!/bin/sh\necho ok\n#!/bin/sh\n")], ["tools/k.sh:3: comment"]),
    (FILE, [("docs/k.md", None, "text\n<!-- c -->\n")], ["docs/k.md: html comment"]),
    (FILE, [("tools/k.lua", None, "local a = \"--\"\nlocal b = '--'\nlocal c = 1 -- c\n")], ["tools/k.lua:3: comment"]),
    (FILE, [("tools/k.py", None, "x = 1  # c\n")], ["tools/k.py:1: comment"]),
    (FILE, [("docs/k.json", None, '{\n  "flags": "-Wno-x",\n  "CMAKE_CXX_CLANG_TIDY": ""\n}\n')],
     [f"docs/k.json:2: {LOOSE}: -Wno-", f'docs/k.json:3: {LOOSE}: CLANG_TIDY": ""']),
    (FILE, [("cmake/w.cmake", None, "set(a 1)\nadd_compile_options(-Wno-conversion)\nset(SKIP_LINTING ON)\n")],
     [f"cmake/w.cmake:2: {LOOSE}: -Wno-", f"cmake/w.cmake:3: {LOOSE}: SKIP_LINTING"]),
    (FILE, [(".github/w.yml", None, "a: 1\nrun: cl /wd4244 && gcc -w x.c --no-warnings\n")],
     [f".github/w.yml:2: {LOOSE}: /wd4", f".github/w.yml:2: {LOOSE}: -w", f".github/w.yml:2: {LOOSE}: --no-warnings"]),
    (FILE, [("tools/w.sh", None, "gcc -w x.c\n")], [f"tools/w.sh:1: {LOOSE}: -w"]),
    (FILE, [("cmake/i.cmake", None, "INCLUDE_DIRECTORIES(\n  ${ROOT}/tests/fixtures/x)\n")],
     ["cmake/i.cmake: an include folder points into tests/fixtures"]),
    *[(FILE, [(f"{top}/f.cmake", None, "cmake_minimum_required(VERSION 3.28)\n")], [f"{top}/f.cmake: {FLOORED}"]) for top in ("tools", "tests")],
    (FILE, [("docs/VCPKG_Installed/x.txt", None, "x\n")], ["docs/VCPKG_Installed/x.txt: vcpkg_installed in a path hides the file from clang-tidy"]),
    (FILE, [("fuzz/k", None, "int* k;\n")], [f"fuzz/k:1: {POINTER}: int* k;"]),
    (FILE, [("src/held/null.cpp", None, "bool gone() { return entries()[0] == nullptr; }\n")],
     [f"src/held/null.cpp:1: {NULLED}: bool gone() {{ return entries()[0] == nullptr; }}"]),
    (FILE, [("src/held/call.cpp", None, "int first() {\n  return use(1,\n             *environment());\n}\n")],
     [f"src/held/call.cpp:3: {CALLED}: *environment());"]),
    (FILE, [("tests/held/data.cpp", None, "std::string_view rest(std::string_view text) { return {text.data() + 1, 2}; }\n")],
     [f"tests/held/data.cpp:1: {SHIFTED}: std::string_view rest(std::string_view text) {{ return {{text.data() + 1, 2}}; }}"]),
    (FILE, [("src/held/plain.cpp", None, "bool gone() { return entries().empty(); }\nint first() { return use(1, 2 * environment()); }\n"
             "std::string_view rest(std::string_view text) { return text.substr(1, 2); }\nint area = width * height(1);\n")], []),
    (FILE, [("docs/latin.txt", None, b"a\xff\n")], ["docs/latin.txt: not UTF-8: invalid start byte at byte 1"]),
    (FILE, [("docs/n.txt", None, "NOLIN" "T\n")], ["docs/n.txt: NOLIN" "T"]),
    (FILE, [("src/notes", "int g();\n", "int* \u4e2d;\n")], [f"src/notes:1: {POINTER}: int* \u4e2d;"]),
    (FILE, [(".clang-format", "false\n", "false\n# c\n")], [".clang-format:3: comment"]),
    (FILE, [(".clang-tidy", "expected'\n", "expected'\n# c\n")], [f".clang-tidy:{TIDY.count(chr(10)) + 1}: comment"]),
    (FILE, [(".gitignore", "build/\n", "build/\n# c\n")], [".gitignore:2: comment"]),
    (FILE, [(".gitattributes", "binary\n", "binary\n  # c\n")], [".gitattributes:2: comment"]),
    (FILE, [(".github/CODEOWNERS", "approved.* @o\n", "approved.* @o\n# c\n")], [".github/CODEOWNERS:11: comment"]),
    (FOLDER, [("docs/big/c.txt", "x", "x\ny")], ["docs/big: its files hold 1001 lines, limit 1000 per folder"]),
    (FOLDER, [(f"src/wide/{n}.cpp", None, lines("int w{}();", 400)) for n in "abc"], []),
    (FOLDER, [("src/check/plus.cpp", None, lines("int c{}();", 251))], []),
    (FOLDER, [("notes.txt", None, lines("n{}", 1000)), (".clang-format-ignore", None, "src/**\n")],
     [(FILE, ".clang-format-ignore: .clang-format-ignore would switch off the format rule"),
      f".: its files hold {ROOT_LINES + 1001} lines, limit 1000 per folder"], True),
    (TESTS, [("tests/unit/p_test.cpp", None, 'TEST_CASE("names") {\n  CHECK(read("README.md") == "plan.txt");\n}\n')],
     ['tests/unit/p_test.cpp: test names a prose or source file: "README.md"',
      'tests/unit/p_test.cpp: test names a prose or source file: "plan.txt"']),
    (TESTS, [("tests/unit/q_test.cpp", None, 'TEST_CASE("empty") {\n  int x = 1;\n}\nTEST_CASE("checked") {\n  CHECK(x == 1);\n}\n')],
     ['tests/unit/q_test.cpp: TEST_CASE("empty") { has no CHECK or REQUIRE']),
    (TESTS, [("tests/unit/l_test.cpp", None, 'TEST_CASE("v") { CHECK(x == 1); }\n' + "".join(
        f'TEST_CASE("{name} }}") {{\n' + "  CHECK(x == 1);\n" * held + "}\n" for name, held in (("fits", 58), ("long", 59), ("next", 58))))],
     ['tests/unit/l_test.cpp: a TEST_CASE of 61 lines, limit 60: TEST_CASE("long }") {']),
    *((TESTS, [(rel, None, 'TEST_CASE("t") {\n  CHECK(f() == 1);\n}\n')],
       [f"{rel}: a TEST_CASE outside a *_test.cpp file, so no ctest entry runs it"]) for rel in ("tests/bin/t.cpp", "tests/unit/a/t.hpp")),
    (TESTS, [("tests/unit/r_test.cpp", None, 'TEST_CASE("r") {\n  CHECK(true);\n  REQUIRE(1);\n  CHECK(!false);\n}\n')],
     [f"tests/unit/r_test.cpp: assertion that cannot fail: {a}" for a in ("CHECK(true)", "REQUIRE(1)", "CHECK(!false)")]),
    (TESTS, [("tests/s.cmake", None, f"{FLOOR}\nfile(READ ${{ROOT}}/src/a.cpp text)\nfile(STRINGS ${{ROOT}}/README.md lines)\n")],
     [f"tests/s.cmake: test reads a prose or source file: file({a}" for a in ("READ ${ROOT}/src/a.cpp", "STRINGS ${ROOT}/README.md")]),
    (TIDY_, [(".clang-tidy", "  misc-no-recursion,\n", "  misc-no-recursion,\n  modernize-use-auto,\n"),
             (".clang-tidy", ",\n  bugprone-dangling-handle\n", "\n"), (".clang-tidy", "'*'", "''"), (".clang-tidy", ": 60", ": 61")],
     [".clang-tidy checks differ: extra ['modernize-use-auto'] missing ['bugprone-dangling-handle']",
      ".clang-tidy: WarningsAsErrors is not '*'", f".clang-tidy options differ: {OPTIONS}"]),
    (TIDY_, [(".clang-format", ": false", ": true")], [".clang-format lacks FixNamespaceComments: false"]),
    (TIDY_, [(".clang-tidy", "Checks:", "Check:")], [f".clang-tidy checks differ: extra [] missing {sorted(CHECKS)}"]),
    (TIDY_, [(".clang-tidy", TIDY, None)], []),
    (TIDY_, [(".clang-format", "BasedOnStyle: LLVM\nFixNamespaceComments: false\n", None)], [".clang-format lacks FixNamespaceComments: false"]),
    (PRESET, [("CMakePresets.json", '"error"', '"ignore"'), ("CMakePresets.json", ', {"type": "test"}', ""),
              ("CMakePresets.json", '"on"', '"off"')], [NO_TESTS, "CMakePresets.json: workflow check steps are ['configure', 'build']", SANITIZE]),
    (PRESET, [("CMakePresets.json", '"check", "execution"', '"other", "execution"'), ("CMakePresets.json", '"check", "steps"', '"other", "steps"'),
              ("CMakePresets.json", '{"type": "BOOL", "value": "on"}', "true"), ("CMakePresets.json", '"clang-tidy;', '"tidy;')],
     [NO_TESTS, "CMakePresets.json: workflow check steps are []", PRESET_TIDY]),
    (PRESET, [("CMakePresets.json", '{"type": "BOOL", "value": "on"}', '"1"'), ("CMakePresets.json", ";--config-file=${sourceDir}/.clang-tidy", "")],
     [PRESET_TIDY]),
    (PRESET, [("CMakePresets.json", '"check", "cacheVariables"', '"other", "cacheVariables"')], [SANITIZE, PRESET_TIDY, (PIN, MAP)], True),
    (VERSION, [("CMakeLists.txt", "LANGUAGES CXX", "LANGUAGES C CXX")], ["CMakeLists.txt: project LANGUAGES is 'C CXX', want 'CXX'"]),
    (VERSION, [("CMakeLists.txt", " LANGUAGES CXX", "")], ["CMakeLists.txt: project LANGUAGES is None, want 'CXX'"]),
    (VERSION, [("CMakeLists.txt", "project(pickygit", "project(other")], ["CMakeLists.txt: no project(pickygit VERSION <version> ...)"], True),
    (VERSION, [("CMakeLists.txt", CMAKE, None), ("tools/z.cmake", None, "set(z 1)\n")],
     ["CMakeLists.txt: no project(pickygit VERSION <version> ...)", (LAND, BINMODE)], True),
    (VERSION, [("CHANGELOG.md", "## 0.1.0", "## 0.0.9")], ["CHANGELOG.md has no 0.1.0 section"]),
    (VERSION, [("vcpkg.json", '"0.1.0"', '"0.2.0"'), ("vcpkg.json", SHA, "main"), ("vcpkg.json", '"cli11", ', '"cli11", "foo", '),
               ("cmake/deps.cmake", "find_package( CLI11 CONFIG REQUIRED)\n", "set(x 1)\n")],
     ["vcpkg.json: version '0.2.0' is not the CMakeLists.txt project version", "vcpkg.json: no builtin-baseline",
      "vcpkg.json: dependency cli11 is never found by CMake", "vcpkg.json: dependency foo is never found by CMake"]),
    (VERSION, [("vcpkg.json", VCPKG, None)], []),
    (PIN, [(PORT, f"REF {SHA}", "REF v0.23.4"), (PORT, "89abcdef\n", "89abcde\n")],
     [f"{PORT}: no REF of 40 hex digits", f"{PORT}: no 128-hex-digit SHA512"]),
    (PIN, [(PORT, "REF ", "HEAD_REF "), (PORT, "  SHA512", "  SHA256")], [f"{PORT}: no REF of 40 hex digits", f"{PORT}: no 128-hex-digit SHA512"]),
    (PIN, [("vcpkg-configuration.json", '["./ports"]', '["./ports", "./evil"]')], [OVERLAY]),
    (PIN, [("vcpkg-configuration.json", '"./ports"', '"./port"')], [OVERLAY]),
    (PIN, [("vcpkg-configuration.json", '{"overlay-ports": ["./ports"]}\n', None)], [OVERLAY]),
    (PIN, [("CMakePresets.json", '"Release"', '"Debug"')], [MAP]),
    (PIN, [("CMakePresets.json", PRESETS, None)], [MAP]),
    (PIN, [(PORT, CLEAN[PORT], None), ("vcpkg-configuration.json", '{"overlay-ports": ["./ports"]}\n', None),
           ("CMakePresets.json", '"Release"', '"Debug"')], [], True),
    (LAND, [(".github/workflows/ci.yml", "    runs-on: ubuntu-24.04\n    steps:\n      - uses: actions",
             "    if: github.event_name == 'push'\n    runs-on: ubuntu-24.04\n    steps:\n      - uses: actions"),
            (".github/workflows/ci.yml", "cmake==3.29.6", "cmake==3.30.0")], [COMMITS, LINT_JOB]),
    (LAND, [(".github/workflows/ci.yml", "    runs-on: ubuntu-24.04\n    steps:\n      - uses: actions",
             "    if: always()\n    runs-on: ubuntu-24.04\n    steps:\n      - uses: actions"),
            (".github/workflows/ci.yml", "cmake==3.29.6", "cmake==3.29.0")], [COMMITS, LINT_JOB]),
    (LAND, [(".github/workflows/ci.yml", "origin/main HEAD", "HEAD^ HEAD"), (".github/workflows/ci.yml", "lint-cmake-3-29:", "lint-cmake:")],
     [COMMITS, LINT_JOB]),
    (LAND, [(".github/workflows/ci.yml", "\njobs:", "\nsteps:")], [COMMITS, LINT_JOB]),
    (LAND, [("CMakeLists.txt", "binmode.obj", "binmode.lib")], [BINMODE]),
    (LAND, [("CMakeLists.txt", "if(MSVC)", "if(WIN32)")], [BINMODE]),
    (LAND, [(".github/workflows/release.yml", "only system libraries", "system libraries")], [ORDER]),
    (LAND, [(".github/workflows/release.yml", "only system libraries\n        run: ldd x\n      - name: package",
             "package\n        run: ldd x\n      - name: only system libraries")], [ORDER]),
    (LAND, [(".github/workflows/release.yml", "      - name: package\n        run: zip x\n", "")], []),
    (LAND, [("tools/lint.cmake", "no carriage return", "a carriage return"), ("tools/lint.cmake", '"[*]"', '"*"')],
     ["tools/lint.cmake does not report a lone carriage return", GLOB]),
    (LAND, [("tools/lint.cmake", '"[?]"', '"?"')], [GLOB]),
    (FLOW, [(".github/workflows/ci.yml", f"checkout@{SHA}", "checkout@v4")],
     [".github/workflows/ci.yml: actions/checkout@v4 is not pinned to a commit sha"]),
    (FLOW, [(".github/workflows/nightly.yaml", "permissions:\n  contents: read\n", "")], [".github/workflows/nightly.yaml: no top-level permissions"]),
    (FLOW, [(".github/workflows/release.yml", "zip x", "zip bad-expression")],
     [f"actionlint:\n-no-color -shellcheck= -pyflakes= {FLOWS}\n.github/workflows/release.yml:1:1: bad expression"]),
    (OWNER, [("LICENSE", "MIT License\n\nCopyright (c) 2026 nashiams\n\nPermission is hereby granted, free of charge, to any person\n", "x\n")],
     [f"LICENSE lacks {need!r}" for need in ("MIT License", "Copyright (c) 2026 nashiams", "Permission is hereby granted, free of charge")]),
    (OWNER, [(".github/CODEOWNERS", OWNERS, "* @o\n")],
     [f"CODEOWNERS does not cover {g}" for g in GUARDS] + [DEPTH.format(".clang-tidy"), DEPTH.format(".clang-format")]),
    (OWNER, [(".github/CODEOWNERS", "**/.clang-tidy", "x/.clang-tidy"), (".github/CODEOWNERS", "\n.clang-format", "\n/.clang-format"),
             ("fuzz/.clang-tidy", None, "Checks: '-*'\n"), ("src/.clang-format", None, "DisableFormat: true\n")],
     [DEPTH.format(".clang-tidy"), "nested .clang-tidy overrides the root rules: ['fuzz/.clang-tidy']",
      DEPTH.format(".clang-format"), "nested .clang-format overrides the root rules: ['src/.clang-format']"]),
    (INDEX, [("docs/a;b.txt", None, "x\n")], ["a ; in a tracked path splits it in CMake's lists: docs/a;b.txt"]),
    (INDEX, [("docs/link", None, LINK)], ["symlink is tracked: docs/link"]),
    (INDEX, [("proofs.txt", None, "p\tsrc/b.cpp\tint f();\tint g();\n")],
     ["proofs.txt is tracked: it belongs only in the top commit of a wip/**-proof* branch, which runs only the proofs"]),
    (CRLF, [("docs/crlf.txt", None, "a\r\nb\r\n")], ["files with CRLF line endings:\nHEAD:docs/crlf.txt"]),
]


def planted(rows):
    files = dict(CLEAN)
    for _, (_, edits, *_) in rows:
        for rel, old, new in edits:
            if new is None:
                del files[rel]
            elif old is None:
                files[rel] = new
            elif files[rel].count(old) == 1:
                files[rel] = files[rel].replace(old, new)
            else:
                raise ValueError(f"{rel}: {old!r} is not on exactly one place")
    return files


def expected(rows):
    found = []
    for at, (rank, edits, findings, *_) in rows:
        for k, finding in enumerate(findings):
            where, text = finding if isinstance(finding, tuple) else (rank, finding)
            found.append(((where, edits[0][0] if where in (FILE, TESTS, INDEX) else "", at, k), text))
    return [text for _, text in sorted(found)]


def plant(files, current):
    for rel in current.keys() - files.keys():
        (REPO / rel).unlink(missing_ok=True)
    for rel, text in files.items():
        if text is not LINK and current.get(rel) != text:
            (REPO / rel).parent.mkdir(parents=True, exist_ok=True)
            (REPO / rel).write_bytes(text if isinstance(text, bytes) else text.encode())
    git(REPO, "add", "-A")
    for rel in (rel for rel, text in files.items() if text is LINK):
        blob = subprocess.run(["git", "-C", str(REPO), "hash-object", "-w", "--stdin"], input="proofs.txt", capture_output=True,
                              text=True, check=True, env=ENV).stdout.strip()
        git(REPO, "update-index", "--add", "--cacheinfo", f"120000,{blob},{rel}")
    git(REPO, "commit", "-q", "-m", "tree")
    return files


trees = []
for at, row in enumerate(ROWS):
    rels, alone = {rel for rel, _, _ in row[1]}, row[3:] == (True,)
    home = next((t for t in trees if not (alone or t[0] or rels & t[1])), None)
    if home is None:
        home = (alone, set(), [])
        trees.append(home)
    home[1].update(rels)
    home[2].append((at, row))
PATHED = dict(os.environ, PATH=actionlint(SCRATCH), PYTHONIOENCODING="cp1252")
errors, current = Errors(), {}
for rows in [[]] + [t[2] for t in trees]:
    current = plant(planted(rows), current)
    want = expected(rows)
    code, head, sections, out = gate(TOOLS, SCRATCH, "--only", "scan", env=PATHED)
    verdict = "FAIL" if want else "PASS"
    wanted = (1 if want else 0, f"# Gate {git(REPO, 'rev-parse', '--short=7', 'HEAD')}: {verdict}",
              {"scan": [verdict, *(want or ["nothing to report"])]})
    if (code, head, sections) != wanted:
        got = sections.get("scan", [])[1:]
        errors.append(f"rows {[at for at, _ in rows]}: exit {code}, {head}\nmissing {[w for w in want if w not in got]}\n"
                      f"extra {[g for g in got if g not in want]}\ngot  {got}\nwant {want}\n{out[-3000:]}")
sys.exit(1 if errors else 0)
