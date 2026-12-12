#include <cstddef>
#include <string>

#include "core/base.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
Result<Repo> find_repo(const Git& git) {
  return git.run({"rev-parse", "--show-toplevel", "--git-dir"})
      .transform_error([](const Error& error) {
        if (error.message.starts_with("git rev-parse failed: fatal: not a git repository")) {
          return Error{Exit::usage, "not inside a git repository"};
        }
        return error;
      })
      .transform([&git](const std::string& out) {
        const std::size_t end = out.find('\n');
        return Repo{Git{git.program, out.substr(0, end)},
                    out.substr(end + 1, out.size() - end - 2)};
      });
}
}
