#pragma once
#include <cstddef>
#include <string>

#include "frame/frame.hpp"
#include "tui/tui.hpp"
namespace pickygit::tui_detail {
std::size_t first_shown(std::size_t at, std::size_t count, std::size_t height);
void patch(Canvas& canvas, const Area& area, const State& state, bool beside);
std::string position(std::size_t at, std::size_t count);
void status(Canvas& canvas, const Area& area, const State& state);
void plan_list(Canvas& canvas, const Area& area, const State& state);
void file_tree(Canvas& canvas, const Area& area, const State& state);
void real_log(Canvas& canvas, const Area& area, const State& state);
Canvas drawn(const State& state, Size size);
}
