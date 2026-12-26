#include <cerrno>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <system_error>

#include "app/plan.hpp"
#include "core/base.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"
#include "git/repo.hpp"
#include "plan_file.hpp"
namespace pickygit::app_detail {
namespace {
bool written(const std::filesystem::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary);
  return static_cast<bool>(out << text << std::flush);
}
}

std::optional<SavedPlan> saved_plan(const Repo& repo, const Planned& planned) {
  const std::ifstream in(git_path(repo, "pickygit/plan.json"), std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  const SavedPlan saved = read_plan_json(text.str(), planned.files).value_or(SavedPlan{});
  if (saved.base != planned.base || saved.tree != planned.tree) {
    return std::nullopt;
  }
  return saved;
}

Result<void> save_plan(const Repo& repo, const Planned& planned) {
  const std::filesystem::path path = git_path(repo, "pickygit/plan.json");
  const std::filesystem::path temp = git_path(repo, "pickygit/plan.json.tmp");
  const std::string text = write_plan_json(planned.files, SavedPlan{.base = planned.base,
                                                                    .tree = planned.tree,
                                                                    .version = planned.version,
                                                                    .plan = planned.plan});
  std::error_code error;
  if (written(temp, text)) {
    std::filesystem::rename(temp, path, error);
  } else {
    error = std::error_code(errno, std::generic_category());
  }
  if (error) {
    std::error_code ignored;
    static_cast<void>(std::filesystem::remove(temp, ignored));
    return std::unexpected(Error{
        Exit::usage, "cannot write " + repo.git_dir + "/pickygit/plan.json: " + error.message()});
  }
  return {};
}
}
