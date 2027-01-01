#pragma once
#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

namespace pickygit {
inline Repo repo_of(const std::string& folder) {
  const Result<Repo> repo = find_repo(git_in(folder));
  REQUIRE(repo);
  write_file(utf8_text(git_path(*repo, "pickygit/git.log")), "");
  return *repo;
}

inline std::string said(const std::string& folder, const std::vector<std::string>& args,
                        std::string_view input = {}) {
  const Ran ran = run_git(folder, args, input);
  CHECK_MESSAGE(ran.status == 0, ran.err);
  return ran.out.substr(0, ran.out.find_last_not_of('\n') + 1);
}

inline Folder empty_repo(const std::string& format = "sha1") {
  Folder folder = temp_folder();
  said(folder.path(), {"init", "-q", "-b", "main", "--object-format=" + format});
  said(folder.path(), {"config", "core.autocrlf", "false"});
  said(folder.path(), {"config", "user.name", "Pickygit"});
  said(folder.path(), {"config", "user.email", "pickygit@example.com"});
  return folder;
}

inline std::string committed(const std::string& folder, const std::string& message) {
  said(folder, {"add", "-A"});
  said(folder, {"commit", "-q", "-m", message});
  return said(folder, {"rev-parse", "HEAD"});
}

inline Ran ran(const GitCommand& command, const std::string& folder) {
  std::vector<Setting> settings{};
  for (const std::string& entry : command.env) {
    const std::size_t at = entry.find('=');
    settings.emplace_back(entry.substr(0, at), at == std::string::npos
                                                   ? std::nullopt
                                                   : std::optional(entry.substr(at + 1)));
  }
  const Variables own(settings);
  return run_program(command.args, folder);
}
}
