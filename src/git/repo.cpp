#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

#include "core/base.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
constexpr std::array<std::array<std::string_view, 2>, 7> markers{{
    {"MERGE_HEAD", "a merge is in progress"},
    {"rebase-merge", "a rebase is in progress"},
    {"rebase-apply/rebasing", "a rebase is in progress"},
    {"CHERRY_PICK_HEAD", "a cherry-pick is in progress"},
    {"REVERT_HEAD", "a revert is in progress"},
    {"rebase-apply/applying", "a git am is in progress"},
    {"BISECT_LOG", "a bisect is in progress"},
}};

Result<Repo> top_level(const Git& git) {
  return git.run({"rev-parse", "--show-toplevel"}).and_then([&git](const std::string& top) {
    return git.run({"rev-parse", "--git-dir"}).transform([&](const std::string& dir) {
      return Repo{Git{git.program, one_line(top)}, one_line(dir)};
    });
  });
}

Result<Repo> settled(const Repo& repo) {
  for (const auto& [marker, message] : markers) {
    std::error_code error{};
    if (std::filesystem::exists(git_path(repo, marker), error)) {
      return refuse(message);
    }
    if (error) {
      return refuse("cannot read " + repo.git_dir + "/" + std::string(marker) + ": " +
                    error.message());
    }
  }
  return repo.git.run({"ls-files", "-u", "-z"})
      .and_then([&repo](const std::string& unmerged) -> Result<Repo> {
        if (!unmerged.empty()) {
          return refuse("the index has unmerged files");
        }
        return repo;
      });
}
}

std::filesystem::path native(std::string_view text) {
  return {std::u8string(text.begin(), text.end())};
}

std::string utf8_text(const std::filesystem::path& path) {
  const std::u8string text = path.generic_u8string();
  return {text.begin(), text.end()};
}

Result<Repo> find_repo(const Git& git) {
  return git.run({"rev-parse", "--is-bare-repository"})
      .transform_error([](const Error& error) {
        if (error.message.starts_with("git rev-parse failed: fatal: not a git repository")) {
          return Error{Exit::usage, "not inside a git repository"};
        }
        return error;
      })
      .and_then([&git](const std::string& bare) -> Result<Repo> {
        if (bare == "true\n") {
          return refuse("the repository is bare");
        }
        return top_level(git);
      })
      .and_then([](const Repo& repo) { return settled(repo); });
}

std::filesystem::path git_path(const Repo& repo, std::string_view name) {
  return native(repo.git.folder) / native(repo.git_dir) / native(name);
}

Index logged(const Repo& repo, const std::string& index) {
  return {.file = index, .log = utf8_text(git_path(repo, "pickygit/git.log"))};
}
}
