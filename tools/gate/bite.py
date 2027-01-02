import json
import math
import re
import tempfile
from pathlib import Path
from typing import NamedTuple

from text import kind_of
from tree import read, run, tail

GOTO = ("int gate_probe_goto{t}(int n) {{\n  int i = 0;\nagain:\n  i = i + 1;\n"
        "  if (i < n) {{\n    goto again;\n  }}\n  return i;\n}}")


LARGEST_PROBE = 20


class Probe(NamedTuple):
    name: str
    edits: list
    files: dict
    fmt: bool
    kind: str
    marker: str | None


def has_room(path):
    beside = [file for file in path.parent.iterdir() if file.suffix in (".cpp", ".hpp")]
    size = {file: read(file).count("\n") for file in beside}
    return size[path] + LARGEST_PROBE <= 400 and sum(size.values()) + LARGEST_PROBE <= 1000


def targets(root):
    rc, out, err = run(["cmake", "-S", ".", "-B", "build/check", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"], cwd=root)
    if rc != 0:
        raise RuntimeError("reconfigure failed: " + tail(out + err, 20))
    entries = json.loads(read(root / "build/check/compile_commands.json"))
    full = [(Path(e["directory"]) / e["file"]).resolve() for e in entries]
    base = root.resolve()
    rels = sorted({f.relative_to(base).as_posix() for f in full if f.is_relative_to(base)})
    src = next((r for r in rels if r.startswith("src/core/") and r.endswith(".cpp")), None)
    test = next((r for r in rels if r.startswith("tests/unit/") and r.endswith(".cpp")
                 and "TEST_CASE" in read(root / r) and has_room(root / r)), None)
    if not src or not test:
        raise RuntimeError(f"no src/core .cpp, or no tests/unit test file with room (src={src}, test={test})")
    return src, test


def decls(n, tag):
    return "".join(f"int gate_probe_{tag}_{i}();\n" for i in range(n))


def size_probes(root):
    core = sum(p.read_bytes().count(b"\n") for p in (root / "src/core").rglob("*") if p.is_file())
    limit = int(re.search(r"set\(limits (\d+)", read(root / "tools/lint.cmake")).group(1))
    budget = {f"src/core/gate_probe_b{k}/gate_probe_b{k}.cpp": decls(380, f"b{k}")
              for k in range(math.ceil(max(0, limit + 1 - core) / 380))}
    folder_bad = {f"src/core/gate_probe_fl/gate_probe_fl{k}.cpp": decls(n, f"fl{k}")
                 for k, n in enumerate((400, 400, 201))}
    folder_ok = {f"tests/unit/gate_probe_fo/gate_probe_fo{k}.cpp": decls(n, f"fo{k}")
                 for k, n in enumerate((400, 400, 200))}
    folder_ok["tests/unit/gate_probe_fo/sub/gate_probe_fs.cpp"] = decls(400, "fs")
    return [
        ("401-line file", [], {"src/core/gate_probe_long.cpp": decls(401, "l")},
         True, "build", r"gate_probe_long\.cpp:\d+: file-lines:"),
        ("400-line file passes", [], {"tests/unit/gate_probe_edge/gate_probe_edge.cpp": decls(400, "e")},
         True, "pass", None),
        ("folder of 1,000 lines passes, its subfolder counts on its own", [], folder_ok, True, "pass", None),
        ("folder over 1,000 lines", [], folder_bad, True, "build", r"src/core/gate_probe_fl:0: folder-lines:"),
        ("src/core over its budget", [], budget, True, "build", r"folder-budget"),
    ]


def lint_probes(src, test):
    return [
        ("control: harmless code builds and passes", [(src, "int gate_probe_ok();"),
         (test, 'TEST_CASE("gate probe ok") {\n  CHECK(1 + 1 == 2);\n}')], {}, True, "pass", None),
        ("// comment in src", [(src, "int gate_probe_c();  // gate probe")], {}, False, "build", r": comment:"),
        ("/* */ comment in tests", [(test, "/* gate probe */\nint gate_probe_c2();")],
         {}, False, "build", r": comment:"),
        ("lint suppression in tests", [(test, "int gate_probe_n();  // NOLIN" "T")], {}, False, "build", r": nolint:"),
        ("#if in src", [(src, "#if 1\nint gate_probe_if();\n#endif")], {}, True, "build", r": preprocessor:"),
        ("## in src", [(src, "#define GATE_PROBE_CAT(a, b) a##b")], {}, True, "build", r": preprocessor:"),
        ("__VA_ARGS__ in src", [(src, "#define GATE_PROBE_VA(...) __VA_ARGS__")],
         {}, True, "build", r": preprocessor:"),
        ("bad formatting", [(src, "int  gate_probe_fmt( ){return 1;}")], {}, False, "build", r": format:"),
        ("test opens a file itself", [(test, '#include <fstream>\nTEST_CASE("gate probe fixture") {\n'
                                             '  std::ifstream in("README.md");\n  CHECK(in.good());\n}')],
         {}, True, "build", r": fixture:"),
        ("nested .clang-format turning formatting off", [(src, "int  gate_probe_nfmt( ){return 1;}")],
         {str(Path(src).parent / ".clang-format"): "DisableFormat: true\n"}, False, "build", r": format:"),
        ("#pragma in src", [(src, '#pragma GCC diagnostic ignored "-Wconversion"\n'
                                  'int gate_probe_prag(long long value) {\n'
                                  "  return value;\n}")], {}, True, "build", r": preprocessor:"),
        ("byte order mark then #pragma in src", [],
         {"src/core/gate_probe_bom.cpp": "\ufeff#pragma GCC diagnostic ignored "
                                         '"-Wconversion"\nint gate_probe_bom(long long value) {\n  return value;\n}\n'},
         False, "build", r"gate_probe_bom\.cpp:1: preprocessor:"),
        ("#pragma in tests", [(test, '#pragma GCC diagnostic ignored "-Wsign-conversion"\n'
                                     "unsigned gate_probe_tprag(int value) {\n  return value;\n}")],
         {}, True, "build", r": preprocessor:"),
        ("test includes a .cmake script", [(test, '#include "gate_probe_inc.cmake"')],
         {str(Path(test).parent / "gate_probe_inc.cmake"): "int gate_probe_inc = 1;\n"},
         True, "build", r": preprocessor:"),
        ("ignore file beside the lint", [], {"src/core/gate_probe_ign.cpp": "int  gate_probe_ign( ){return 1;}\n",
                                             "tools/src/core/gate_probe_ign.cpp": "",
                                             "tools/.clang-format-ignore": "src/**\ntests/**\n"},
         False, "build", r"gate_probe_ign\.cpp:\d+: format:"),
        ("header named vcpkg_installed", [],
         {"src/core/include/core/vcpkg_installed.hpp": "#pragma once\nint gate_probe_vi();\n"},
         True, "build", r"vcpkg_installed\.hpp:0: path:"),
        ("#if 0 in tests", [(test, "#if 0\nint gate_probe_tif();\n#endif")], {}, True, "build", r": preprocessor:"),
        ("line splice in tests", [(test, "int gate_probe_spl\\\nice = 1;")], {}, False, "build", r": preprocessor:"),
        ("object-like #define in src", [(src, "#define GATE_PROBE_FOREVER for (;;)")],
         {}, True, "build", r": preprocessor:"),
        ("comment in version.cpp.in", [("src/core/version.cpp.in", "int gate_probe_in();  // gate probe")],
         {}, False, "build",
         r"version\.cpp\.in:\d+: comment:"),
        ("comment after a raw string", [(src, 'const char* gate_probe_raw = R"(a"b)";  // gate probe')],
         {}, False, "build", r": comment:"),
        ("hex digit separator then a comment", [(src, "int gate_probe_hex = 0xA'B;  // gate probe")],
         {}, False, "build", r": comment:"),
        ("url and #if inside strings pass", [(src, 'const char* gate_probe_url = R"({"url":"http://x"})";\n'
                                                   'const char* gate_probe_hash = "#if ## heading";')],
         {}, True, "pass", None),
        ("test defines its own fixture()",
         [(test, "#include <fstream>\n#include <string>\nstd::string fixture(const char* name) {\n"
                 "  std::ifstream in(name);\n  return in.good() ? \"y\" : \"n\";\n}")],
         {}, True, "build", r": fixture:"),
    ]


def compiler_probes(src, test):
    hdr = "src/core/include/core/base.hpp"
    body = "".join(f"  value = value + {i};\n" for i in range(1, 62))
    rec = "int gate_probe_rec(int n) {\n  if (n <= 0) {\n    return 0;\n  }\n  return gate_probe_rec(n - 1) + 1;\n}"
    hrec = ("inline int gate_probe_hrec(int n) {\n  if (n <= 0) {\n    return 0;\n  }\n"
            "  return gate_probe_hrec(n - 1) + 1;\n}")
    return [
        ("stray macro", [(src, "#define GATE_PROBE_LIMIT 3")], {}, True, "build", r"\[cppcoreguidelines-macro-usage"),
        ("recursion", [(src, rec)], {}, True, "build", r"\[misc-no-recursion"),
        ("recursion in a header", [(hdr, hrec)], {}, True, "build", r"base\.hpp:\d+:\d+: \w+: .*\[misc-no-recursion"),
        ("goto", [(src, GOTO.format(t=""))], {}, True, "build", r"\[cppcoreguidelines-avoid-goto"),
        ("goto in tests", [(test, GOTO.format(t="t"))], {}, True, "build", r"\[cppcoreguidelines-avoid-goto"),
        ("goto in a target added last",
         [("CMakeLists.txt", "add_executable(gate_probe_late tests/gate_probe_late.cpp)")],
         {"tests/gate_probe_late.cpp": "int main() {\n  return 0;\n}\n" + GOTO.format(t="l") + "\n"},
         True, "build", r"gate_probe_late\.cpp:\d+:\d+: \w+: .*\[cppcoreguidelines-avoid-goto"),
        ("narrowing in a target added last",
         [("CMakeLists.txt", "add_executable(gate_probe_bare tests/gate_probe_bare.cpp)")],
         {"tests/gate_probe_bare.cpp": "int gate_probe_bare(long long value) {\n  return value;\n}\nint main() {\n"
                                       "  return gate_probe_bare(0);\n}\n"},
         True, "build", r"gate_probe_bare\.cpp(:\d+:\d+: .*(conversion|shorten-64-to-32)|\(\d+\).*C4244)"),
        ("nested .clang-tidy turning checks off", [(src, GOTO.format(t="n"))],
         {str(Path(src).parent / ".clang-tidy"): "Checks: '-*,bugprone-use-after-move'\n"},
         True, "build", r"\[cppcoreguidelines-avoid-goto"),
        ("61-line function", [(src, "int gate_probe_big(int value) {\n" + body + "  return value;\n}")], {},
         True, "build", r"\[readability-function-size"),
        ("uninitialised variable",
         [(src, "int gate_probe_init(int n) {\n  int value;\n  value = n;\n  return value;\n}")],
         {}, True, "build", r"\[cppcoreguidelines-init-variables"),
        ("malloc", [(src, "#include <cstdlib>\nvoid gate_probe_malloc() {\n  void* block = std::malloc(4);\n"
                          "  std::free(block);\n}")],
         {}, True, "build", r"\[cppcoreguidelines-no-malloc"),
        ("ignored std::expected", [(src, "#include <expected>\nstd::expected<int, int> gate_probe_result(int n) {\n"
                                         "  return n;\n}\nvoid gate_probe_ignore() {\n  gate_probe_result(1);\n}")],
         {}, True, "build", r"\[bugprone-unused-return-value"),
        ("use after move",
         [(src, "#include <string>\n#include <utility>\nstd::size_t gate_probe_move(std::string text) {\n"
                                  "  std::string other = std::move(text);\n  return text.size() + other.size();\n}")],
         {}, True, "build", r"\[bugprone-use-after-move"),
        ("infinite loop", [(src, "void gate_probe_spin(int n) {\n  int i = 0;\n  while (i < n) {\n  }\n}")], {},
         True, "build", r"\[bugprone-infinite-loop"),
        ("dangling string_view", [(src, "#include <string>\n#include <string_view>\nstd::size_t gate_probe_view() {\n"
                                        "  std::string_view view = std::string(\"abc\");\n  return view.size();\n}")],
         {}, True, "build", r"\[bugprone-dangling-handle"),
        ("narrowing warning in src", [(src, "int gate_probe_narrow(long long value) {\n  return value;\n}")], {},
         True, "build",
         r"Werror=conversion|\[-Wconversion|Wshorten-64-to-32|clang-diagnostic-(conversion|shorten-64-to-32)|C4244"),
        ("sign warning in tests", [(test, "unsigned gate_probe_sign(int value) {\n  return value;\n}")],
         {}, True, "build", r"sign-conversion"),
        ("missing switch case", [(src, "enum class GateProbeKind { a, b };\n"
                                       "int gate_probe_switch(GateProbeKind kind) {\n"
                                       "  switch (kind) {\n    case GateProbeKind::a:\n      return 1;\n"
                                       "  }\n  return 0;\n}")],
         {}, True, "build", r"Werror=switch|\[-Wswitch|clang-diagnostic-switch|C4062"),
        ("heap overflow in a test", [(test, '#include <vector>\nTEST_CASE("gate probe asan") {\n'
                                            '  std::vector<int> values(1, 0);\n  int* data = values.data();\n'
                                            '  CHECK(data[2] == 0);\n}')], {}, True, "run", r"AddressSanitizer"),
        ("signed overflow in a test", [(test, '#include <climits>\nTEST_CASE("gate probe ubsan") {\n'
                                              '  volatile int big = INT_MAX;\n  int sum = big + 1;\n'
                                              '  CHECK(sum != 0);\n}')],
         {}, True, "run", r"runtime error"),
    ]


def trial(root, edits, new_files, fmt_paths, tests):
    backups, created = {}, []
    try:
        for rel, add in edits:
            p = root / rel
            cur = read(p)
            backups.setdefault(rel, p.read_bytes())
            p.write_bytes((cur + ("" if cur.endswith("\n") else "\n") + add + "\n").encode())
        for rel, content in new_files.items():
            made = [d for d in reversed((root / rel).parents) if d.is_relative_to(root) and not d.exists()]
            created.extend(made)
            for d in made:
                d.mkdir()
            (root / rel).write_bytes(content.encode())
        if fmt_paths:
            with tempfile.TemporaryDirectory() as folder:
                copies = {rel: Path(folder, str(at), "stdin.cpp") for at, rel in enumerate(sorted(fmt_paths))}
                for rel, copy in copies.items():
                    copy.parent.mkdir()
                    copy.write_bytes((root / rel).read_bytes())
                code, out, err = run(["clang-format", "-i", f"--style=file:{root / '.clang-format'}",
                                      *map(str, copies.values())], cwd=root)
                if code != 0:
                    raise RuntimeError("clang-format failed on the probes:\n" + tail(out + err, 20))
                for rel, copy in copies.items():
                    (root / rel).write_bytes(copy.read_bytes())
        rc, out, err = run(["cmake", "--build", "build/check", "--", "-k", "0"], cwd=root, timeout=1800)
        if rc != 0 or not tests:
            return rc, out + err, None, ""
        trc, tout, terr = run(["ctest", "--test-dir", "build/check", "--output-on-failure",
                             "--timeout", "120", "-L", "^quick$"],
                              cwd=root, timeout=1800)
        return rc, out + err, trc, tout + terr
    finally:
        for rel, data in backups.items():
            (root / rel).write_bytes(data)
        for rel in new_files:
            (root / rel).unlink(missing_ok=True)
        for folder in reversed(created):
            folder.rmdir()


def probe(root, log, name, edits, new_files, fmt, kind, marker):
    cpp = {r for r in [r for r, _ in edits] + list(new_files) if kind_of(Path(r)) == "cpp"}
    rc, blog, trc, tlog = trial(root, edits, new_files, cpp if fmt else set(), kind != "build")
    slug = re.sub(r"\W+", "-", name).strip("-")[:40]
    if kind == "build":
        hit = re.search(marker, blog)
        if rc != 0 and hit:
            return True, f"build failed with {hit.group(0).strip()!r}"
        where = log(f"bite-{slug}.log", blog)
        seen = f"build {'failed' if rc else 'PASSED'} but {marker!r} was not reported (log {where})"
        return False, seen + ("\n" + tail(blog, 25) if rc else "")
    if rc != 0:
        return False, f"the probe should build but did not (log {log(f'bite-{slug}.log', blog)}):\n" + tail(blog, 25)
    if kind == "pass":
        return (True, "built and tests passed") if trc == 0 else (False, "tests failed:\n" + tail(tlog, 25))
    hit = re.search(marker, tlog)
    if trc != 0 and hit:
        return True, f"tests failed with {hit.group(0)!r}"
    return False, f"tests {'failed' if trc else 'PASSED'} without {marker!r} (log {log(f'bite-{slug}.log', tlog)})"


def batch(root, log, group, number, src, test):
    if len(group) < 2:
        return [(g.name, *probe(root, log, *g)) for g in group]
    includes = "".join(line + "\n" for line in read(root / test).split("\n") if line.startswith("#include"))
    plan, edits, new_files, fmt_paths, plain = [], [], {}, set(), set()
    for i, (name, p_edits, p_files, fmt, kind, marker) in enumerate(group):
        token, files = None, dict(p_files)
        for rel, add in p_edits:
            if kind == "build" and rel in (src, test) and name not in ("goto", "goto in tests"):
                home = (Path(rel).parent / f"gate_probe_{'s' if rel == src else 't'}{i:02d}.cpp").as_posix()
                files[home] = (includes if "TEST_CASE" in add else "") + add + "\n"
                token = Path(home).name
            else:
                edits.append((rel, add))
                files.setdefault(rel, None)
                token = Path(rel).name if rel in (src, test) else token
        cpp = {r for r in files if kind_of(Path(r)) == "cpp"}
        (fmt_paths if fmt else plain).update(cpp)
        new_files.update({r: c for r, c in files.items() if c is not None})
        plan.append((name, kind, marker, token))
    if fmt_paths & plain:
        raise RuntimeError(f"batch {number} formats a file that another probe needs unformatted: {fmt_paths & plain}")
    tests = group[0].kind == "pass"
    rc, blog, trc, tlog = trial(root, edits, new_files, fmt_paths, tests)
    where = log(f"bite-batch-{number}.log", blog + ("\n--- ctest\n" + tlog if tlog else ""))
    results = []
    for one, (name, kind, marker, token) in zip(group, plan):
        if tests and rc == 0 and trc == 0:
            results.append((name, True, f"built and tests passed (batch {number}, log {where})"))
            continue
        own = re.compile(rf"(^|[/\\]){re.escape(token)}[:(]") if token else None
        hit = next((m for line in blog.split("\n") if own is None or own.search(line)
                    for m in [re.search(marker, line)] if m), None) if kind == "build" else None
        if rc != 0 and hit:
            results.append((name, True, f"build failed with {hit.group(0).strip()!r} (batch {number}, log {where})"))
        else:
            ok, detail = probe(root, log, *one)
            results.append((name, ok, detail + f" (alone, after batch {number} showed no evidence)"))
    return results


def bite(root, log):
    rc, out, err = run(["cmake", "--preset", "check"], cwd=root, timeout=1800)
    if rc == 0:
        rc, out, err = run(["cmake", "--build", "--preset", "check"], cwd=root, timeout=5400)
    if rc != 0:
        return False, [f"the check build failed (log {log('check.log', out + err)}):\n" + tail(out + err, 40)]
    src, test = targets(root)
    probes = [Probe(*p) for p in lint_probes(src, test) + size_probes(root) + compiler_probes(src, test)]
    nested = [p for p in probes if p.kind == "build" and any(Path(f).name.startswith(".clang-") for f in p.files)]
    groups = [[p for p in probes if p.kind == "pass"]] + [[p] for p in probes if p.kind == "run"]
    groups += [nested, [p for p in probes if p.kind == "build" and p not in nested]]
    errs, passed = [], []
    for number, group in enumerate(groups, 1):
        for name, ok, detail in batch(root, log, group, number, src, test):
            (passed if ok else errs).append(f"{name}: {detail}")
            if name.startswith("control") and not ok:
                errs.append("control probe failed, so the other probes mean nothing")
                return False, errs + [f"ok: {p}" for p in passed]
    return not errs, errs + [f"ok: {p}" for p in passed] if errs else passed
