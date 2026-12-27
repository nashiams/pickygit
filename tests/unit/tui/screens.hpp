#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "tui/tui.hpp"
namespace pickygit {
bool approved(std::string_view screen, const State& state);
FileDiff made_up(const std::string& path, const std::vector<std::string>& lines);
std::string utf8(std::uint32_t code);
std::vector<std::string> rows_of(std::string_view text);
}
