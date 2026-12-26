#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <string_view>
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
        std::string(24, ' ') + "╭─Patch" + repeated("─", 28) + "╮");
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
  const std::string line = "+" + std::string(57, 'a') + "e" + utf8(0x301) + std::string(624, 'b') +
                           utf8(0x202E) + utf8(0x301);
  const State state{{made_up("a.txt", {line})}, 0, View::full};
  const std::vector<std::string> rows = rows_of(render(state, {60, 16}));
  REQUIRE(rows.size() == 16);
  CHECK(rows[3] == "│+" + std::string(57, 'a') + "│");
  CHECK(rows[4] == "│ e" + utf8(0x301) + std::string(56, 'b') + "│");
  CHECK(rows[14] == "│ " + std::string(55, 'b') + "<2│");
}

TEST_CASE("removed lines at the start of a hunk pair with the added lines after them") {
  const State state{{made_up("a.txt", {"-one", "-two", "+uno"})}, 0, View::full};
  const std::vector<std::string> rows = rows_of(render(state, {120, 16}));
  REQUIRE(rows.size() == 16);
  CHECK(rows[3] == "│-one" + std::string(54, ' ') + "││+uno" + std::string(54, ' ') + "│");
  CHECK(rows[4] == "│-two" + std::string(54, ' ') + "││" + std::string(58, ' ') + "│");
}
}
