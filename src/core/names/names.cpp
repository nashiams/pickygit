#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "core/names/calls.hpp"
#include "core/names/names.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"

namespace pickygit {
using names_detail::Calls;
using names_detail::Clarity;
using names_detail::Heard;
using names_detail::Index;
using names_detail::Names;
using names_detail::Paths;
using plan_detail::indexes;

namespace {
constexpr std::size_t shortest_word = 3;
constexpr std::size_t largest_text = std::size_t{1} << 22;
constexpr std::uint64_t common_above_one_in = 16;

using Ties = std::map<std::pair<std::uint32_t, std::uint32_t>, Clarity>;
struct Part {
  std::string lines{};
  WordSet words{};
  Heard whole{};
  Heard changed{};
};
struct Side {
  Names paths{};
  Calls calls{};
  std::vector<Part> parts{};
  Index gained{};
};

Side side_of(std::span<const ChangedFile> files, bool after, const Paths& shared) {
  Side side{.parts = std::vector<Part>(files.size())};
  for (const std::uint32_t at : indexes(files.size())) {
    const FileDiff& diff = files[at].diff;
    const bool missing = after ? plan_detail::deleted(diff) : plan_detail::added(diff);
    const std::string_view path = after ? diff.new_path : diff.old_path;
    side.paths.push_back(missing ? std::string_view{} : path);
    side.parts[at].lines = files[at].large ? std::string() : lines_of(diff, after ? '+' : '-');
    side.parts[at].words = written_in(side.parts[at].lines);
  }
  side.calls = names_detail::calls_of(side.paths, shared);
  return side;
}

Documents held_outside(std::span<const Side> sides, const Sample& sample, const Paths& touched) {
  std::vector<std::string> asked;
  for (const Side& side : sides) {
    for (const Part& part : side.parts) {
      asked.insert(asked.end(), part.words.begin(), part.words.end());
    }
  }
  Names texts;
  for (const std::uint32_t at : indexes(sample.texts.size())) {
    const bool changed = touched.contains(sample.paths[sample.picked[at]]);
    texts.push_back(changed ? std::string_view{} : sample.texts[at]);
  }
  return documents_of(texts, asked, Letters::kept);
}

void read(Side& side, std::uint32_t at, std::string_view text, const WordSet& words,
          const WordSet& others, const Documents& held) {
  Part& part = side.parts[at];
  part.whole = names_detail::named_in(text, words, side.paths[at], side.calls);
  part.changed = names_detail::named_in(part.lines, part.words, side.paths[at], side.calls);
  part.whole.erase(at);
  part.changed.erase(at);
  std::erase_if(part.words, [&held](std::string_view word) {
    return word.size() < shortest_word || common(held, word, held.count / common_above_one_in);
  });
  for (const std::string_view word : part.words) {
    if (!text.empty() && !others.contains(word)) {
      names_detail::put(side.gained, word, at);
    }
  }
}

Clarity how_clearly(const Side& side, std::uint32_t user, std::uint32_t file) {
  const Heard& whole = side.parts[user].whole;
  return whole.contains(file) ? whole.at(file) : Clarity::none;
}

void add_by_word(Ties& ties, const Side& side) {
  std::vector<Clarity> named(side.parts.size());
  std::vector<Clarity> waited(side.parts.size());
  const auto clarity = [&named](std::uint32_t file) { return named[file]; };
  for (const std::uint32_t user : indexes(side.parts.size())) {
    for (const auto& [file, how] : side.parts[user].whole) {
      const bool clearer = how == Clarity::path || how > how_clearly(side, file, user);
      named[file] = clearer ? how : Clarity::none;
    }
    for (const std::string_view word : side.parts[user].words) {
      const auto gained = side.gained.find(word);
      if (gained != side.gained.end() && gained->second.size() <= names_detail::most_alike) {
        const Clarity best = named[std::ranges::max(gained->second, {}, clarity)];
        for (const std::uint32_t file : gained->second) {
          waited[file] = named[file] == best ? best : waited[file];
        }
      }
    }
    for (const auto& [file, how] : side.parts[user].whole) {
      if (waited[file] != Clarity::none) {
        ties[{user, file}] = how;
      }
      named[file] = waited[file] = Clarity::none;
    }
  }
}

void add_by_name(Ties& ties, const Side& side, std::uint32_t user,
                 std::span<const ChangedFile> files) {
  const Part& part = side.parts[user];
  const auto stands = [&](const names_detail::Name& name) {
    return side.calls.names.contains(name.text) &&
           (name.folder == names_detail::folder_in(side.paths[user]) ||
            part.words.contains(name.text));
  };
  for (const auto& [file, how] : part.changed) {
    const FileDiff& diff = files[file].diff;
    const bool clear =
        how == Clarity::path ||
        (how == Clarity::word && std::ranges::any_of(side.calls.names_of[file], stands));
    if (clear && (plan_detail::brings_path(diff) || plan_detail::deleted(diff)) &&
        how_clearly(side, file, user) <= how_clearly(side, user, file)) {
      ties.emplace(std::pair(user, file), how);
    }
  }
}

Ties ties_of(const Side& side, std::span<const ChangedFile> files) {
  Ties ties;
  add_by_word(ties, side);
  for (const std::uint32_t user : indexes(files.size())) {
    add_by_name(ties, side, user, files);
  }
  return ties;
}

std::vector<std::uint32_t> beside_of(std::span<const ChangedFile> files, const Side& side) {
  std::vector<std::uint32_t> beside = plan_detail::index_list(files.size());
  for (const std::uint32_t at : indexes(files.size())) {
    if (files[at].test && !content_file(files[at])) {
      const std::string_view test = names_detail::stem_of(side.paths[at]);
      std::pair<Clarity, std::size_t> best{Clarity::folder, test.size()};
      for (const auto& [file, how] : side.parts[at].whole) {
        const std::string_view stem = names_detail::stem_of(side.paths[file]);
        const std::pair<Clarity, std::size_t> now{how, test.contains(stem) ? stem.size() : 0};
        if (now > best) {
          best = now;
          beside[at] = file;
        }
      }
    }
  }
  return beside;
}
}

Links name_links(std::span<const ChangedFile> files, std::span<const Texts> texts,
                 const Sample& sample) {
  Paths touched;
  for (const ChangedFile& file : files) {
    touched.insert({file.diff.old_path, file.diff.new_path});
  }
  Paths shared;
  for (const std::string_view path : sample.paths) {
    if (!touched.contains(path)) {
      shared.insert(names_detail::stem_of(path));
    }
  }
  std::array sides{side_of(files, false, shared), side_of(files, true, shared)};
  const Documents held = held_outside(sides, sample, touched);
  for (const std::uint32_t at : indexes(files.size())) {
    const auto& [before, after] = texts[at];
    const bool readable = !files[at].binary && !files[at].link &&
                          std::max(before.size(), after.size()) <= largest_text;
    const std::array text{readable ? before : std::string_view{},
                          readable ? after : std::string_view{}};
    const std::array words{written_in(text[0]), written_in(text[1])};
    read(sides[0], at, text[0], words[0], words[1], held);
    read(sides[1], at, text[1], words[1], words[0], held);
  }
  Ties waits = ties_of(sides[1], files);
  for (const auto& [wait, how] : ties_of(sides[0], files)) {
    Clarity& clearest = waits[{wait.second, wait.first}];
    clearest = std::max(clearest, how);
  }
  constexpr std::size_t strongest = std::to_underlying(Clarity::path);
  Links links{.waits = std::vector<plan_detail::Graph>(strongest, plan_detail::Graph(files.size())),
              .beside = beside_of(files, sides[1])};
  for (const auto& [wait, how] : waits) {
    links.waits[strongest - std::to_underlying(how)][wait.first].push_back(wait.second);
  }
  return links;
}
}
