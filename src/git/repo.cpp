#include <string>

#include "core/base.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
Result<Repo> find_repo(const Git& git) {
  return git.run({"rev-parse", "--show-toplevel"})
      .transform_error([](const Error& error) {
        if (error.message.starts_with("git rev-parse failed: fatal: not a git repository")) {
          return Error{Exit::usage, "not inside a git repository"};
        }
        return error;
      })
      .and_then([&git](const std::string& top) {
        return git.run({"rev-parse", "--git-dir"}).transform([&](const std::string& dir) {
          return Repo{Git{git.program, top.substr(0, top.size() - 1)},
                      dir.substr(0, dir.size() - 1)};
        });
      });
}
}
