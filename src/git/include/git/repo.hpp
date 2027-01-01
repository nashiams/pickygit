#pragma once
#include <filesystem>
#include <string>
#include <string_view>

#include "core/base.hpp"
#include "git/git.hpp"
namespace pickygit {
struct Repo {
  Git git{};
  std::string git_dir{};
};
Result<Repo> find_repo(const Git& git);
std::filesystem::path native(std::string_view text);
std::string utf8_text(const std::filesystem::path& path);
std::filesystem::path git_path(const Repo& repo, std::string_view name);
Index logged(const Repo& repo, const std::string& index = {});
}
