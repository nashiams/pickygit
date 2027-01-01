#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/group/group.hpp"
#include "core/names/names.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
struct Written {
  Change file;
  std::string before{};
  std::string after{};
};

inline std::vector<std::string> lines_in(const std::string& text) {
  std::vector<std::string> lines;
  for (const auto line : text | std::views::split('\n')) {
    lines.emplace_back(line.begin(), line.end());
  }
  return lines;
}

inline Written rewritten(const std::string& path, const std::string& before,
                         const std::string& after) {
  const std::vector<std::string> old_lines = lines_in(before);
  const std::vector<std::string> new_lines = lines_in(after);
  std::vector<std::string> changed;
  for (const std::string& line : old_lines) {
    if (!std::ranges::contains(new_lines, line)) {
      changed.push_back("-" + line);
    }
  }
  for (const std::string& line : new_lines) {
    if (!std::ranges::contains(old_lines, line)) {
      changed.push_back("+" + line);
    }
  }
  Change file(path);
  if (!changed.empty()) {
    file.hunk(1, 1, changed);
  }
  return Written{.file = file, .before = before, .after = after};
}

inline Written created(const std::string& path, const std::string& text) {
  Written made = rewritten(path, "", text);
  made.file.old_mode("");
  return made;
}

inline Written erased(const std::string& path, const std::string& text) {
  Written gone = rewritten(path, text, "");
  gone.file.new_mode("");
  return gone;
}

inline Written moved(const std::string& from, const std::string& path, const std::string& text) {
  Written same = rewritten(path, text, text);
  same.file.from(from);
  return same;
}

inline Sample sampled(std::size_t files, std::size_t holding, const std::string& word) {
  Sample sample;
  for (const std::size_t at : std::views::iota(std::size_t{}, files)) {
    sample.paths.push_back("sampled/" + std::to_string(at) + ".txt");
    sample.picked.push_back(at);
    sample.texts.push_back(at < holding ? "a " + word + " b" : "nothing");
  }
  return sample;
}

inline std::vector<ChangedFile> files_of(const std::vector<Written>& change) {
  std::vector<ChangedFile> files;
  for (const Written& file : change) {
    files.push_back(file.file);
  }
  return files;
}

inline Links links_in(const std::vector<Written>& change, const Sample& sample) {
  std::vector<Texts> texts;
  for (const Written& file : change) {
    texts.push_back(Texts{.before = file.before, .after = file.after});
  }
  return name_links(files_of(change), texts, sample);
}

inline Shown waits_in(const std::vector<Written>& change, const Sample& sample = {}) {
  const std::vector<ChangedFile> files = files_of(change);
  const plan_detail::Graph all = order_detail::all_of(links_in(change, sample).waits);
  Shown waits;
  for (const std::uint32_t at : plan_detail::indexes(files.size())) {
    for (const std::uint32_t to : all[at]) {
      waits.push_back(files[at].diff.new_path + " > " + files[to].diff.new_path);
    }
  }
  std::ranges::sort(waits);
  return waits;
}

inline Shown beside_in(const std::vector<Written>& change) {
  const std::vector<ChangedFile> files = files_of(change);
  const Links links = links_in(change, {});
  Shown beside;
  for (const std::uint32_t at : plan_detail::indexes(files.size())) {
    if (links.beside[at] != at) {
      beside.push_back(files[at].diff.new_path + " & " + files[links.beside[at]].diff.new_path);
    }
  }
  return beside;
}

inline Plan plan_of(const std::vector<Written>& change) {
  const std::vector<ChangedFile> files = files_of(change);
  return plan(files, changed_words(files, {}), links_in(change, {}));
}
}
