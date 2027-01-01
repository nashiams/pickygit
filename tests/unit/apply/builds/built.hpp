#pragma once
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "core/edit/edit.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "session/sessions.hpp"

namespace pickygit {
inline Session commit_each(const std::string& folder, std::uint32_t files) {
  Session session = opened(folder);
  for (const std::uint32_t slot : std::views::iota(1U, files)) {
    took(session, Edit{Move{.pieces = {Piece{.slot = slot}}, .to = in(0)}});
  }
  for (const std::uint32_t slot : std::views::iota(1U, files)) {
    took(session, Edit{MoveToNew{.pieces = {Piece{.slot = slot}}, .below = slot}});
  }
  return session;
}

class Built {
 public:
  Built() {
    for (const std::string name : {"a", "b", "c"}) {
      write_file(path() + "/" + name + ".txt", name + "\n");
    }
    committed(path(), "base");
    for (const std::string name : {"a", "b", "c"}) {
      write_file(path() + "/" + name + ".txt", name + "\nmore\n");
    }
  }
  const std::string& path() const { return repo_.path(); }
  Session three_commits() const { return commit_each(path(), 3); }
  void command(const std::string& text) const { said(path(), {"config", "pickygit.check", text}); }
  std::string marker() const { return path() + "/.git/pickygit/apply/building"; }
  std::string note() const { return cache_.path() + "/note"; }
  std::string noted() const { return path_exists(note()) ? file_text(note()) : std::string(); }

 private:
  Folder cache_ = temp_folder();
  Variables own_{{{"XDG_CACHE_HOME", cache_.path()}, {"LOCALAPPDATA", cache_.path()}}};
  Folder repo_ = empty_repo();
};

inline std::vector<std::size_t> failed_builds(const Progress& progress) {
  std::vector<std::size_t> commits{};
  for (const Refusal& refusal : progress.problems) {
    CHECK(refusal.build);
    commits.push_back(refusal.commit);
  }
  return commits;
}
}
