#pragma once
#include <cstddef>
#include <string_view>
#include <vector>

#include "tui/tui.hpp"
namespace pickygit::tui_detail {
inline constexpr std::size_t learned = 2;
bool works(std::string_view key, Panel focus);
std::vector<Choice> offers(const State& state);
bool pick(Turn& turn, std::string_view key);
void change(Turn& turn, std::string_view key);
void answer(Turn& turn, const Prompt& prompt);
void move_to(Turn& turn, std::size_t place);
}
