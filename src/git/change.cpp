#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "core/base.hpp"
#include "git/change.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
std::unexpected<Error> cannot_write(const Repo& repo, std::string_view name,
                                    const std::error_code& error) {
  return std::unexpected(Error{Exit::usage, "cannot write " + repo.git_dir + "/" +
                                                std::string(name) + ": " + error.message()});
}

std::string line(const std::string& out) { return out.substr(0, out.size() - 1); }

Result<void> copy_index(const Repo& repo) {
  const std::filesystem::path index = git_path(repo, "index");
  const std::filesystem::path files = git_path(repo, "pickygit/files.index");
  std::error_code error{};
  std::filesystem::create_directory(git_path(repo, "pickygit"), error);
  if (error) {
    return cannot_write(repo, "pickygit", error);
  }
  if (!std::filesystem::exists(index, error) && !error) {
    std::filesystem::remove(files, error);
  } else if (std::filesystem::copy_file(index, files,
                                        std::filesystem::copy_options::overwrite_existing, error)) {
    const std::filesystem::file_time_type stamp = std::filesystem::last_write_time(index, error);
    if (!error) {
      std::filesystem::last_write_time(files, stamp, error);
    }
  }
  if (error) {
    return cannot_write(repo, "pickygit/files.index", error);
  }
  return {};
}
}

Result<Uncommitted> read_change(const Repo& repo) {
  const std::u8string files = git_path(repo, "pickygit/files.index").u8string();
  const std::string index(files.begin(), files.end());
  Uncommitted change{};
  return copy_index(repo)
      .and_then([&] { return repo.git.run({"add", "-A"}, {}, index); })
      .and_then([&](const std::string&) { return repo.git.run({"write-tree"}, {}, index); })
      .and_then([&](const std::string& tree) {
        change.tree = line(tree);
        return repo.git.run({"rev-parse", "--verify", "HEAD"}).or_else([&](const Error&) {
          return repo.git.run({"hash-object", "-t", "tree", "--stdin"});
        });
      })
      .and_then([&](const std::string& base) {
        change.base = line(base);
        return repo.git.run({"-c",
                             "core.quotePath=false",
                             "-c",
                             "diff.suppressBlankEmpty=false",
                             "diff",
                             "--no-color",
                             "--no-ext-diff",
                             "--no-textconv",
                             "--binary",
                             "--full-index",
                             "--src-prefix=a/",
                             "--dst-prefix=b/",
                             "--submodule=short",
                             "--ignore-submodules=none",
                             "--histogram",
                             "--indent-heuristic",
                             "-U3",
                             "--inter-hunk-context=0",
                             "-M",
                             "-l1000",
                             "-O/dev/null",
                             change.base,
                             change.tree});
      })
      .and_then([&](std::string diff) {
        change.diff = std::move(diff);
        return repo.git.run({"branch", "--show-current"});
      })
      .transform([&](const std::string& branch) {
        if (!branch.empty()) {
          change.branch = line(branch);
        }
        return change;
      });
}
}
