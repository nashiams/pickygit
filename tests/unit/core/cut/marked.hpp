#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "changes.hpp"
#include "core/group/group.hpp"
#include "core/names/names.hpp"
#include "core/names/written.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
inline const std::string load = R"( def load(path):
-    opened = path
+    opened = path.strip()

)";
inline const std::string total = R"( def total(items):
-    amount = 1
+    amount = 2
)";

inline Written marked(const std::string& path, const std::string& text) {
  Written made{.file = Change(path)};
  std::vector<std::string> lines;
  std::uint32_t old_line = 1;
  std::uint32_t new_line = 1;
  const auto close = [&] {
    made.file.hunk(old_line, new_line, lines);
    for (const std::string& line : lines) {
      old_line += line[0] == '+' ? 0U : 1U;
      new_line += line[0] == '-' ? 0U : 1U;
    }
    lines.clear();
  };
  std::vector<std::string> given = lines_in(text);
  given.pop_back();
  for (const std::string& line : given) {
    if (line == "@") {
      close();
      continue;
    }
    lines.push_back(line.empty() ? " " : line);
    const std::string kept = lines.back().substr(1) + "\n";
    made.before += lines.back()[0] == '+' ? "" : kept;
    made.after += lines.back()[0] == '-' ? "" : kept;
  }
  close();
  return made;
}

inline std::vector<Change> changes_of(const std::vector<Written>& change) {
  std::vector<Change> changes;
  for (const Written& file : change) {
    changes.push_back(file.file);
  }
  return changes;
}

inline Plan cut_of(const std::vector<Written>& change, const Plan& whole, const Sample& sample,
                   const Links& links) {
  const std::vector<ChangedFile> files = files_of(change);
  std::vector<Texts> texts;
  for (const Written& file : change) {
    texts.push_back(Texts{.before = file.before, .after = file.after});
  }
  return cut(files, texts, changed_words(files, sample.texts), links, whole);
}

inline Plan cut_of(const std::vector<Written>& change, const Plan& whole,
                   const Sample& sample = {}) {
  return cut_of(change, whole, sample, links_of(changes_of(change)));
}

inline Shown shown_in(const std::vector<Written>& change, const Plan& planned) {
  const std::vector<ChangedFile> files = files_of(change);
  const std::vector<Slot> slots = slots_of(files);
  Shown shown(planned.commits.size());
  for (const auto& [spot, pieces] : pieces_of(planned)) {
    for (const Piece& piece : pieces) {
      std::string& line = shown.at(spot.commit);
      line += (line.empty() ? "" : " ") + id_of(files, slots, piece);
    }
  }
  return shown;
}

inline Shown cuts_in(const std::vector<Written>& change,
                     const std::vector<std::uint32_t>& commit_of = {}, const Sample& sample = {}) {
  std::vector<std::uint32_t> commits;
  for (const Slot& slot : slots_of(files_of(change))) {
    commits.push_back(commit_of.empty() ? 0 : commit_of[slot.file]);
  }
  return shown_in(change, cut_of(change, placed(commits), sample));
}
}
