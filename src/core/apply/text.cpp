#include <algorithm>
#include <cstddef>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/apply/text.hpp"
#include "core/diff/diff.hpp"

namespace pickygit {
namespace {
std::size_t size_of_lines(std::string_view text, std::size_t count) {
  std::size_t size = 0;
  for ([[maybe_unused]] const std::size_t line :
       std::views::iota(std::size_t{}, std::min(count, text.size()))) {
    const std::size_t end = text.find('\n', size);
    size = end == std::string_view::npos ? text.size() : end + 1;
  }
  return size;
}

void add(std::string& text, std::string_view lines) {
  if (!text.empty() && !text.ends_with('\n') && !lines.empty()) {
    text += '\n';
  }
  text += lines;
}
}

std::string text_with(std::string_view old_text, std::span<const Hunk> hunks,
                      const std::vector<bool>& in) {
  std::string text;
  std::size_t next_line = 1;
  std::size_t changed = 0;
  for (const Hunk& hunk : hunks) {
    const std::size_t first = std::size_t{hunk.old_start} + (hunk.old_count == 0 ? 1U : 0U);
    const std::size_t before = size_of_lines(old_text, first - next_line);
    add(text, old_text.substr(0, before));
    old_text.remove_prefix(before);
    old_text.remove_prefix(size_of_lines(old_text, hunk.old_count));
    next_line = first + hunk.old_count;
    std::size_t bare = text.size();
    for (const std::string& line : hunk.lines) {
      if (line.starts_with('\\')) {
        text.resize(bare);
        continue;
      }
      const bool context = line.starts_with(' ');
      const bool kept = context || in[changed] == line.starts_with('+');
      changed += context ? 0U : 1U;
      if (kept) {
        add(text, line.substr(1) + '\n');
      }
      bare = text.size() - (kept ? 1U : 0U);
    }
  }
  add(text, old_text);
  return text;
}
}
