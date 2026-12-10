#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
class Change {
 public:
  explicit Change(const std::string& path)
      : file_{.old_path = path, .new_path = path, .old_mode = "100644", .new_mode = "100644"} {}

  Change& from(const std::string& path) {
    file_.old_path = path;
    return *this;
  }

  Change& old_mode(const std::string& mode) {
    file_.old_mode = mode;
    return *this;
  }

  Change& new_mode(const std::string& mode) {
    file_.new_mode = mode;
    return *this;
  }

  Change& hunk(std::uint32_t old_start, std::uint32_t new_start) {
    file_.hunks.push_back(Hunk{.old_start = old_start, .new_start = new_start});
    return *this;
  }

  operator FileDiff() const { return file_; }

 private:
  FileDiff file_;
};

using Shown = std::vector<std::string>;

inline Shown shown(const std::vector<FileDiff>& files) {
  Shown commits;
  for (const Commit& commit : plan(files).commits) {
    std::string& line = commits.emplace_back();
    for (const std::uint32_t at : commit.files) {
      line += (line.empty() ? "" : " ") + (at < files.size() ? files[at].new_path : "?");
    }
  }
  return commits;
}
}
