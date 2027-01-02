#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/edit/edit.hpp"
#include "core/group/group.hpp"
#include "core/names/names.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
using plan_detail::indexes;
namespace {
constexpr std::size_t most_runs = 64;
constexpr std::size_t most_leaving = 6;
constexpr std::size_t silent = std::string_view::npos;

struct Lines {
  std::vector<std::size_t> indents{};
  std::map<std::string, std::vector<std::size_t>> holding{};
};

struct Run {
  std::uint32_t file{};
  Piece piece{};
  std::size_t first{};
  std::size_t end{};
  std::string gone{};
  std::string come{};
  std::set<std::string> said{};
  std::vector<std::size_t> heads{};
  bool loose{};
};

Lines lines_in(std::string_view text) {
  Lines lines;
  for (const auto part : text | std::views::split('\n')) {
    const std::string_view line(part.begin(), part.end());
    for (const std::string& word : words_in(line)) {
      lines.holding[word].push_back(lines.indents.size());
    }
    const bool speaks = std::ranges::any_of(line, in_word);
    lines.indents.push_back(speaks ? line.find_first_not_of(" \t") : silent);
  }
  return lines;
}

std::set<std::string> written(std::string_view text) {
  std::set<std::string> words;
  each_run(folded(text), in_word, [&words](std::string_view word) { words.emplace(word); });
  return words;
}

std::vector<Run> runs_of(std::span<const ChangedFile> files, std::span<const Slot> slots,
                         std::span<const Piece> pieces) {
  std::vector<Run> runs;
  for (const Piece& piece : pieces) {
    const auto& [file, at, signs] = slots[piece.slot];
    const Hunk hunk = at && !files[file].large ? files[file].diff.hunks[*at] : Hunk{};
    std::size_t line = std::max(hunk.new_start, 1U) - 1;
    std::uint32_t changed = 0;
    for (const std::string& text : hunk.lines) {
      const bool come = text.starts_with('+');
      if (come || text.starts_with('-')) {
        if (runs.empty() || runs.back().piece.slot != piece.slot || runs.back().end != line) {
          runs.push_back(Run{.file = file, .piece = piece, .first = line, .end = line});
        }
        Run& run = runs.back();
        run.piece.lines.push_back(changed++);
        run.end += come ? 1U : 0U;
        (come ? run.come : run.gone) += text.substr(1) + '\n';
      }
      line += come || text.starts_with(' ') ? 1U : 0U;
    }
  }
  return runs;
}

void look_around(Run& run, const Lines& now, Lines& old) {
  const std::size_t least = std::ranges::min(lines_in(run.gone + run.come).indents);
  std::size_t inner = least == silent ? 0 : least;
  std::size_t below = 0;
  for (const std::size_t at : indexes(now.indents.size()) | std::views::reverse) {
    const std::size_t indent = now.indents[at];
    const bool own = at >= run.first && at < run.end && indent == inner && below > inner;
    if ((own && run.heads.empty()) || (at < run.first && indent < inner)) {
      run.heads.insert(run.heads.begin(), at);
      inner = indent;
    }
    below = indent == silent ? below : indent;
  }
  const auto letters = [](auto& text) { return folded(text) | std::views::filter(in_word); };
  run.loose = run.heads.empty() || std::ranges::equal(letters(run.gone), letters(run.come)) ||
              (run.heads.back() == run.first && run.end == run.first + 1);
  std::erase_if(run.said, [&old](const std::string& word) {
    return old.holding[word].size() > std::max(old.indents.size() / 10, std::size_t{3});
  });
}

bool tied(const Run& one, const Run& other, Lines& now) {
  const auto stands = [&now](const Run& run, std::size_t head) {
    const auto deeper = [&](std::size_t indent) { return indent > now.indents[head]; };
    const auto under = std::span(now.indents).subspan(head + 1) | std::views::take_while(deeper);
    const std::size_t end = head + 1 + static_cast<std::size_t>(std::ranges::distance(under));
    return std::ranges::any_of(run.said, [&](const std::string& word) {
      const std::vector<std::size_t>& lines = now.holding[word];
      const auto line = std::ranges::lower_bound(lines, head);
      return line != lines.end() && *line < end;
    });
  };
  const auto [mine, theirs] = std::ranges::mismatch(one.heads, other.heads);
  return std::ranges::any_of(one.said, [&](auto& word) { return other.said.contains(word); }) ||
         (!one.heads.empty() && !other.heads.empty() &&
          (mine == one.heads.end() || theirs == other.heads.end() || stands(one, *theirs) ||
           stands(other, *mine)));
}

std::vector<std::uint32_t> parts_of(std::vector<Run> runs, const Texts& texts) {
  std::vector<std::uint32_t> part(runs.size());
  if (runs.size() < 2 || runs.size() > most_runs) {
    return part;
  }
  Lines old = lines_in(texts.before);
  Lines now = lines_in(texts.after);
  part = plan_detail::index_list(runs.size());
  for (const std::uint32_t at : indexes(runs.size())) {
    look_around(runs[at], now, old);
    for (const std::uint32_t before : indexes(at)) {
      if (tied(runs[at], runs[before], now)) {
        plan_detail::unite(part, at, before);
      }
    }
  }
  plan_detail::flatten(part);
  std::set<std::size_t> firm;
  for (const std::uint32_t at : indexes(runs.size())) {
    firm.insert(runs[at].loose ? part.size() : part[at]);
  }
  const bool clear = std::ranges::all_of(part, [&](auto at) { return firm.contains(at); });
  return clear ? part : std::vector<std::uint32_t>(runs.size());
}
}

Plan cut(std::span<const ChangedFile> files, std::span<const Texts> texts,
         const Documents& documents, const Links& links, const Plan& whole) {
  const std::vector<Slot> slots = slots_of(files);
  const Pieces commits = pieces_of(whole);
  const std::vector<std::uint32_t> home = commit_numbers(files, slots, whole, commits).last;
  const plan_detail::Graph waits = order_detail::all_of(links.waits);
  const auto usual = [&](auto& word) { return common(documents, word, documents.count / 2); };
  const auto one_file = [](const Run& run, const Run& next) { return run.file == next.file; };
  Plan result{.commits = {}, .spots = whole.spots};
  const auto add = [&](const std::vector<Piece>& pieces) {
    const auto commit = static_cast<std::uint32_t>(result.commits.size());
    result.commits.emplace_back();
    move_pieces(slots, result, pieces, Spot{.held = Held::commit, .commit = commit});
  };
  for (std::uint32_t end = 0; const auto& [spot, pieces] : commits) {
    add(pieces);
    for (const std::uint32_t file : files_in(slots, pieces)) {
      for (const std::uint32_t other : waits[file]) {
        end = std::max(end, other == file ? 0U : home[other]);
      }
    }
    std::vector<Run> runs = runs_of(files, slots, pieces);
    if (end > spot.commit || std::ranges::adjacent_find(runs, one_file) == runs.end()) {
      continue;
    }
    std::map<std::string, std::set<std::uint32_t>> sayers;
    for (const auto mine : runs | std::views::chunk_by(one_file)) {
      const std::set<std::string> old = words_in(texts[mine.front().file].before);
      for (Run& run : mine) {
        run.said = words_in(run.gone + run.come);
        std::erase_if(run.said, [&](auto& word) { return old.contains(word) && usual(word); });
        const std::set<std::string> gone = written(run.gone);
        const std::set<std::string> come = written(run.come);
        run.said.insert(only_in(gone, come) + only_in(come, gone));
        run.said.erase("~~");
        for (const std::string& word : run.said) {
          sayers[word].insert(run.file);
        }
      }
    }
    for (const auto mine : runs | std::views::chunk_by(one_file)) {
      std::map<std::uint32_t, std::vector<Piece>> leave;
      std::set<std::uint32_t> stay;
      for (const auto& [run, part] :
           std::views::zip(mine, parts_of({mine.begin(), mine.end()}, texts[mine.front().file]))) {
        leave[part].push_back(run.piece);
        if (std::ranges::any_of(run.said, [&](auto& word) { return sayers[word].size() > 1; })) {
          stay.insert(part);
        }
      }
      stay.insert(stay.empty() ? 0 : std::ranges::min(stay));
      std::erase_if(leave, [&stay](auto& each) { return stay.contains(each.first); });
      if (leave.size() <= most_leaving) {
        std::ranges::for_each(leave | std::views::values, add);
      }
    }
  }
  tidy(result);
  return result;
}
}
