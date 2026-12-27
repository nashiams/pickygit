#include <string>
#include <string_view>

#include "core/base.hpp"
#include "core/diff/diff.hpp"

namespace pickygit::diff_detail {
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

void join_type_change(FileDiff& deleted, const FileDiff& added) {
  deleted.new_mode = added.new_mode;
  deleted.new_id = added.new_id;
  deleted.binary = deleted.binary || added.binary;
  deleted.hunks.insert(deleted.hunks.end(), added.hunks.begin(), added.hunks.end());
}
}
