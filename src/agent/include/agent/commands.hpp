#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "core/base.hpp"
namespace pickygit {
class Session;
struct AgentCommand {
  std::string verb{};
  std::uint32_t n{};
};
std::optional<AgentCommand> command_of(std::span<const std::string> args);
Result<std::string> run_command(Session& session, const AgentCommand& command);
}
