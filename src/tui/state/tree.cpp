#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numeric>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit::tui_detail {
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

char change_of(const FileDiff& diff) {
  if (plan_detail::added(diff)) {
    return 'A';
  }
  if (plan_detail::deleted(diff)) {
    return 'D';
  }
  return diff.old_path == diff.new_path ? 'M' : 'R';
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

std::set<std::string, std::less<>> shown_folders(std::span<const std::string_view> paths) {
  std::set<std::string, std::less<>> folders{};
  for (std::string_view last{}; const std::string_view path : paths) {
    folders.insert(plan_detail::folder_of(path));
    folders.insert(shared_folder(last, path));
    last = path;
  }
  return folders;
}
}

std::vector<FileRow> tree_of(std::span<const ChangedFile> files, const Plan& planned) {
  std::vector<std::uint32_t> order(files.size());
  std::iota(order.begin(), order.end(), std::uint32_t{});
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
