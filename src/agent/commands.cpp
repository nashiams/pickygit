#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>

#include "agent/answers.hpp"
#include "agent/commands.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
std::optional<AgentCommand> command_of(std::span<const std::string> args) {
  if (args.size() != 2 || args[0] != "show") {
    return std::nullopt;
  }
  return to_number(args[1]).transform(
      [&args](std::uint32_t n) { return AgentCommand{.verb = args[0], .n = n}; });
}

Result<std::string> run_command(Session& session, const AgentCommand& command) {
  const std::size_t commits = session.saved().plan.commits.size();
  if (command.n == 0 || command.n > commits) {
    return std::unexpected(Error{Exit::usage, "there is no commit " + std::to_string(command.n) +
                                                  ", the plan has " + std::to_string(commits)});
  }
  return commit_json(session, command.n - 1);
}
}
