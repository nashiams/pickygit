#pragma once
#include <cstdint>
#include <nlohmann/json_fwd.hpp>
#include <span>
#include <string>

#include "core/plan/problems.hpp"
namespace pickygit {
class Session;
Problems problems_of(const Session& session);
nlohmann::ordered_json order_json(std::span<const OutOfOrder> broken);
nlohmann::ordered_json problems_json(const Problems& found);
nlohmann::ordered_json commits_json(const Session& session, const Problems& found);
std::string commit_json(const Session& session, std::uint32_t commit);
std::string step_json(const Session& session, const nlohmann::ordered_json& told);
}
