#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"

namespace pickygit {
struct Chance {
  std::mt19937 random;

  std::uint32_t below(std::size_t limit) {
    return static_cast<std::uint32_t>(random() % static_cast<std::uint32_t>(limit));
  }
  bool one_in(std::size_t count) { return below(count) == 0; }
};

struct ScriptLine {
  char sign{};
  std::string line{};
  bool open{};
};

using Script = std::vector<ScriptLine>;

inline Script random_script(Chance& chance, const std::string& signs) {
  const std::vector<std::string> lines{"", "a", "a\r", "a ", "+a", "-a", " a", "\\ a", "\xff\x01"};
  Script script;
  const std::uint32_t rows = 1 + chance.below(24);
  for (std::uint32_t at = 0; at < rows; ++at) {
    script.push_back(ScriptLine{.sign = signs[chance.below(signs.size())],
                                .line = lines[chance.below(lines.size())]});
  }
  for (const char side : {'-', '+'}) {
    const auto last = std::ranges::find_if(
        script.rbegin(), script.rend(), [side](const ScriptLine& row) { return row.sign != side; });
    if (last != script.rend() && !last->line.empty() &&
        (last->sign != ' ' || last == script.rbegin())) {
      last->open = chance.one_in(2);
    }
  }
  return script;
}

inline std::size_t changes_in(const Script& script) {
  return static_cast<std::size_t>(
      std::ranges::count_if(script, [](const ScriptLine& row) { return row.sign != ' '; }));
}

inline std::string text_of(const Script& script, const std::vector<bool>& in) {
  std::string text;
  bool open = false;
  std::size_t changed = 0;
  for (const ScriptLine& row : script) {
    if (row.sign == ' ' || in[changed++] == (row.sign == '+')) {
      text += row.line + "\n";
      open = row.open;
    }
  }
  return text.substr(0, text.size() - (open ? 1U : 0U));
}

inline std::vector<Hunk> hunks_of(const Script& script, std::size_t context) {
  std::vector<Hunk> hunks;
  std::uint32_t old_line = 1;
  std::uint32_t new_line = 1;
  bool inside = false;
  for (std::size_t at = 0; at < script.size(); ++at) {
    const ScriptLine& row = script[at];
    const std::size_t from = at - std::min(at, context);
    const std::size_t to = std::min(script.size(), at + context + 1);
    const bool shown = std::any_of(script.begin() + static_cast<std::ptrdiff_t>(from),
                                   script.begin() + static_cast<std::ptrdiff_t>(to),
                                   [](const ScriptLine& near) { return near.sign != ' '; });
    if (shown && !inside) {
      hunks.push_back(Hunk{.old_start = old_line - 1, .new_start = new_line - 1});
    }
    inside = shown;
    if (shown) {
      Hunk& hunk = hunks.back();
      hunk.lines.push_back(row.sign + row.line);
      if (row.open) {
        hunk.lines.emplace_back("\\ No newline at end of file");
      }
      hunk.old_start += row.sign != '+' && hunk.old_count == 0 ? 1U : 0U;
      hunk.new_start += row.sign != '-' && hunk.new_count == 0 ? 1U : 0U;
      hunk.old_count += row.sign != '+' ? 1U : 0U;
      hunk.new_count += row.sign != '-' ? 1U : 0U;
    }
    old_line += row.sign != '+' ? 1U : 0U;
    new_line += row.sign != '-' ? 1U : 0U;
  }
  return hunks;
}
}
