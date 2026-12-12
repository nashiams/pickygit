#pragma once
#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/imports/imports.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
class Change {
 public:
  explicit Change(const std::string& path)
      : file_{
            .diff =
                FileDiff{
                    .old_path = path, .new_path = path, .old_mode = "100644", .new_mode = "100644"},
            .code = true} {}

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

  Change& hunk(std::uint32_t old_start, std::uint32_t new_start,
               const std::vector<std::string>& lines = {}) {
    file_.diff.hunks.push_back(
        Hunk{.old_start = old_start, .new_start = new_start, .lines = lines});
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

  Change& bytes(std::uint64_t count) {
    file_.new_bytes = count;
    return *this;
  }

  operator ChangedFile() const { return file_; }

 private:
  ChangedFile file_;
};

using Shown = std::vector<std::string>;

inline Shown shown(const std::vector<ChangedFile>& files, const Plan& planned) {
  Shown commits;
  for (const Commit& commit : planned.commits) {
    std::string& line = commits.emplace_back(commit.mechanical ? "mechanical:" : "");
    for (const std::uint32_t at : commit.files) {
      line += (line.empty() ? "" : " ") + (at < files.size() ? files[at].diff.new_path : "?");
    }
  }
  return commits;
}

inline Shown shown(const std::vector<ChangedFile>& files) { return shown(files, plan(files)); }

inline std::vector<std::string> matched(Language language, std::vector<std::string> changed,
                                        const std::string& importer, const std::string& text) {
  changed.push_back(importer);
  const PathIndex index = index_paths(changed);
  std::set<std::uint32_t> found;
  for (const Import& import : candidates(language, importer, text)) {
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
