import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from hono import BASE, ENV, PICKYGIT, TIP, change, closed, corpus, edits_with, opened, piped, run, saved, state
from terminal import Terminal, same

GUIDE, SPACED = "docs/MIGRATION.md", "docs/Umzug für später.md"
CODE = ("package.json", "src/helper/route/index.ts", "src/middleware/etag")
ME = ("-c", "user.name=Pickygit", "-c", "user.email=pickygit@example.com", "-c", "commit.gpgsign=false")
IN_BOTH = ("n", "title", "draft", "files", "lines", "facts", "note", "flag")
LOOK = "pickygit show"
BODY = "why it changed\n\n- and \"how\", für alle"


def begun(name):
    folder = change(name, BASE)
    corpus.git(folder, "checkout", "-q", "-B", "work")
    corpus.git(folder, "mv", GUIDE, SPACED)
    corpus.git(folder, *ME, "commit", "-q", "-m", "docs: rename the guide")
    corpus.git(folder, "checkout", "-q", TIP, "--", *CODE)
    corpus.git(folder, "reset", "-q", "--", *CODE[1:])
    (folder / SPACED).write_text(corpus.git(folder, "show", f"{TIP}:{GUIDE}"), encoding="utf-8", newline="\n")
    return folder


def grows(folder):
    with (folder / "README.md").open("a", encoding="utf-8", newline="\n") as file:
        file.write("\nOne more line.\n")


def started(folder, *words):
    return subprocess.Popen([PICKYGIT, *map(str, words)], cwd=folder, env=ENV, stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8")


def ended(words, process, code):
    out, err = process.communicate()
    same(f"{words}: exit code, lines on stdout and on stderr", [process.returncode, out.count("\n"), err.count("\n")],
         [code, int(code != 2), int(code == 2)])
    return err if code == 2 else json.loads(out)


def did(folder, *words):
    return ended(words, started(folder, *words), 0)


def refused(folder, *words, names=""):
    said = ended(words, started(folder, *words), 2)
    same(f"{words}: the message names {names}, and asks for a look", [names in said, LOOK in said], [True, names == LOOK])


def shown(folder, code=0):
    return ended("show", started(folder, "show"), code)


def planned(folder):
    plan = json.loads(piped(folder))
    same("show and plain pickygit", shown(folder, int(plan["problems"] != [])), plan)
    return plan


def looked(folder, plan):
    commits = [did(folder, "show", row["n"]) for row in plan["commits"]]
    for row, commit in zip(plan["commits"], commits):
        same("a commit alone and in the plan", [commit["schema"], commit["plan"], *map(commit.get, IN_BOTH)],
             [plan["schema"], plan["plan"], *map(row.get, IN_BOTH)])
        for hunk in commit["hunks"]:
            signs = [line[:1] for line in hunk["text"].split("\n")]
            same(f"the counts of {hunk['id']}", [hunk["removed"], hunk["added"]], [signs.count("-"), signs.count("+")])
        same("files and lines", [row["files"], row["lines"]],
             [len({hunk["id"].rpartition(":")[0] for hunk in commit["hunks"]}),
              sum(hunk["removed"] + hunk["added"] for hunk in commit["hunks"])])
    lines = [line for commit in commits for hunk in commit["hunks"] for line in hunk["text"].split("\n")]
    diff = corpus.git(folder, "diff", "HEAD").split("\n")
    same("the changed lines", sorted(line for line in lines if line[:1] in ("-", "+")),
         sorted(line for line in diff if line[:1] in ("-", "+") and line[:4] not in ("--- ", "+++ ")))
    return commits


def held(commits):
    return [sorted(hunk["id"] for hunk in commit["hunks"]) for commit in commits]


def without(groups, *hunks):
    return [at for at, group in enumerate(groups, 1) if not {*group} & {*hunks}]


def changes(folder, plan, *words, **want):
    told = did(folder, *words)
    want = {"schema": plan["schema"], "plan": plan["plan"] + 1, "renumbered": None} | want
    same(f"what {words} prints", {key: told.get(key) for key in want}, want)
    if want["renumbered"]:
        refused(folder, "msg", 3, "fix: on another commit", names=LOOK)
        same("the plan after the refusal", shown(folder)["plan"], told["plan"])
    return told


def moves(folder, plan, groups, hunks, to):
    left = [{*group} - {*hunks} for group in groups]
    if to == "new":
        left.insert([hunks[0] in group for group in groups].index(True), {*hunks})
    else:
        left[to - 1] |= {*hunks}
    after = [sorted(group) for group in left if group]
    told = changes(folder, plan, "move", *hunks, "--to", to, to=[hunks[0] in group for group in after].index(True) + 1,
                   renumbered=len(after) != len(groups) or None, problems=[])
    same("what moved", sorted(told["moved"]), sorted(hunks))
    return told, after


def edits():
    folder = begun("edits")
    repo = state(folder)
    plan = planned(folder)
    commits = looked(folder, plan)
    same("who wrote the titles", {commit["title_by"] for commit in commits}, {"pickygit"})
    texts = {hunk["id"]: hunk["text"] for commit in commits for hunk in commit["hunks"]}
    [vitest] = [hunk for hunk, text in texts.items() if '+    "vitest": "5.1.2"' in text]
    package = [hunk for hunk in texts if hunk.startswith("package.json:") and hunk != vitest]
    guide = [hunk for hunk in texts if hunk.startswith(SPACED + ":")][:2]
    old, new = vitest + "/1-2", vitest + "/3-4"
    groups = held(commits)
    plan, _ = moves(folder, plan, groups, groups[0], 2)
    for words, renumbered in ((("msg", 3, "fix: on the one just shown"), None), (("undo",), None), (("undo",), True)):
        plan = changes(folder, plan, *words, renumbered=renumbered, problems=[])
    plan, groups = moves(folder, plan, groups, package, "new")
    first, last = without(groups, vitest, *package, *guide)[0], without(groups, vitest, *package)[-1]
    groups = [sorted({*group} - {vitest} | {old, new}) if vitest in group else group for group in groups]
    plan, groups = moves(folder, plan, groups, [old, *guide], first)
    plan, groups = moves(folder, plan, groups, [*package, new], last)
    first, last = (at for hunk in (old, new) for at, group in enumerate(groups, 1) if hunk in group)
    for words in (("msg", first, "docs: explain", BODY), ("msg", first, "docs: erklärt den „Umzug“"),
                  ("msg", last, "build: move to vitest 5.1.2"), ("note", last, "! Every test runs on it.")):
        plan = changes(folder, plan, *words, n=words[1], problems=[])
    terminal = Terminal([PICKYGIT, "note", first, "für später"], folder, ENV, width=200)
    same("in a terminal: exit code", terminal.ended(), 0)
    same("in a terminal: the alternate screen", 1049 in terminal.screen.modes, False)
    told = json.loads(terminal.screen.text().replace("\n", "").removeprefix("ready"))
    same("in a terminal: the plan's version", told["plan"], plan["plan"] + 1)
    plan = changes(folder, told, "note", first, "", n=first)
    plan = changes(folder, plan, "undo", problems=[])
    now = planned(folder)
    same("the plan's version and warnings", [now[key] for key in ("plan", "warnings")],
         [plan[key] for key in ("plan", "warnings")])
    after = looked(folder, now)
    same("the hunks of each commit", held(after), groups)
    wrote = {first: ["docs: erklärt den „Umzug“", BODY, "für später"],
             last: ["build: move to vitest 5.1.2", "", "! Every test runs on it."]}
    same("who wrote each title", [commit["title_by"] for commit in after],
         ["agent" if commit["n"] in wrote else "pickygit" for commit in after])
    same("what the agent wrote",
         {n: [after[n - 1].get(key, "") for key in ("title", "body", "note")] for n in wrote}, wrote)
    same("the red flag", after[last - 1].get("flag"), True)
    same("the repo", state(folder), repo)
    grows(folder)
    repo = state(folder)
    again = ("msg", last, "build: test everything with vitest 5.1.2")
    refused(folder, *again, names=LOOK)
    plan = shown(folder, 1)
    same("the title after the refusal", plan["commits"][last - 1]["title"], wrote[last][0])
    same("the problems", [problem["kind"] for problem in plan["problems"]], ["unplaced"])
    told = changes(folder, plan, *again, n=last, problems=plan["problems"])
    moves(folder, told, groups, [told["problems"][0]["hunk"]], last)
    kept = did(folder, "show", first)
    same("what the agent wrote before", [kept[key] for key in ("title", "title_by", "body", "note")],
         [wrote[first][0], "agent", *wrote[first][1:]])
    same("the repo", state(folder), repo)


def refusals():
    folder = begun("refusals")
    did(folder, "show", 1)
    refused(folder, "undo", names=LOOK)
    shown(folder)
    refused(folder, "undo", names="nothing to undo")
    did(folder, "msg", 2, "fix: from the agent")
    terminal = opened(folder)
    for key, asked, text, done in (("c", "─Comment on #1─", "is this für alle?", "commented on #1"),
                                   ("r", "─Reword #1─", " by hand", "#1 reworded")):
        terminal.send(key)
        terminal.shows(asked)
        terminal.send(text + "\r")
        terminal.shows(done)
    closed(terminal)
    repo, plan = state(folder), piped(folder)
    refused(folder, "undo", names=LOOK)
    shown(folder)
    mine = did(folder, "show", 1)
    same("the person's title and comment",
         [mine["title"].endswith(" by hand"), mine["title_by"], [comment["text"] for comment in mine["comments"]]],
         [True, "user", ["is this für alle?"]])
    hunk, above = mine["hunks"][0]["id"], len(json.loads(plan)["commits"]) + 1
    for words in (("undo",), ("msg", 1, "fix: over the person's title"), ("msg", 2, ""), ("msg", 2, "fix: two\nlines"),
                  ("show", above), ("msg", above, "fix: nowhere"), ("note", above, "nowhere"),
                  ("move", hunk, "--to", above), ("move", hunk, "--to", 0)):
        refused(folder, *words)
    for unknown in ("src/nowhere.ts:1", SPACED + ":9999"):
        refused(folder, "move", hunk, unknown, "--to", 2, names=unknown)
    same("the plan after the refusals", piped(folder), plan)
    did(folder, "note", 1, "the agent may still say why")
    did(folder, "undo")
    refused(folder, "undo")
    same("the repo", state(folder), repo)
    grows(folder)
    piped(folder)
    refused(folder, "msg", 1, "fix: over the person's title", names=LOOK)
    shown(folder, 1)
    refused(folder, "msg", 1, "fix: over the person's title", names="a person wrote the title")
    kept = did(folder, "show", 1)
    same("the person's title and comment", [kept[key] for key in ("title", "title_by", "comments")],
         [mine[key] for key in ("title", "title_by", "comments")])


def together():
    folder = begun("together")
    first = shown(folder)["plan"]
    wrote, versions = {}, []
    for turn in range(4):
        both = [(words, started(folder, *words)) for words in
                (("note", 1, f"round {turn}"), ("msg", 2, f"fix: round {turn}"))]
        codes = [process.wait() for _, process in both]
        same("one of two went through", 0 in codes, True)
        for (words, process), code in zip(both, codes):
            told = ended(words, process, 2 if code else 0)
            if code:
                same(f"{words}: the message says what to do", "try again" in told or LOOK in told, True)
            else:
                wrote[words[0]] = words[2]
                versions.append(told["plan"])
    same("the versions", sorted(versions), [first + step for step in range(1, len(versions) + 1)])
    plan = json.loads(piped(folder))
    note, title = plan["commits"][0].get("note"), plan["commits"][1]["title"]
    same("what both wrote", [plan["plan"], note, title], [max(versions), wrote.get("note"), wrote.get("msg", title)])
    _, *steps = (folder / ".git/pickygit/ops.jsonl").read_text(encoding="utf-8").splitlines()
    same("who took each step in the log", [json.loads(step)["who"] for step in steps], ["agent"] * len(versions))


def meanwhile(folder, terminal, name, key, stale=False):
    title = f"fix: before {name}"
    if key == "R":
        terminal.send(key)
        terminal.says("editor asks")
    if stale:
        refused(folder, "msg", 2, title, names=LOOK)
        shown(folder)
    did(folder, "msg", 2, title)
    terminal.send("\r" if key == "R" else key)
    terminal.shows(title)
    same(f"the title after {name}", saved(folder)["commits"][1]["title"], title)


def beside():
    folder = begun("beside")
    terminal = opened(folder, env=edits_with(folder, "append"))
    meanwhile(folder, terminal, "the first undo", "z", stale=True)
    terminal.send("x")
    terminal.shows("· 1 reviewed")
    for name, key in (("an arrow", "\x1b[A"), ("an undo", "z"), ("an editor", "R"), ("a review", "x")):
        meanwhile(folder, terminal, name, key, stale=name == "an arrow")
        same(f"the person's own step after {name}", saved(folder)["commits"][0].get("reviewed"), True)
    closed(terminal, left="ready\neditor asks")
    same("who wrote the title", did(folder, "show", 2)["title_by"], "agent")


run({"edits": [edits], "refusals": [refusals], "together": [together], "beside": [beside]}[sys.argv[5]])
