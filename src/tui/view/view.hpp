#pragma once
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "frame/frame.hpp"
namespace pickygit::tui_detail {
constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
struct Pair {
  std::size_t old_line{};
  std::size_t new_line{};
};
struct Item {
  std::string_view sign{};
  Look look{};
  std::vector<Span> spans{};
};
struct Pen {
  Area area{};
  std::size_t row{};
};
std::vector<Pair> pairs(const Hunk& hunk);
Item item(const Hunk& hunk, std::size_t line, std::size_t other);
std::string header(const Hunk& hunk);
void draw(Canvas& canvas, Pen& pen, const Item& shown);
void unified(Canvas& canvas, const Area& area, const FileDiff& file);
void side_by_side(Canvas& canvas, const Area& area, const FileDiff& file);
bool mode_changed(const FileDiff& file);
}
