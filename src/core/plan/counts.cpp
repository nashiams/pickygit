#include <algorithm>
#include <cstdint>
#include <span>
#include <string>

#include "core/diff/diff.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
namespace {
std::uint64_t lines_of(const ChangedFile& file) {
  std::uint64_t lines{};
  if (!file.binary) {
    for (const Hunk& hunk : file.diff.hunks) {
      lines +=
          static_cast<std::uint64_t>(std::ranges::count_if(hunk.lines, [](const std::string& line) {
            return line.starts_with('+') || line.starts_with('-');
          }));
    }
  }
  return lines;
}
}

Counts count(std::span<const ChangedFile> files, const Plan& planned) {
  Counts counts;
  for (const Commit& commit : planned.commits) {
    Count& counted = counts.commits.emplace_back(Count{.files = commit.files.size(), .lines = {}});
    for (const std::uint32_t at : commit.files) {
      counted.lines += lines_of(files[at]);
    }
    counts.total.files += counted.files;
    counts.total.lines += counted.lines;
  }
  for (const ChangedFile& file : files) {
    if (file.binary) {
      ++counts.binary_files;
      if (!plan_detail::deleted(file.diff)) {
        counts.binary_bytes += file.new_bytes;
      }
    }
  }
  return counts;
}
}
