#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/base.hpp"
namespace pickygit {
class Session;
struct AgentCommand {
  std::string verb{};
  std::uint32_t n{};
  bool fresh{};
  std::vector<std::string> words{};
};
std::optional<AgentCommand> command_of(std::span<const std::string> args);
Result<void> looked(const Session& session);
Result<std::string> run_command(Session& session, const AgentCommand& command);
}
