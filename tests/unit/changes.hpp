#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "core/names/names.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/plan/test_files.hpp"
#include "core/title/opening.hpp"

namespace pickygit {
inline std::string times(const std::string& unit, int count) {
  std::string text;
  for (int at = 0; at < count; ++at) {
    text += unit;
  }
  return text;
}

inline std::optional<FileDiff> one_file(std::string_view text) {
  const auto files = parse_diff(text);
  if (!files || files->size() != 1) {
    return std::nullopt;
  }
  return files->front();
}

inline Hunk hunk(std::uint32_t old_start, std::uint32_t old_count, std::uint32_t new_start,
                 std::uint32_t new_count, const std::vector<std::string>& lines) {
  return Hunk{.old_start = old_start,
              .old_count = old_count,
              .new_start = new_start,
              .new_count = new_count,
              .lines = lines};
}

class Change {
 public:
  explicit Change(const std::string& path)
      : file_{
            .diff =
                FileDiff{
                    .old_path = path, .new_path = path, .old_mode = "100644", .new_mode = "100644"},
            .code = true,
            .test = names_test(path, {"test", "tests", "spec"})} {}

  Change& from(const std::string& path) {
    file_.diff.old_path = path;
    return *this;
  }

  Change& old_mode(const std::string& mode) {
    file_.diff.old_mode = mode;
    return *this;
  }

  Change& new_mode(const std::string& mode) {
    file_.diff.new_mode = mode;
    return *this;
  }

  Change& code(bool on) {
    file_.code = on;
    return *this;
  }

  Change& binary(bool on) {
    file_.binary = on;
    return *this;
  }

  Change& link(bool on) {
    file_.link = on;
    return *this;
  }

  Change& whole(bool on) {
    file_.whole = on;
    return *this;
  }

  Change& hunk(std::uint32_t old_start, std::uint32_t new_start,
               const std::vector<std::string>& lines = {}) {
    const auto count = [&lines](char sign) {
      return static_cast<std::uint32_t>(std::ranges::count_if(
          lines, [sign](const std::string& line) { return line[0] == ' ' || line[0] == sign; }));
    };
    file_.diff.hunks.push_back(Hunk{.old_start = old_start,
                                    .old_count = count('-'),
                                    .new_start = new_start,
                                    .new_count = count('+'),
                                    .lines = lines});
    return *this;
  }

  Change& uses(const std::vector<std::string>& paths, std::uint32_t step = 0) {
    for (const std::string& path : paths) {
      uses_.emplace_back(step, path);
    }
    return *this;
  }

  Change& used(const std::vector<std::string>& paths) {
    std::ranges::copy(paths, std::back_inserter(used_));
    return *this;
  }

  Change& beside(const std::string& path) {
    beside_ = path;
    return *this;
  }

  Change& named() {
    file_.name = name_without(file_.diff.new_path, {"test", "tests", "spec"});
    return *this;
  }

  Change& over(std::string_view old_text, const std::vector<std::string>& sampled = {}) {
    const Sample sample{.paths = {}, .picked = {}, .texts = sampled};
    const std::array texts{Texts{.before = std::string(old_text), .after = {}}};
    file_.names = with_names({file_}, texts, sample).front().names;
    return *this;
  }

  Change& bytes(std::uint64_t count) {
    file_.new_bytes = count;
    return *this;
  }

  operator ChangedFile() const { return file_; }

  void tie(Links& links, const std::map<std::string, std::uint32_t>& present,
           const std::map<std::string, std::uint32_t>& gone, std::uint32_t at) const {
    for (const auto& [step, path] : uses_) {
      if (present.contains(path)) {
        links.waits[step][at].push_back(present.at(path));
      }
    }
    for (const std::string& path : used_) {
      if (gone.contains(path)) {
        links.waits[0][gone.at(path)].push_back(at);
      }
    }
    links.beside[at] = beside_ ? present.at(*beside_) : at;
  }

 private:
  ChangedFile file_;
  std::vector<std::pair<std::uint32_t, std::string>> uses_;
  std::vector<std::string> used_;
  std::optional<std::string> beside_;
};

inline Change added(const std::string& path) { return Change(path).old_mode(""); }

inline Change deleted(const std::string& path) { return Change(path).new_mode(""); }

inline Change config(const std::string& path) { return Change(path).code(false); }

inline Change asset(const std::string& path) { return Change(path).code(false).binary(true); }

inline std::vector<ChangedFile> files_of(const std::vector<Change>& changes) {
  return {changes.begin(), changes.end()};
}

inline Links links_of(const std::vector<Change>& changes) {
  std::map<std::string, std::uint32_t> present;
  std::map<std::string, std::uint32_t> gone;
  const std::vector<ChangedFile> files = files_of(changes);
  for (const std::uint32_t at : plan_detail::indexes(files.size())) {
    (plan_detail::deleted(files[at].diff) ? gone : present).emplace(files[at].diff.new_path, at);
  }
  Links links{.waits = std::vector<plan_detail::Graph>(3, plan_detail::Graph(files.size())),
              .beside = std::vector<std::uint32_t>(files.size())};
  for (const std::uint32_t at : plan_detail::indexes(files.size())) {
    changes[at].tie(links, present, gone, at);
  }
  return links;
}

inline Plan plan(const std::vector<Change>& changes, std::span<const std::string> sample = {}) {
  const std::vector<ChangedFile> files = files_of(changes);
  return plan(files, changed_words(files, sample), links_of(changes));
}

inline Links no_links(std::span<const ChangedFile> files) {
  return Links{.waits = {plan_detail::Graph(files.size())}};
}

inline Plan plan(std::span<const ChangedFile> files, std::span<const std::string> sample = {}) {
  return plan(files, changed_words(files, sample), no_links(files));
}

using Shown = std::vector<std::string>;

inline Shown shown(std::span<const ChangedFile> files, const Plan& planned) {
  Shown commits;
  for (const bool assets : mechanical(files, planned)) {
    commits.emplace_back(assets ? "mechanical:" : "");
  }
  const std::vector<Slot> slots = slots_of(files);
  for (const auto& [spot, pieces] : pieces_of(planned)) {
    std::vector<std::string> paths;
    for (const std::uint32_t at : files_in(slots, pieces)) {
      paths.push_back(files[at].diff.new_path);
    }
    std::ranges::sort(paths);
    for (const std::string& path : paths) {
      std::string& line = commits.at(spot.commit);
      line += (line.empty() ? "" : " ") + path;
    }
  }
  return commits;
}

inline Shown shown(std::span<const ChangedFile> files) { return shown(files, plan(files)); }

inline Shown shown(const std::vector<Change>& changes) {
  return shown(files_of(changes), plan(changes));
}

inline Plan placed(const std::vector<std::uint32_t>& commit_of_slot) {
  Plan planned;
  for (const std::uint32_t commit : commit_of_slot) {
    planned.commits.resize(std::max(planned.commits.size(), std::size_t{commit} + 1));
    planned.spots.push_back({Spot{.held = Held::commit, .commit = commit}});
  }
  return planned;
}

inline Problems problems_of(const std::vector<Change>& changes, const Plan& planned) {
  const std::vector<ChangedFile> files = files_of(changes);
  return problems(files, slots_of(files), planned, links_of(changes));
}
}
