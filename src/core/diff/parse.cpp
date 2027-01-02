#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"

namespace pickygit {
namespace {
bool consume(std::string_view& text, std::string_view prefix) {
  if (!text.starts_with(prefix)) {
    return false;
  }
  text.remove_prefix(prefix.size());
  return true;
}

std::optional<char> octal_byte(std::string_view digits) {
  if (digits.size() != 3) {
    return std::nullopt;
  }
  int value = 0;
  for (const char digit : digits) {
    if (digit < '0' || digit > '7') {
      return std::nullopt;
    }
    value = value * 8 + (digit - '0');
  }
  if (value > 255) {
    return std::nullopt;
  }
  return static_cast<char>(value);
}

std::optional<std::string> unquote(std::string_view text) {
  constexpr std::string_view letters = "abtnvfr\"\\";
  constexpr std::string_view bytes = "\a\b\t\n\v\f\r\"\\";
  text.remove_prefix(1);
  if (!text.ends_with('"')) {
    return std::nullopt;
  }
  text.remove_suffix(1);
  std::string path;
  std::size_t skip = 0;
  for (std::size_t at = 0; at < text.size(); ++at) {
    if (skip > 0) {
      --skip;
    } else if (text[at] != '\\') {
      path += text[at];
    } else {
      const std::string_view rest = text.substr(at + 1);
      const std::size_t letter = rest.empty() ? std::string_view::npos : letters.find(rest.front());
      const std::optional<char> byte =
          letter == std::string_view::npos ? octal_byte(rest.substr(0, 3)) : bytes[letter];
      if (!byte) {
        return std::nullopt;
      }
      path += *byte;
      skip = letter == std::string_view::npos ? 3 : 1;
    }
  }
  return path;
}

bool read_path(std::string& into, std::string_view text, std::string_view prefix) {
  const std::optional<std::string> path =
      text.starts_with('"') ? unquote(text) : std::optional<std::string>(text);
  if (!path || !path->starts_with(prefix) || path->size() == prefix.size()) {
    return false;
  }
  into = path->substr(prefix.size());
  return true;
}

bool read_mode(std::string& into, std::string_view mode) {
  constexpr std::array<std::string_view, 4> modes{"100644", "100755", "120000", "160000"};
  if (std::ranges::find(modes, mode) == modes.end()) {
    return false;
  }
  into = mode;
  return true;
}

bool read_label(std::string& into, std::string_view label, std::string_view prefix) {
  if (label.ends_with('\t')) {
    label.remove_suffix(1);
  }
  return label == "/dev/null" || read_path(into, label, prefix);
}

void read_names(FileDiff& file, std::string_view names) {
  const std::size_t half = names.size() / 2;
  std::string old_path;
  std::string new_path;
  if (names.substr(half).starts_with(' ') && read_path(old_path, names.substr(0, half), "a/") &&
      read_path(new_path, names.substr(half + 1), "b/") && old_path == new_path) {
    file.old_path = std::move(old_path);
    file.new_path = std::move(new_path);
  }
}

bool is_id(std::string_view id) {
  return (id.size() == 40 || id.size() == 64) &&
         id.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

bool read_index(FileDiff& file, std::string_view text) {
  const std::size_t dots = text.find("..");
  if (dots == std::string_view::npos) {
    return false;
  }
  const std::string_view rest = text.substr(dots + 2);
  const std::size_t space = rest.find(' ');
  if (!is_id(text.substr(0, dots)) || !is_id(rest.substr(0, space))) {
    return false;
  }
  if (space != std::string_view::npos) {
    if (!read_mode(file.old_mode, rest.substr(space + 1))) {
      return false;
    }
    file.new_mode = file.old_mode;
  }
  file.old_id = text.substr(0, dots);
  file.new_id = rest.substr(0, space);
  return true;
}

bool read_header(FileDiff& file, std::string_view line) {
  if (consume(line, "new file mode ")) {
    return read_mode(file.new_mode, line);
  }
  if (consume(line, "deleted file mode ")) {
    return read_mode(file.old_mode, line);
  }
  if (consume(line, "index ")) {
    return read_index(file, line);
  }
  if (consume(line, "old mode ")) {
    return read_mode(file.old_mode, line);
  }
  if (consume(line, "new mode ")) {
    return read_mode(file.new_mode, line);
  }
  if (consume(line, "rename from ")) {
    return read_path(file.old_path, line, "");
  }
  if (consume(line, "rename to ")) {
    return read_path(file.new_path, line, "");
  }
  return consume(line, "similarity index ") && line.ends_with('%') &&
         to_number(line.substr(0, line.size() - 1)).has_value();
}

bool read_range(std::uint32_t& start, std::uint32_t& count, std::string_view text) {
  const std::size_t comma = text.find(',');
  const std::optional<std::uint32_t> first = to_number(text.substr(0, comma));
  const std::optional<std::uint32_t> size = comma == std::string_view::npos
                                                ? std::optional<std::uint32_t>(1)
                                                : to_number(text.substr(comma + 1));
  start = first.value_or(start);
  count = size.value_or(count);
  return first.has_value() && size.has_value();
}

std::optional<Hunk> read_hunk_header(std::string_view line) {
  if (!consume(line, "@@ -")) {
    return std::nullopt;
  }
  const std::size_t end = line.find(" @@");
  const std::string_view ranges = line.substr(0, end);
  const std::size_t plus = ranges.find(" +");
  if (end == std::string_view::npos || plus == std::string_view::npos) {
    return std::nullopt;
  }
  Hunk hunk{};
  if (!read_range(hunk.old_start, hunk.old_count, ranges.substr(0, plus)) ||
      !read_range(hunk.new_start, hunk.new_count, ranges.substr(plus + 2))) {
    return std::nullopt;
  }
  return hunk;
}

bool counts_match(const Hunk& hunk) {
  std::size_t old_lines = 0;
  std::size_t new_lines = 0;
  for (const std::string& line : hunk.lines) {
    old_lines += line.starts_with(' ') || line.starts_with('-') ? 1U : 0U;
    new_lines += line.starts_with(' ') || line.starts_with('+') ? 1U : 0U;
  }
  return old_lines == hunk.old_count && new_lines == hunk.new_count;
}

bool read_hunks(std::vector<Hunk>& hunks, std::span<const std::string> lines) {
  constexpr std::string_view kinds = " +-\\";
  for (const std::string& line : lines) {
    std::optional<Hunk> hunk = read_hunk_header(line);
    if (hunk) {
      hunks.push_back(std::move(*hunk));
    } else if (hunks.empty() || line.find_first_of(kinds) != 0) {
      return false;
    } else {
      hunks.back().lines.push_back(line);
    }
  }
  return !hunks.empty() &&
         std::ranges::all_of(hunks, [](const Hunk& hunk) { return counts_match(hunk); });
}

bool read_body(FileDiff& file, std::span<const std::string> body) {
  const std::string_view first = body.front();
  const std::span<const std::string> rest = body.subspan(1);
  if (first.starts_with("Binary files ")) {
    file.binary = true;
    return rest.empty() && first.ends_with(" differ");
  }
  std::string_view plus = rest.empty() ? std::string_view{} : rest.front();
  return consume(plus, "+++ ") && read_label(file.old_path, first.substr(4), "a/") &&
         read_label(file.new_path, plus, "b/") && read_hunks(file.hunks, rest.subspan(1));
}

std::optional<FileDiff> read_file(std::span<const std::string> lines) {
  FileDiff file;
  read_names(file, std::string_view(lines.front()).substr(11));
  std::size_t header = 1;
  for (const std::string& line : lines.subspan(1)) {
    if (line.starts_with("--- ") || line.starts_with("Binary files ")) {
      break;
    }
    if (!read_header(file, line)) {
      return std::nullopt;
    }
    ++header;
  }
  const std::span<const std::string> body = lines.subspan(header);
  if (header == 1 || !(body.empty() || read_body(file, body)) || file.old_path.empty() ||
      file.new_path.empty()) {
    return std::nullopt;
  }
  return file;
}

void join_type_change(FileDiff& deleted, const FileDiff& added) {
  deleted.new_mode = added.new_mode;
  deleted.new_id = added.new_id;
  deleted.binary = deleted.binary || added.binary;
  deleted.hunks.insert(deleted.hunks.end(), added.hunks.begin(), added.hunks.end());
}
}

std::optional<std::vector<FileDiff>> parse_diff(std::string_view text) {
  if (text.empty()) {
    return std::vector<FileDiff>{};
  }
  if (!text.ends_with('\n')) {
    return std::nullopt;
  }
  text.remove_suffix(1);
  std::vector<std::string> lines;
  for (const auto piece : std::views::split(text, '\n')) {
    lines.emplace_back(piece.begin(), piece.end());
  }
  if (lines.empty() || !lines.front().starts_with("diff --git ")) {
    return std::nullopt;
  }
  const auto same_file = [](const std::string&, const std::string& next) {
    return !next.starts_with("diff --git ");
  };
  std::vector<FileDiff> files;
  for (const auto chunk : lines | std::views::chunk_by(same_file)) {
    std::optional<FileDiff> file = read_file(chunk);
    if (!file) {
      return std::nullopt;
    }
    if (!files.empty() && files.back().new_path == file->new_path) {
      join_type_change(files.back(), *file);
    } else {
      files.push_back(std::move(*file));
    }
  }
  return files;
}

bool is_link(std::string_view mode) { return mode == "120000" || mode == "160000"; }
}
