#pragma once
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <ranges>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/plan/trees.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/folder/builds.hpp"
#include "git/write/trees.hpp"
#include "git/write/written.hpp"

namespace pickygit {
using RandomTree = std::map<std::string, std::string>;

struct LinkDice {
  std::mt19937 random;
  std::size_t roll(std::size_t sides) { return random() % sides; }
  std::string letter() { return {static_cast<char>('a' + roll(4))}; }
  std::string pick(const std::vector<std::string>& from) { return from[roll(from.size())]; }
};

inline RandomTree random_tree(LinkDice& dice, const std::string& text) {
  RandomTree tree{};
  for ([[maybe_unused]] const int file : std::views::iota(0, 12)) {
    std::string path = dice.letter();
    for (std::size_t depth = dice.roll(4); depth > 0; --depth) {
      path += "/" + dice.letter();
    }
    const bool clashes = std::ranges::any_of(tree | std::views::keys, [&](const std::string& old) {
      return (old + "/").starts_with(path + "/") || (path + "/").starts_with(old + "/");
    });
    if (!clashes) {
      tree.emplace(path, text + std::to_string(dice.roll(3)));
    }
  }
  return tree;
}

inline std::vector<std::string> folders_of(const std::string& folder) {
  std::vector<std::string> folders{folder};
  for (const std::string& entry : entries_in(folder)) {
    if (entry.ends_with('/')) {
      folders.push_back(folder + "/" + entry.substr(0, entry.size() - 1));
    }
  }
  return folders;
}

inline std::vector<std::string> folders_of(const std::vector<Folder>& shared) {
  std::vector<std::string> folders{};
  for (const Folder& one : shared) {
    std::ranges::copy(folders_of(one.path()), std::back_inserter(folders));
  }
  return folders;
}

inline std::vector<Folder> random_shared(LinkDice& dice) {
  std::vector<Folder> shared{};
  for ([[maybe_unused]] const int one : std::views::iota(0, 4)) {
    const std::vector<std::string> targets = folders_of(shared);
    const Folder& folder = shared.emplace_back(temp_folder());
    for (const auto& [path, text] : random_tree(dice, "precious")) {
      write_file(folder.path() + "/" + path, text);
    }
    for (const std::string& inside : folders_of(folder.path())) {
      const std::string place = inside + "/" + dice.letter();
      if (!path_exists(place) && (targets.empty() || dice.roll(2) == 0)) {
        write_file(place + "/gone", "");
        remove_file(place + "/gone");
      } else if (!path_exists(place)) {
        link_folder(dice.pick(targets), place);
      }
    }
  }
  return shared;
}

inline std::vector<std::vector<std::string>> pictures(const std::vector<Folder>& shared) {
  std::vector<std::vector<std::string>> seen{};
  for (const Folder& one : shared) {
    seen.push_back(entries_in(one.path()));
  }
  return seen;
}

inline std::vector<Draft> drafts_of(const Repo& repo, const std::vector<RandomTree>& trees) {
  std::vector<TreeStep> steps(trees.size());
  for (std::size_t at = 0; at < trees.size(); ++at) {
    if (at > 0) {
      std::ranges::copy(trees[at - 1] | std::views::keys, std::back_inserter(steps[at].removed));
    }
    for (const auto& [path, text] : trees[at]) {
      steps[at].entries.push_back({.path = path, .mode = "100644", .id = {}, .text = text});
    }
  }
  const Result<std::vector<Draft>> drafts = write_trees(repo, std::nullopt, steps);
  REQUIRE(drafts);
  return *drafts;
}

inline void build_damage(const std::string& folder, const std::vector<std::string>& targets,
                         const Folder& asides, LinkDice& dice) {
  for (const std::string& inside : folders_of(folder)) {
    set_read_only(inside, false);
  }
  for (std::size_t left = dice.roll(6); left > 0; --left) {
    const std::string name = !posix() && dice.roll(5) == 0 ? "A" : dice.letter();
    const std::string place = dice.pick(folders_of(folder)) + "/" + name;
    if (path_exists(place)) {
      move_file(place, asides.path() + "/" + std::to_string(names_in(asides.path()).size()));
    }
    const std::size_t kind = dice.roll(6);
    if (kind < 3) {
      link_folder(dice.pick(targets), place);
    } else if (kind < 5) {
      write_file(place + (kind == 3 ? "" : "/a"), "built");
    }
  }
  if (dice.roll(2) == 0) {
    set_read_only(dice.pick(folders_of(folder)), true);
  }
}

inline std::string first_wrong(const std::string& folder, const RandomTree& old,
                               const RandomTree& next) {
  for (const auto& [path, text] : next) {
    if (file_text(folder + "/" + path) != text) {
      return path;
    }
  }
  for (const std::string& path : old | std::views::keys) {
    const bool kept = std::ranges::any_of(next | std::views::keys, [&](const std::string& now) {
      return (now + "/").starts_with(path + "/");
    });
    if (!kept && path_exists(folder + "/" + path)) {
      return path;
    }
  }
  return "";
}

inline std::string first_harm(std::uint32_t seed, int moves) {
  LinkDice dice{.random = std::mt19937(seed)};
  const Folder folder = empty_repo();
  const Folder cache = temp_folder();
  const Folder asides = temp_folder();
  const std::vector<Folder> shared = random_shared(dice);
  const std::vector<std::string> targets = folders_of(shared);
  const std::vector<std::vector<std::string>> before = pictures(shared);
  std::vector<RandomTree> trees{};
  std::generate_n(std::back_inserter(trees), 16, [&] { return random_tree(dice, "tracked"); });
  said(folder.path(), {"config", "core.ignoreStat", dice.roll(2) == 0 ? "true" : "false"});
  const Repo repo = repo_of(folder.path());
  const std::vector<Draft> drafts = drafts_of(repo, trees);
  const BuildFolder builds = made(repo, cache, drafts.front().commit);
  moved(builds, drafts.front().commit, repo);
  std::size_t old = 0;
  int good = 0;
  for (const int move : std::views::iota(0, moves)) {
    build_damage(builds.path(), targets, asides, dice);
    std::vector<std::string> paths{};
    std::ranges::copy(trees[old] | std::views::keys, std::back_inserter(paths));
    if (dice.roll(3) == 0) {
      said(builds.path(), {"update-index", "--assume-unchanged", "--", dice.pick(paths)});
    }
    const std::size_t next = dice.roll(trees.size());
    const Result<GitCommand> command = builds.move_to(drafts[next].commit);
    const Ran done = command ? ran(*command, repo.git.folder) : Ran{2, "", usage_error(command)};
    const std::string where = "seed " + std::to_string(seed) + ", move " + std::to_string(move);
    if (pictures(shared) != before) {
      return where + ": a file behind a link changed";
    }
    if (done.status == 0) {
      const std::string wrong = first_wrong(builds.path(), trees[old], trees[next]);
      if (!wrong.empty()) {
        return where + ": " + wrong + " is not what the commit says";
      }
      ++good;
      old = next;
    } else if (!done.err.contains("not uptodate") && !done.err.starts_with("cannot remove ")) {
      return where + ": " + done.err;
    }
  }
  return good * 2 < moves ? "only " + std::to_string(good) + " moves ended well" : "";
}
}
