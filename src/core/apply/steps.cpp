#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/apply/steps.hpp"
#include "core/apply/text.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/trees.hpp"

namespace pickygit {
using plan_detail::indexes;

namespace {
using LineSteps = std::vector<std::uint32_t>;
using PathSteps = std::map<std::string, std::uint32_t>;

std::vector<LineSteps> line_steps(std::span<const Slot> slots, const Plan& planned) {
  const auto after_commits = static_cast<std::uint32_t>(planned.commits.size());
  std::vector<LineSteps> files;
  for (const std::uint32_t at : indexes(slots.size())) {
    const std::vector<Spot>& spots = planned.spots[at];
    files.resize(std::size_t{slots[at].file} + 1);
    LineSteps& steps = files.back();
    const std::size_t end = steps.size() + std::max(slots[at].signs.size(), spots.size());
    for (const Spot& spot : spots) {
      steps.push_back(spot.held == Held::commit ? spot.commit : after_commits);
    }
    steps.resize(end, std::uint32_t{steps.back()});
  }
  return files;
}

PathSteps removals(std::span<const ChangedFile> files, std::span<const LineSteps> steps) {
  PathSteps left;
  PathSteps brought;
  for (const std::uint32_t file : indexes(files.size())) {
    const FileDiff& diff = files[file].diff;
    const auto [first, last] = std::ranges::minmax(steps[file]);
    const bool gone = plan_detail::deleted(diff);
    if (gone || diff.old_path != diff.new_path) {
      left.emplace(diff.old_path, gone ? last : first);
    }
    if (plan_detail::brings_path(diff)) {
      brought.emplace(diff.new_path, first);
    }
  }
  for (auto& [path, step] : left) {
    for (const auto& [within, first] : plan_detail::inside(brought, path)) {
      step = std::min(step, first);
    }
  }
  for (const auto& [path, first] : brought) {
    for (auto& [within, step] : plan_detail::inside(left, path)) {
      step = std::min(step, first);
    }
  }
  return left;
}

std::string text_after(std::uint32_t step, const FileDiff& diff,
                       std::span<const std::uint32_t> steps, std::string_view old_text) {
  std::vector<bool> in;
  for (const std::uint32_t each : steps) {
    in.push_back(each <= step);
  }
  return text_with(old_text, diff.hunks, in);
}
}

std::vector<std::uint32_t> split_files(std::span<const Slot> slots, const Plan& planned) {
  const std::vector<LineSteps> steps = line_steps(slots, planned);
  std::vector<std::uint32_t> split;
  for (const std::uint32_t file : indexes(steps.size())) {
    const auto [first, last] = std::ranges::minmax(steps[file]);
    if (first != last) {
      split.push_back(file);
    }
  }
  return split;
}

TreeSteps tree_steps(std::span<const ChangedFile> files, std::span<const Slot> slots,
                     const Plan& planned, const std::map<std::uint32_t, BothTexts>& texts) {
  const std::vector<LineSteps> steps = line_steps(slots, planned);
  const PathSteps left = removals(files, steps);
  std::vector<TreeStep> trees(planned.commits.size());
  for (const std::uint32_t file : indexes(files.size())) {
    const FileDiff& diff = files[file].diff;
    const std::set<std::uint32_t> taken(steps[file].begin(), steps[file].end());
    const std::uint32_t last = std::ranges::max(steps[file]);
    const bool gone = plan_detail::deleted(diff);
    const bool named = gone || (!diff.new_mode.empty() && !diff.new_id.empty());
    const bool proven =
        taken.size() == 1 ||
        (texts.contains(file) &&
         text_after(last, diff, steps[file], texts.at(file).old_text) == texts.at(file).new_text);
    if (!named || !proven) {
      return TreeSteps{.steps = {}, .cannot_split = diff.new_path};
    }
    trees.resize(std::max(trees.size(), std::size_t{last} + 1));
    for (const std::uint32_t step : taken) {
      if (step == last && !gone) {
        trees[step].entries.push_back(
            Entry{.path = diff.new_path, .mode = diff.new_mode, .id = diff.new_id, .text = {}});
      } else if (!gone || step < left.at(diff.old_path)) {
        trees[step].entries.push_back(
            Entry{.path = diff.new_path,
                  .mode = gone ? diff.old_mode : diff.new_mode,
                  .id = {},
                  .text = text_after(step, diff, steps[file], texts.at(file).old_text)});
      }
    }
  }
  for (const auto& [path, step] : left) {
    trees[step].removed.push_back(path);
  }
  return TreeSteps{.steps = std::move(trees), .cannot_split = {}};
}
}
