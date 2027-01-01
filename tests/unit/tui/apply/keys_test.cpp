#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "tui/keys/session.hpp"
#include "tui/screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
using Lines = std::vector<std::string>;
constexpr std::string_view edge = "│";
constexpr std::size_t popup_start = edge.size() + 29;

Lines inside(State state) {
  state.view = View::full;
  Lines out{};
  for (const std::string& row : rows_of(render(state, {124, 36}))) {
    if (row.find(edge, popup_start) == popup_start) {
      const std::string text = row.substr(popup_start + edge.size());
      const std::string shown = text.substr(0, text.find(edge));
      out.push_back(shown.substr(0, shown.find_last_not_of(' ') + 1));
    }
  }
  return out;
}

KeySession asked(const ApplyPopup& progress) {
  KeySession session = four();
  session.state.branch = "main";
  press(session, {"m"});
  REQUIRE(std::holds_alternative<ApplyPopup>(session.state.popup));
  session.state.popup = progress;
  return session;
}

ApplyPopup at_stage(ApplyStage stage) { return {.stage = stage, .all = 4, .command = "make"}; }

ApplyPopup refused(ApplyStage stage) {
  ApplyPopup popup = at_stage(stage);
  popup.problems = {{.what = "#3 the title", .lines = {"no scope"}},
                    {.what = "#2 the build", .lines = {"b.ts:2: no such name", "1 error"}}};
  return popup;
}

bool closed(const KeySession& session) {
  return std::holds_alternative<std::monostate>(session.state.popup);
}
}

TEST_CASE("m shows the popup at once and the screen goes to work") {
  KeySession session = four();
  CHECK(!at_work(session.state));
  press(session, {"m"});
  CHECK(std::holds_alternative<std::monostate>(session.action));
  CHECK(at_work(session.state));
  CHECK(inside(session.state) == Lines{" Writes 4 commits on a detached HEAD",
                                       " … checking the titles: 0 of 4", "",
                                       " Apply 4 commits · not ready yet", " Cancel"});
}

TEST_CASE("the popup says what is being done until everything is ready") {
  ApplyPopup progress = at_stage(ApplyStage::trees);
  progress.done = 1;
  CHECK(at_work(asked(progress).state));
  CHECK(inside(asked(progress).state) == Lines{" Writes 4 commits on main",
                                               " … putting the commits together: 1 of 4", "",
                                               " Apply 4 commits · not ready yet", " Cancel"});
  progress.stage = ApplyStage::builds;
  CHECK(at_work(asked(progress).state));
  CHECK(inside(asked(progress).state) == Lines{" Writes 4 commits on main",
                                               " … building each commit: 1 of 4 · make", "",
                                               " Apply 4 commits · not ready yet", " Cancel"});
  progress.stage = ApplyStage::ready;
  CHECK(!at_work(asked(progress).state));
  CHECK(inside(asked(progress).state) == Lines{" Writes 4 commits on main",
                                               " ✓ build and tests pass on 4 of 4 commits", "",
                                               " Apply 4 commits", " Cancel"});
}

TEST_CASE("without a build command the popup says so and still offers Apply") {
  const std::string warning = R"(no build check: git config pickygit.check "<command>")";
  const ApplyPopup progress{.stage = ApplyStage::ready, .all = 4, .warnings = {warning}};
  CHECK(inside(asked(progress).state) ==
        Lines{" Writes 4 commits on main", " ! " + warning, "", " Apply 4 commits", " Cancel"});
}

TEST_CASE("enter on Apply writes the commits once everything is ready, and not before") {
  for (const ApplyStage stage : {ApplyStage::titles, ApplyStage::trees, ApplyStage::builds}) {
    KeySession early = asked(at_stage(stage));
    press(early, {"enter"});
    CHECK(std::holds_alternative<std::monostate>(early.action));
    CHECK(at_work(early.state));
  }
  for (const bool signs : {false, true}) {
    ApplyPopup progress = at_stage(ApplyStage::ready);
    progress.signs = signs;
    KeySession session = asked(progress);
    press(session, {"enter"});
    REQUIRE(std::holds_alternative<WriteCommits>(session.action));
    CHECK(std::get<WriteCommits>(session.action).signs == signs);
    CHECK(closed(session));
    CHECK(session.state.message == "writing 4 commits…");
  }
}

TEST_CASE("what was written is counted, and the commit before it has a name") {
  CHECK(written_words(1, "") == "1 commit written");
  CHECK(written_words(23, "refs/a/1") == "23 commits written · before: refs/a/1");
}

TEST_CASE("an empty plan offers nothing to apply") {
  KeySession session{};
  const std::string screen = render(session.state, {160, 45});
  CHECK(screen.contains("│nothing to apply  "));
  CHECK(screen.contains("│no commits to create  "));
  CHECK(!screen.contains("nothing written yet"));
  press(session, {"m"});
  CHECK(closed(session));
}

TEST_CASE("esc and Cancel stop it at every stage") {
  for (const ApplyStage stage :
       {ApplyStage::titles, ApplyStage::trees, ApplyStage::builds, ApplyStage::ready}) {
    for (const ApplyPopup& progress : {at_stage(stage), refused(stage)}) {
      for (const Lines& keys : {Lines{"esc"}, Lines{"down", "enter"}}) {
        KeySession session = asked(progress);
        press(session, keys);
        CHECK(std::holds_alternative<CancelApply>(session.action));
        CHECK(closed(session));
        CHECK(!at_work(session.state));
        CHECK(session.state.message == "nothing was written");
      }
    }
  }
}

TEST_CASE("a problem takes Apply away, and the rest is still checked") {
  const Lines problems{" Nothing can be written. Fix these, then press m again:",
                       " ✗ #3 the title",
                       "   no scope",
                       " ✗ #2 the build",
                       "   b.ts:2: no such name",
                       "   1 error"};
  Lines working = problems;
  working.insert(working.end(), {" … building each commit: 0 of 4 · make", "", " Cancel"});
  CHECK(inside(asked(refused(ApplyStage::builds)).state) == working);
  CHECK(at_work(asked(refused(ApplyStage::builds)).state));
  Lines ended = problems;
  ended.insert(ended.end(), {"", " Cancel"});
  KeySession session = asked(refused(ApplyStage::ready));
  CHECK(inside(session.state) == ended);
  press(session, {"enter"});
  CHECK(std::holds_alternative<CancelApply>(session.action));
}

TEST_CASE("m lists what is wrong in the plan itself and prepares nothing") {
  KeySession session = four();
  press(session, {"enter", "ctrl+p"});
  choose(session, "Move back to Files");
  session.state.tree[1].unplaced = true;
  session.state.plan[0].problem = "needs #2 first · move it up: ctrl+k";
  session.state.plan[1].problem = "needs #3 first · move it up: ctrl+k";
  press(session, {"m"});
  CHECK(!at_work(session.state));
  CHECK(inside(session.state) == Lines{" Nothing can be written. Fix these, then press m again:",
                                       " ✗ #1 needs #2 first · move it up: ctrl+k",
                                       " ✗ #2 needs #3 first · move it up: ctrl+k",
                                       " ✗ a.ts has lines in no commit · place them: ctrl+p in [2]",
                                       " ✗ b.ts has lines in no commit · place them: ctrl+p in [2]",
                                       "", " Cancel"});
  press(session, {"enter"});
  CHECK(closed(session));
}

TEST_CASE("the cursor stays where the person put it while the list grows") {
  struct Case {
    Lines keys{};
    std::string before{};
    std::string after{};
  };
  for (const Case& each :
       {Case{{}, "4 of 5", "9 of 9"}, Case{{"k", "k"}, "2 of 5", "2 of 9"},
        Case{{"j", "j"}, "5 of 5", "9 of 9"}, Case{{"j", "k"}, "4 of 5", "9 of 9"}}) {
    const auto shows = [](const KeySession& session, const std::string& position) {
      return render(session.state, {124, 36}).contains("─" + position + "─╯");
    };
    KeySession session = asked(at_stage(ApplyStage::titles));
    press(session, each.keys);
    CHECK(shows(session, each.before));
    std::get<ApplyPopup>(session.state.popup).problems = refused(ApplyStage::titles).problems;
    CHECK(shows(session, each.after));
  }
  KeySession session = asked(refused(ApplyStage::ready));
  press(session, {"k", "k", "k"});
  CHECK(render(session.state, {124, 36}).contains("─5 of 8─╯"));
}

TEST_CASE("the screen's own keys do nothing while the popup is open") {
  for (const std::string key : {"q", "z", "m", "x", "tab", "?", "space", ""}) {
    KeySession session = asked(at_stage(ApplyStage::ready));
    const std::string before = looks(session.state, {124, 36}) + render(session.state, {124, 36});
    press(session, {key});
    CHECK(std::holds_alternative<std::monostate>(session.action));
    CHECK(looks(session.state, {124, 36}) + render(session.state, {124, 36}) == before);
  }
  KeySession session = asked(at_stage(ApplyStage::ready));
  press(session, {"ctrl+c"});
  CHECK(std::holds_alternative<Quit>(session.action));
}
}
