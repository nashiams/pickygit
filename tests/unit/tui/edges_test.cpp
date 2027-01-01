#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
std::string repeated(std::string_view piece, std::size_t count) {
  std::string out{};
  for (std::size_t at = 0; at < count; ++at) {
    out += piece;
  }
  return out;
}

State one_file(View view) { return {{made_up("a.txt", {" one", "-two", "+three"})}, 0, view}; }

std::string halves(std::string_view old_side, std::string_view new_side) {
  return "│" + std::string(old_side) + std::string(58 - old_side.size(), ' ') + "││" +
         std::string(new_side) + std::string(58 - new_side.size(), ' ') + "│";
}

std::vector<std::string> side_rows(const std::vector<std::string>& lines) {
  std::vector<std::string> rows =
      rows_of(render({{made_up("a.txt", lines)}, 0, View::full}, {120, 16}));
  REQUIRE(rows.size() == 16);
  return rows;
}
}

TEST_CASE("below 60 x 16 the screen only asks for a bigger window") {
  const State state = one_file(View::normal);
  CHECK(render(state, {59, 16}) == "make the window bigger\n" + std::string(15, '\n'));
  CHECK(looks(state, {59, 16}) == std::string(16, '\n'));
  CHECK(render(state, {60, 15}) == "make the window bigger\n" + std::string(14, '\n'));
  CHECK(render(state, {10, 16}) == "make the w\nindow bigg\ner\n" + std::string(13, '\n'));
  CHECK(render(state, {20, 1}) == "make the window bigg\n");
  CHECK(render(state, {1, 16}) == "m\na\nk\ne\n\nt\nh\ne\n\nw\ni\nn\nd\no\nw\n\n");
  CHECK(render(state, {0, 5}) == std::string(5, '\n'));
  CHECK(render(state, {20, 0}).empty());
  CHECK(render(state, {0, 0}).empty());
  CHECK(looks(state, {0, 0}).empty());
  CHECK(rows_of(render(state, {60, 16})).front() ==
        "╭─[1]-Status" + repeated("─", 11) + "╮╭─Patch" + repeated("─", 28) + "╮");
}

TEST_CASE("side by side starts at 120 columns, and only in full") {
  CHECK(rows_of(render(one_file(View::full), {119, 16})).front().starts_with("╭─Patch"));
  CHECK(rows_of(render(one_file(View::full), {120, 16})).front().starts_with("╭─Old"));
  CHECK(rows_of(render(one_file(View::half), {160, 16})).front().find("Old") == std::string::npos);
}

TEST_CASE("a line as wide as the patch takes one row, one more cell takes two") {
  const State state{
      {made_up("a.txt", {"+" + std::string(57, 'a'), "+" + std::string(58, 'b')})}, 0, View::full};
  const std::vector<std::string> rows = rows_of(render(state, {60, 16}));
  REQUIRE(rows.size() == 16);
  CHECK(rows[3] == "│+" + std::string(57, 'a') + "│");
  CHECK(rows[4] == "│+" + std::string(57, 'b') + "│");
  CHECK(rows[5] == "│ b" + std::string(56, ' ') + "│");
  CHECK(rows[6] == "│" + std::string(58, ' ') + "│");
}

TEST_CASE("a file past the end of the change draws an empty patch") {
  State state = one_file(View::full);
  state.open = 1;
  State empty{};
  empty.view = View::full;
  CHECK(render(state, {60, 16}) == render(empty, {60, 16}));
}

TEST_CASE("a mark joins the letter before it, and nothing lands past the last row") {
  const std::string line = "+" + std::string(57, 'a') + "e" + utf8(0x301) + std::string(510, 'b') +
                           utf8(0x202E) + utf8(0x301);
  const State state{{made_up("a.txt", {line})}, 0, View::full};
  const std::vector<std::string> rows = rows_of(render(state, {60, 16}));
  REQUIRE(rows.size() == 16);
  CHECK(rows[3] == "│+" + std::string(57, 'a') + "│");
  CHECK(rows[4] == "│ e" + utf8(0x301) + std::string(56, 'b') + "│");
  CHECK(rows[12] == "│ " + std::string(55, 'b') + "<2│");
  CHECK(rows[13] == "╰" + repeated("─", 58) + "╯");
}

TEST_CASE("a mark whose letter no longer fits is not drawn on the last letter that does") {
  const std::string path = std::string(683, 'a') + '\x01' + utf8(0x301);
  const State state{{made_up(path, {"+b"})}, 0, View::full};
  const std::vector<std::string> rows = rows_of(render(state, {60, 16}));
  REQUIRE(rows.size() == 16);
  CHECK(rows[1] == "│ " + std::string(57, 'a') + "│");
  CHECK(rows[12] == "│ " + std::string(56, 'a') + "^│");
  CHECK(rows[13] == "╰" + repeated("─", 58) + "╯");
}

TEST_CASE("the message and the bar take the last two rows") {
  State state = one_file(View::full);
  state.message = "✓ #3 reviewed · undo: z";
  const std::vector<std::string> rows = rows_of(render(state, {80, 16}));
  REQUIRE(rows.size() == 16);
  CHECK(rows[13] == "╰" + repeated("─", 78) + "╯");
  CHECK(rows[14] == "✓ #3 reviewed · undo: z");
  CHECK(rows[15] ==
        "Looks right: x | Hunk in the wrong place: enter | Comment: c | Apply: m | All: ?");
  const std::vector<std::string> marks = rows_of(looks(state, {80, 16}));
  REQUIRE(marks.size() == 16);
  CHECK(marks[14].empty());
  CHECK(marks[15] == std::string(13, ' ') + "hmmm" + std::string(25, ' ') + "hhhhhmmm" +
                         std::string(9, ' ') + "hmmm" + std::string(7, ' ') + "hmmm" +
                         std::string(5, ' ') + "h");
  CHECK(rows_of(render(state, {60, 16}))[15] ==
        "Looks right: x | Hunk in the wrong place: enter | Comment: …");
}

TEST_CASE("removed lines at the start of a hunk pair with the added lines after them") {
  const std::vector<std::string> rows = side_rows({"-one", "-two", "+uno"});
  CHECK(rows[3] == halves("-one", "+uno"));
  CHECK(rows[4] == halves("-two", ""));
}

TEST_CASE("a missing newline mark stays under its own line") {
  const std::string mark = "\\ No newline at end of file";
  const std::vector<std::string> both = side_rows({"-x = 1", mark, "+x = 2", mark});
  CHECK(both[3] == halves("-x = 1", "+x = 2"));
  CHECK(both[4] == halves(mark, mark));
  const std::vector<std::string> added = side_rows({"-})", mark, "+})"});
  CHECK(added[3] == halves("-})", "+})"));
  CHECK(added[4] == halves(mark, ""));
  const std::vector<std::string> more = side_rows({"-last", mark, "+last", "+more"});
  CHECK(more[3] == halves("-last", "+last"));
  CHECK(more[4] == halves(mark, ""));
  CHECK(more[5] == halves("", "+more"));
  const std::vector<std::string> fewer = side_rows({"-a", "-b", mark, "+c", mark});
  CHECK(fewer[3] == halves("-a", "+c"));
  CHECK(fewer[4] == halves("-b", mark));
  CHECK(fewer[5] == halves(mark, ""));
  CHECK(fewer[6] == halves("", ""));
}

TEST_CASE("a mode change shows both modes, and only when both sides have one") {
  FileDiff file = made_up("run.sh", {});
  file.hunks.clear();
  file.old_mode = "100644";
  file.new_mode = "100755";
  const std::vector<std::string> unified = rows_of(render({{file}, 0, View::full}, {60, 16}));
  REQUIRE(unified.size() == 16);
  CHECK(unified[2] == "│ mode 100644 → 100755" + std::string(37, ' ') + "│");
  CHECK(rows_of(looks({{file}, 0, View::full}, {60, 16}))[2] ==
        "m " + std::string(20, 'm') + std::string(37, ' ') + "m");
  const std::vector<std::string> side = rows_of(render({{file}, 0, View::full}, {120, 16}));
  REQUIRE(side.size() == 16);
  CHECK(side[2] == halves(" mode 100644", " mode 100755"));
  const std::string half = "m " + std::string(11, 'm') + std::string(46, ' ') + "m";
  CHECK(rows_of(looks({{file}, 0, View::full}, {120, 16}))[2] == half + half);
  const std::string empty = "│" + std::string(58, ' ') + "│";
  for (const auto& [old_mode, new_mode] :
       {std::pair{"", "100755"}, std::pair{"100644", ""}, std::pair{"100755", "100755"}}) {
    file.old_mode = old_mode;
    file.new_mode = new_mode;
    CHECK(rows_of(render({{file}, 0, View::full}, {60, 16}))[2] == empty);
  }
}

TEST_CASE("words changed next to a missing newline mark are marked in both views") {
  const std::string mark = "\\ No newline at end of file";
  const State state{{made_up("a.txt", {"-x = 1", mark, "+x = 2", mark})}, 0, View::full};
  const std::vector<std::string> side = rows_of(looks(state, {120, 16}));
  REQUIRE(side.size() == 16);
  CHECK(side[3] == "mrrrrrR" + std::string(52, ' ') + "mmaaaaaA" + std::string(52, ' ') + "m");
  const std::vector<std::string> unified = rows_of(looks(state, {119, 16}));
  REQUIRE(unified.size() == 16);
  CHECK(unified[3] == "mrrrrrR" + std::string(111, ' ') + "m");
  CHECK(unified[5] == "maaaaaA" + std::string(111, ' ') + "m");
}

TEST_CASE("a carriage return ends a word, so an unchanged last word stays unmarked") {
  const State state{{made_up("a.txt", {"-return foo\r", "+return foo bar\r"})}, 0, View::full};
  const std::vector<std::string> rows = rows_of(looks(state, {120, 16}));
  REQUIRE(rows.size() == 16);
  CHECK(rows[3] == "m" + std::string(13, 'r') + std::string(45, ' ') + "mm" + std::string(11, 'a') +
                       "AAAAaa" + std::string(41, ' ') + "m");
}
}
