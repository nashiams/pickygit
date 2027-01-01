#pragma once
#include <functional>
#include <optional>
#include <string>

#include "app/folder.hpp"
#include "core/base.hpp"
#include "git/repo.hpp"
#include "git/write/build_folder.hpp"
#include "git/write/trees.hpp"
#include "turns.hpp"
namespace pickygit {
class Builds {
 public:
  using Then = std::function<Result<void>(std::optional<int> failed)>;
  Builds(Repo repo, std::string command);
  Builds(const Builds&) = delete;
  Builds& operator=(const Builds&) = delete;
  ~Builds();
  Result<void> build(const Draft& draft, const std::string& log, Turns& turns, const Then& then);
  Result<void> close(Turns& turns);

 private:
  Result<void> open(const std::string& commit);
  Result<void> run(const Draft& draft, const std::string& log, Turns& turns, const Then& then);
  Command in_repo(const GitCommand& command, const std::string& log) const;
  Repo repo_;
  std::string command_;
  SavedFolder folder_;
  SavedFolder passes_;
  std::optional<BuildFolder> place_{};
};
}
