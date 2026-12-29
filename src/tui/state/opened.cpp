#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/title/title.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
struct Marks {
  std::vector<std::vector<std::uint32_t>> commits{};
  std::vector<bool> unplaced{};
  std::vector<bool> left_out{};
};

std::pair<bool, unsigned char> rank(char letter) {
  return {letter != '/', static_cast<unsigned char>(letter)};
}

bool before(std::string_view one, std::string_view two) {
  return std::ranges::lexicographical_compare(one, two, {}, rank, rank);
}

std::string shared_folder(std::string_view one, std::string_view two) {
  return plan_detail::folder_of({one.begin(), std::ranges::mismatch(one, two).in1});
}

std::set<std::string, std::less<>> shown_folders(std::span<const std::string_view> paths) {
  std::set<std::string, std::less<>> folders{};
  for (std::string_view last{}; const std::string_view path : paths) {
    folders.insert(plan_detail::folder_of(path));
    folders.insert(shared_folder(last, path));
    last = path;
  }
  return folders;
}

std::string order_words(const OutOfOrder& wrong) {
  if (wrong.mate == 0) {
    return "needs #" + std::to_string(wrong.needs) + " first · move it up: ctrl+k";
  }
  const std::string mate = "#" + std::to_string(wrong.mate);
  return "needs " + mate + ", which needs it too · " +
         (wrong.mate == wrong.n + 1 ? "squash them: s on " + mate
                                    : "move " + mate + " down: ctrl+j");
}

std::size_t start_of(const std::vector<PlanRow>& plan) {
  std::size_t first = plan.size();
  for (std::size_t at = 0; at < plan.size(); ++at) {
    if (plan[at].reviewed) {
      continue;
    }
    if (plan[at].facts.reading == ReadingLevel::closely) {
      return at;
    }
    first = std::min(first, at);
  }
  return first == plan.size() ? 0 : first;
}

PlanRow row_of(const Commit& commit, std::string draft, std::uint64_t lines, Facts noted) {
  PlanRow row{.title = commit.title.empty() ? std::move(draft) : commit.title,
              .draft = commit.title.empty(),
              .lines = lines,
              .facts = std::move(noted),
              .problem = {},
              .note = commit.note,
              .comments = {},
              .reviewed = commit.reviewed};
  for (const Comment& comment : commit.comments) {
    row.comments.push_back(comment.text);
  }
  return row;
}

Marks marks_of(std::span<const ChangedFile> files, const Plan& planned) {
  Marks marks{std::vector<std::vector<std::uint32_t>>(files.size()),
              std::vector<bool>(files.size()), std::vector<bool>(files.size())};
  const std::vector<std::vector<Holding>> held = holdings(files, planned);
  for (std::uint32_t at = 0; at < held.size(); ++at) {
    for (const Holding& holding : held[at]) {
      marks.commits[holding.file].push_back(at);
    }
  }
  const std::vector<Slot> slots = slots_of(files);
  Pieces pieces = pieces_of(planned);
  for (const std::uint32_t file : files_in(slots, pieces[Spot{.held = Held::unplaced}])) {
    marks.unplaced[file] = true;
  }
  for (const std::uint32_t file : files_in(slots, pieces[Spot{.held = Held::left_out}])) {
    marks.left_out[file] = true;
  }
  return marks;
}

char change_of(const FileDiff& diff) {
  if (plan_detail::added(diff)) {
    return 'A';
  }
  if (plan_detail::deleted(diff)) {
    return 'D';
  }
  return diff.old_path == diff.new_path ? 'M' : 'R';
}
}

std::vector<FileRow> tree_of(std::span<const ChangedFile> files, const Plan& planned) {
  std::vector<std::uint32_t> order = plan_detail::index_list(files.size());
  std::ranges::sort(order, before, [&](std::uint32_t file) -> std::string_view {
    return files[file].diff.new_path;
  });
  std::vector<std::string_view> paths{};
  for (const std::uint32_t file : order) {
    paths.emplace_back(files[file].diff.new_path);
  }
  const std::set<std::string, std::less<>> folders = shown_folders(paths);
  const Marks marks = marks_of(files, planned);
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
                    .commits = marks.commits[file],
                    .unplaced = marks.unplaced[file],
                    .left_out = marks.left_out[file]});
  }
  return rows;
}
}

State opened(std::span<const ChangedFile> files, const Plan& planned, const Style& style) {
  const std::vector<std::string> titles = drafts(files, planned, style);
  const Links links = links_of(files);
  const std::vector<Facts> noted = facts(files, planned, links);
  const Counts counts = count(files, planned);
  const Problems found = problems(files, planned, links);
  State state{};
  for (const ChangedFile& file : files) {
    state.files.push_back(file.diff);
  }
  for (std::size_t at = 0; at < planned.commits.size(); ++at) {
    state.plan.push_back(
        tui_detail::row_of(planned.commits[at], titles[at], counts.commits[at].lines, noted[at]));
    state.reviewed += state.plan.back().reviewed ? 1U : 0U;
    state.changing +=
        !state.plan.back().reviewed && noted[at].reading == ReadingLevel::closely ? 1U : 0U;
  }
  for (const NeedsLeftOut& missing : found.left_out) {
    state.plan[missing.n - 1].problem =
        "needs " + missing.hunk + ", which is left out · place it: ctrl+p in [2]";
  }
  for (const OutOfOrder& wrong : found.order) {
    state.plan[wrong.n - 1].problem = tui_detail::order_words(wrong);
  }
  state.problems = found.order.size() + found.unplaced.size() + found.left_out.size();
  state.tree = tui_detail::tree_of(files, planned);
  const std::size_t start = tui_detail::start_of(state.plan);
  state.at[static_cast<std::size_t>(std::to_underlying(Panel::plan))] = start;
  const std::vector<std::vector<Holding>> held = holdings(files, planned);
  state.open = held.empty() ? 0 : held[start].front().file;
  return state;
}
}
