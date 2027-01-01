#pragma once
#include <string>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
class BuildFolder {
 public:
  static Result<BuildFolder> open(const Repo& repo, const std::string& cache,
                                  const std::string& commit, bool reuse);
  const std::string& path() const { return path_; }
  Result<GitCommand> move_to(const std::string& commit) const;
  GitCommand park() const;

 private:
  BuildFolder(Git git, std::string path) : git_(std::move(git)), path_(std::move(path)) {}
  std::vector<std::string> inside(std::vector<std::string> args) const;
  Git git_{};
  std::string path_{};
};
}
