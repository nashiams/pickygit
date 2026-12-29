#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "tui/tui.hpp"
namespace pickygit::tui_detail {
struct Offer {
  std::string_view words{};
  std::string_view key{};
};
inline constexpr std::size_t learned = 2;
bool works(std::string_view key, Panel focus);
std::vector<Offer> offers(const State& state);
Menu menu_of(std::string_view title, const std::vector<std::string>& labels, std::string_view key);
bool pick(Turn& turn, std::string_view key);
void change(Turn& turn, std::string_view key);
void answer(Turn& turn, const Prompt& prompt);
void move_to(Turn& turn, std::size_t place);
}
