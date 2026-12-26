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
#include "files.hpp"
#include "git/repo.hpp"
#include "plan_file.hpp"
namespace pickygit::app_detail {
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
  const std::string text = write_plan_json(planned.files, SavedPlan{.base = planned.base,
                                                                    .tree = planned.tree,
                                                                    .version = planned.version,
                                                                    .plan = planned.plan});
  const std::error_code error = replaced(git_path(repo, "pickygit/plan.json"), text);
  if (error) {
    return std::unexpected(Error{
        Exit::usage, "cannot write " + repo.git_dir + "/pickygit/plan.json: " + error.message()});
  }
  return {};
}
}
