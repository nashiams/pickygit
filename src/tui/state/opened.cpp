#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/plan/problems.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
std::pair<bool, unsigned char> rank(char letter) {
  return {letter != '/', static_cast<unsigned char>(letter)};
}

bool before(std::string_view one, std::string_view two) {
  return std::ranges::lexicographical_compare(one, two, {}, rank, rank);
}

std::set<std::string, std::less<>> shown_folders(std::span<const std::string_view> paths) {
  std::set<std::string, std::less<>> folders{};
  for (std::string_view last{}; const std::string_view path : paths) {
    folders.insert(plan_detail::folder_of(path));
    folders.insert(plan_detail::folder_of({last.begin(), std::ranges::mismatch(last, path).in1}));
    last = path;
  }
  return folders;
}

std::string order_words(const OutOfOrder& wrong) {
  if (wrong.mate == 0) {
    return "needs " + numbered(wrong.needs - 1) + " first · move it up: ctrl+k";
  }
  const std::string mate = numbered(wrong.mate - 1);
  return "needs " + mate + ", which needs it too · " +
         (wrong.mate == wrong.n + 1 ? "squash them: s on " + mate
                                    : "move " + mate + " down: ctrl+j");
}

void retell(State& state) {
  state.reviewed = 0;
  state.changing = 0;
  for (std::size_t at = 0; at < state.plan.size(); ++at) {
    const Commit& commit = state.planned.commits[at];
    PlanRow& row = state.plan[at];
    row.draft = commit.title.empty();
    row.title = row.draft ? state.drafts[at] : commit.title;
    row.note = commit.note;
    row.reviewed = commit.reviewed;
    row.comments.clear();
    std::ranges::transform(commit.comments, std::back_inserter(row.comments), &Comment::text);
    state.reviewed += row.reviewed ? 1U : 0U;
    state.changing += !row.reviewed && row.facts.reading == ReadingLevel::closely ? 1U : 0U;
  }
}

void take_files(State& state, std::span<const ChangedFile> files, const Links& links) {
  const std::string path =
      state.open < state.files.size() ? state.files[state.open].new_path : std::string();
  state.files.clear();
  std::ranges::transform(files, std::back_inserter(state.files), &ChangedFile::diff);
  const auto found = std::ranges::find(state.files, path, &FileDiff::new_path);
  state.open =
      found == state.files.end() ? 0 : static_cast<std::size_t>(found - state.files.begin());
  state.links = links;
  state.unplaced.clear();
  state.tree.clear();
  state.selected.clear();
  state.text.clear();
}

std::vector<FileRow> tree_of(std::span<const ChangedFile> files,
                             const std::vector<bool>& unplaced) {
  std::vector<std::uint32_t> order = plan_detail::index_list(files.size());
  const auto path_of = [&](std::uint32_t file) -> std::string_view {
    return files[file].diff.new_path;
  };
  std::ranges::sort(order, [&](std::uint32_t one, std::uint32_t two) {
    return unplaced[one] == unplaced[two] ? before(path_of(one), path_of(two)) : unplaced[one];
  });
  std::vector<std::string_view> paths{};
  std::ranges::transform(order, std::back_inserter(paths), path_of);
  const std::set<std::string, std::less<>> folders = shown_folders(paths);
  std::vector<FileRow> rows{};
  std::vector<std::string_view> open{""};
  for (std::size_t at = 0; at < paths.size(); ++at) {
    const std::string_view path = paths[at];
    while (!path.starts_with(open.back())) {
      open.pop_back();
    }
    for (const auto part : std::views::split(path, '/')) {
      const std::string_view folder =
          path.substr(0, static_cast<std::size_t>(part.end() - path.begin()) + 1);
      const std::size_t from = open.back().size();
      if (folder.size() > from && folders.contains(folder)) {
        rows.push_back({.name = std::string(folder.substr(from, folder.size() - from - 1)),
                        .depth = open.size() - 1,
                        .folder = true});
        open.push_back(folder);
      }
    }
    const std::uint32_t file = order[at];
    rows.push_back({.name = std::string(path.substr(open.back().size())),
                    .depth = open.size() - 1,
                    .folder = false,
                    .change = change_of(files[file].diff),
                    .file = file});
  }
  return rows;
}

void mark_tree(State& state, std::span<const ChangedFile> files,
               const std::vector<std::vector<Holding>>& held) {
  std::vector<FileRow> marks(files.size());
  for (std::uint32_t at = 0; at < held.size(); ++at) {
    for (const Holding& holding : held[at]) {
      marks[holding.file].commits.push_back(at);
    }
  }
  for (std::size_t slot = 0; slot < state.slots.size(); ++slot) {
    FileRow& mark = marks[state.slots[slot].file];
    for (const Spot& spot : state.planned.spots[slot]) {
      mark.unplaced = mark.unplaced || spot.held == Held::unplaced;
      mark.left_out = mark.left_out || spot.held == Held::left_out;
    }
  }
  std::vector<bool> unplaced{};
  std::ranges::transform(marks, std::back_inserter(unplaced), &FileRow::unplaced);
  if (unplaced != state.unplaced) {
    state.unplaced = unplaced;
    state.tree = tree_of(files, unplaced);
    state.at[nth(Panel::files)] = tree_row(state, state.open);
  }
  for (FileRow& row : state.tree) {
    if (!row.folder) {
      row.commits = marks[row.file].commits;
      row.unplaced = marks[row.file].unplaced;
      row.left_out = marks[row.file].left_out;
    }
  }
}

void fill(State& state, std::span<const ChangedFile> files, const Style& style) {
  const std::vector<std::vector<Holding>> held = holdings(files, state.slots, state.planned);
  const Problems found = problems(files, state.slots, state.planned, state.links);
  const std::vector<Facts> noted = facts(files, held, state.links, found.warnings);
  state.drafts = drafts(files, state.slots, state.planned, style);
  state.plan.assign(held.size(), {});
  for (std::size_t at = 0; at < held.size(); ++at) {
    PlanRow& row = state.plan[at];
    row.facts = noted[at];
    for (const Holding& holding : held[at]) {
      row.files.push_back(holding.file);
      row.lines += holding.added + holding.removed;
    }
  }
  for (const NeedsLeftOut& missing : found.left_out) {
    state.plan[missing.n - 1].problem =
        "needs " + missing.hunk + ", which is left out · place it: ctrl+p in [2]";
  }
  for (const OutOfOrder& wrong : found.order) {
    state.plan[wrong.n - 1].problem = order_words(wrong);
  }
  state.problems = found.order.size() + found.unplaced.size() + found.left_out.size();
  state.warnings = found.warnings.size();
  state.filled = state.planned.spots;
  mark_tree(state, files, held);
}
}

std::string numbered(std::size_t commit) { return "#" + std::to_string(commit + 1); }

char change_of(const FileDiff& diff) {
  return plan_detail::added(diff)         ? 'A'
         : plan_detail::deleted(diff)     ? 'D'
         : diff.old_path == diff.new_path ? 'M'
                                          : 'R';
}

std::size_t tree_row(const State& state, std::size_t file) {
  const auto row = std::ranges::find_if(
      state.tree, [file](const FileRow& each) { return !each.folder && each.file == file; });
  return static_cast<std::size_t>(row - state.tree.begin());
}

std::size_t position_of(const State& state, std::size_t commit) {
  return static_cast<std::size_t>(std::ranges::lower_bound(state.listed, commit) -
                                  state.listed.begin());
}

void show_commit(State& state, std::size_t commit) {
  state.at[nth(Panel::plan)] = commit;
  if (commit < state.plan.size() && state.from == Panel::plan) {
    land(state, state.plan[commit].files.front());
  }
}

bool refilter(State& state) {
  const auto fits = [&state](std::uint32_t commit) {
    const PlanRow& row = state.plan[commit];
    const std::array shown{true, !row.reviewed, row.facts.flag || row.note.starts_with('!'),
                           row.facts.reading == ReadingLevel::closely};
    return shown[state.filter];
  };
  const auto all = plan_detail::indexes(state.plan.size());
  const bool found = std::ranges::any_of(all, fits);
  state.filter = found ? state.filter : 0;
  state.listed.clear();
  std::ranges::copy_if(all, std::back_inserter(state.listed), fits);
  const std::size_t at = state.at[nth(Panel::plan)];
  if (!state.listed.empty() && !std::ranges::binary_search(state.listed, at)) {
    show_commit(state, state.listed[std::min(position_of(state, at), state.listed.size() - 1)]);
  }
  return found;
}

std::optional<std::size_t> next_unreviewed(const State& state, std::size_t from) {
  std::vector<std::uint32_t> left = state.listed;
  std::erase_if(left, [&state](std::uint32_t commit) { return state.plan[commit].reviewed; });
  const auto next = std::ranges::min_element(left, {}, [&](std::uint32_t commit) {
    return std::pair(state.plan[commit].facts.reading != ReadingLevel::closely, commit < from);
  });
  return next == left.end() ? std::nullopt : std::optional<std::size_t>(*next);
}

std::size_t followed(std::span<const Slot> slots, const Plan& was, const Plan& now,
                     std::size_t commit) {
  const Spot here{.held = Held::commit, .commit = static_cast<std::uint32_t>(commit)};
  std::vector<std::size_t> votes(now.commits.size());
  for (const std::uint32_t slot : plan_detail::indexes(slots.size())) {
    const std::vector<Spot>& old = was.spots[slot];
    if (!std::ranges::contains(old, here)) {
      continue;
    }
    for (const std::uint32_t line :
         plan_detail::indexes(std::max(old.size(), slots[slot].signs.size()))) {
      const Spot to = spot_at(now, {slot, line});
      if (spot_at(was, {slot, line}) == here && to.held == Held::commit) {
        ++votes[to.commit];
      }
    }
  }
  const auto best = std::ranges::max_element(votes);
  return best == votes.end() || *best == 0 ? commit
                                           : static_cast<std::size_t>(best - votes.begin());
}
}

State reopened(State shown, std::span<const ChangedFile> files, const Links& links,
               std::span<const Slot> slots, const Plan& planned, const Style& style) {
  std::size_t& at = shown.at[tui_detail::nth(Panel::plan)];
  const auto name_of = [](const FileDiff& diff) {
    return std::tie(diff.old_path, diff.new_path, diff.old_mode, diff.new_mode, diff.old_id,
                    diff.new_id);
  };
  const bool other_files =
      !std::ranges::equal(
          files, shown.files, {},
          [&name_of](const ChangedFile& file) { return name_of(file.diff); }, name_of) ||
      !std::ranges::equal(slots, shown.slots, {}, &Slot::hunk, &Slot::hunk);
  if (other_files) {
    shown.slots.assign(slots.begin(), slots.end());
    tui_detail::take_files(shown, files, links);
  } else if (planned != shown.planned) {
    at = tui_detail::followed(slots, shown.planned, planned, at);
  } else if (shown.message == tui_detail::undone || shown.message == tui_detail::redone) {
    shown.message = shown.message == tui_detail::undone ? "nothing to undo" : "nothing to redo";
  }
  shown.focus = shown.slots.empty() && shown.focus == Panel::patch ? shown.from : shown.focus;
  shown.planned = planned;
  if (other_files || planned.spots != shown.filled) {
    tui_detail::fill(shown, files, style);
  }
  tui_detail::retell(shown);
  tui_detail::refilter(shown);
  tui_detail::settle(shown);
  return shown;
}

State opened(std::span<const ChangedFile> files, const Links& links, const Plan& planned,
             const Style& style) {
  State state = reopened(State{}, files, links, slots_of(files), planned, style);
  state.at[tui_detail::nth(Panel::files)] = 0;
  tui_detail::show_commit(state, tui_detail::next_unreviewed(state, 0).value_or(0));
  return state;
}
}
