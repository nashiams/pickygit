#pragma once
#include <string>

#include "core/base.hpp"
#include "git/git.hpp"
namespace pickygit {
struct Repo {
  Git git{};
  std::string git_dir{};
};
Result<Repo> find_repo(const Git& git);
}
