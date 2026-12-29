#include <algorithm>
#include <array>
#include <ftxui/component/event.hpp>
#include <string>
#include <string_view>
#include <utility>

#include "core/diff/utf8.hpp"
#include "terminal/terminal.hpp"
namespace pickygit::tui_detail {
namespace {
using Named = std::pair<std::string_view, std::string_view>;
constexpr std::array named{
    Named{"\r", "enter"},    Named{"\n", "ctrl+j"},      Named{"\x1B", "esc"},
    Named{"\t", "tab"},      Named{"\x7F", "backspace"}, Named{" ", "space"},
    Named{"\x1B[A", "up"},   Named{"\x1B[B", "down"},    Named{"\x3", "ctrl+c"},
    Named{"\xB", "ctrl+k"},  Named{"\x10", "ctrl+p"},    Named{"\x13", "ctrl+s"},
    Named{"\x17", "ctrl+w"},
};
}

std::string key_name(const ftxui::Event& event) {
  const std::string& key = event.input();
  const auto found = std::ranges::find(named, std::string_view(key), &Named::first);
  if (found != named.end()) {
    return std::string(found->second);
  }
  return event.is_character() && escape_non_utf8(key) == key ? key : std::string();
}
}
