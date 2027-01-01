#pragma once
#include <cstddef>
#include <string_view>
#include <vector>

#include "tui/tui.hpp"
namespace pickygit::tui_detail {
inline constexpr std::size_t learned = 2;
std::size_t moved(std::size_t at, std::size_t count, bool on);
bool works(std::string_view key, Panel focus);
std::vector<Choice> offers(const State& state);
bool pick(Turn& turn, std::string_view key);
void change(Turn& turn, std::string_view key);
ApplyPopup apply_popup(const State& state);
Menu apply_list(const State& state, const ApplyPopup& now);
void decide(Turn& turn, ApplyPopup popup, std::string_view key);
void answer(Turn& turn, const Prompt& prompt);
void move_to(Turn& turn, std::size_t place);
}
