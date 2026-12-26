#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <ranges>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "core/diff/utf8.hpp"
#include "core/title/history.hpp"
#include "git/change.hpp"
#include "git/history.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
constexpr auto commitlint_names = std::to_array<std::string_view>(
    {".commitlintrc", ".commitlintrc.json", ".commitlintrc.yaml", ".commitlintrc.yml",
     ".commitlintrc.js", ".commitlintrc.cjs", ".commitlintrc.mjs", ".commitlintrc.ts",
     ".commitlintrc.cts", ".commitlintrc.mts", "commitlint.config.js", "commitlint.config.cjs",
     "commitlint.config.mjs", "commitlint.config.ts", "commitlint.config.cts",
     "commitlint.config.mts"});

std::filesystem::path native(std::string_view text) {
  return {std::u8string(text.begin(), text.end())};
}

std::vector<Logged> logged(std::string_view out) {
  std::vector<Logged> commits;
  for (const auto part : std::views::split(out, '\x01') | std::views::drop(1)) {
    const std::string_view record(part.begin(), part.end());
    const std::size_t end = record.find('\0');
    Logged& commit = commits.emplace_back(
        Logged{.subject = escape_non_utf8(record.substr(0, end)), .files = {}});
    for (const auto path :
         std::views::split(record.substr(std::min(end + 2, record.size())), '\0')) {
      if (!path.empty()) {
        commit.files.emplace_back(path.begin(), path.end());
      }
    }
  }
  return commits;
}

std::string template_line(const std::string& top, std::string_view configured) {
  const std::ifstream in(native(top) / native(configured.substr(0, configured.find('\n'))),
                         std::ios::binary);
  std::ostringstream read;
  read << in.rdbuf();
  const std::string text = read.str();
  for (const auto line : std::views::split(text, '\n')) {
    if (!std::string_view(line.begin(), line.end()).starts_with('#')) {
      return {line.begin(), line.end()};
    }
  }
  return {};
}
}

bool history_detail::names_commitlint(std::string_view names) {
  return std::ranges::any_of(std::views::split(names, '\0'), [](const auto name) {
    return std::ranges::find(commitlint_names, std::string_view(name.begin(), name.end())) !=
           commitlint_names.end();
  });
}

Result<History> read_history(const Repo& repo, const Uncommitted& change) {
  History history{};
  return repo.git.run({"ls-tree", "-z", "--name-only", change.tree})
      .and_then([&](const std::string& names) {
        history.commitlint = history_detail::names_commitlint(names);
        return repo.git.run({"config", "--type=path", "--default=", "--get", "commit.template"});
      })
      .and_then([&](const std::string& configured) {
        history.template_line = template_line(repo.git.folder, configured);
        return repo.git.run({"-c", "log.showRoot=true", "log", "-n", "300", "--no-merges", "-z",
                             "--no-show-signature", "--no-color", "--no-ext-diff",
                             "--encoding=UTF-8", "--no-renames", "--no-relative", "-O/dev/null",
                             "--ignore-submodules=none", "--name-only", "--format=%x01%s",
                             change.base});
      })
      .transform([&](const std::string& out) {
        history.commits = logged(out);
        return history;
      });
}
}
