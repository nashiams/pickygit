#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "core/diff/diff.hpp"

namespace pickygit::diff_detail {
namespace {
bool is_block_header(std::string_view line) {
  return (consume(line, "literal ") || consume(line, "delta ")) && to_number(line).has_value();
}

std::size_t data_bytes(char tag) {
  constexpr std::string_view tags = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  const std::size_t at = tags.find(tag);
  return at == std::string_view::npos ? 0 : at + 1;
}

bool is_data_line(std::string_view line) {
  const std::size_t bytes = data_bytes(line.front());
  return bytes > 0 && line.size() == 1 + (bytes + 3) / 4 * 5;
}
}

bool read_extended(FileDiff& file, std::string_view line) {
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

bool read_binary(std::span<const std::string> lines) {
  bool open = false;
  std::size_t blocks = 0;
  for (const std::string& line : lines) {
    if (!open) {
      if (!is_block_header(line)) {
        return false;
      }
      open = true;
      ++blocks;
    } else if (line.empty()) {
      open = false;
    } else if (!is_data_line(line)) {
      return false;
    }
  }
  return !open && blocks == 2;
}

void join_type_change(FileDiff& deleted, const FileDiff& added) {
  deleted.new_mode = added.new_mode;
  deleted.new_id = added.new_id;
  deleted.binary = deleted.binary || added.binary;
  deleted.hunks.insert(deleted.hunks.end(), added.hunks.begin(), added.hunks.end());
}
}
