#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "core/imports/imports.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "lang/lang.hpp"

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

inline Candidate full(const std::string& text) {
  return Candidate{.match = Match::path, .text = text};
}

inline Candidate tail(const std::string& text) {
  return Candidate{.match = Match::suffix, .text = text};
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
            .language = languages().language_of(path),
            .old_language = languages().language_of(path)} {}

  Change& from(const std::string& path) {
    file_.diff.old_path = path;
    file_.old_language = languages().language_of(path);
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

  Change& uses(const std::vector<std::string>& paths) {
    for (const std::string& path : paths) {
      file_.imports.push_back({Candidate{.match = Match::path, .text = path}});
    }
    return *this;
  }

  Change& tails(const std::vector<std::string>& suffixes) {
    Import import;
    for (const std::string& suffix : suffixes) {
      import.push_back(Candidate{.match = Match::suffix, .text = suffix});
    }
    file_.imports.push_back(import);
    return *this;
  }

  Change& used(const std::vector<std::string>& paths) {
    for (const std::string& path : paths) {
      file_.old_imports.push_back({Candidate{.match = Match::path, .text = path}});
    }
    return *this;
  }

  Change& used_tails(const std::vector<std::string>& suffixes) {
    Import import;
    for (const std::string& suffix : suffixes) {
      import.push_back(Candidate{.match = Match::suffix, .text = suffix});
    }
    file_.old_imports.push_back(import);
    return *this;
  }

  Change& bytes(std::uint64_t count) {
    file_.new_bytes = count;
    return *this;
  }

  operator ChangedFile() const { return file_; }

 private:
  ChangedFile file_;
};

inline Change added(const std::string& path) { return Change(path).old_mode(""); }

inline Change deleted(const std::string& path) { return Change(path).new_mode(""); }

inline Change config(const std::string& path) { return Change(path).code(false); }

inline Change asset(const std::string& path) { return Change(path).code(false).binary(true); }

inline Plan plan(std::span<const ChangedFile> files, std::span<const std::string> sample = {}) {
  return plan(files, changed_words(files, sample), links_of(files));
}

using Shown = std::vector<std::string>;

inline Shown shown(const std::vector<ChangedFile>& files, const Plan& planned) {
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

inline Shown shown(const std::vector<ChangedFile>& files) { return shown(files, plan(files)); }

inline Plan placed(const std::vector<std::uint32_t>& commit_of_slot) {
  Plan planned;
  for (const std::uint32_t commit : commit_of_slot) {
    planned.commits.resize(std::max(planned.commits.size(), std::size_t{commit} + 1));
    planned.spots.push_back({Spot{.held = Held::commit, .commit = commit}});
  }
  return planned;
}

inline Problems problems_of(const std::vector<ChangedFile>& files, const Plan& planned) {
  return problems(files, slots_of(files), planned, links_of(files));
}

inline std::vector<std::string> matched(std::vector<std::string> changed,
                                        const std::string& importer, const std::string& text) {
  changed.push_back(importer);
  std::vector<bool> packaged;
  for (const std::string& path : changed) {
    packaged.push_back(languages().language_of(path).transform([](const Language& language) {
      return language.modules;
    }) == Modules::folder);
  }
  const PathIndex index = index_paths(changed, packaged);
  std::set<std::uint32_t> found;
  for (const Import& import :
       candidates(languages().language_of(importer).value_or(Language{}), importer, text)) {
    for (const std::span<const PathKey> range : ranges_of(index, import)) {
      for (const PathKey& key : range) {
        found.insert(key.path);
      }
    }
  }
  std::vector<std::string> names;
  for (const std::uint32_t at : found) {
    names.push_back(changed[at]);
  }
  return names;
}
}
