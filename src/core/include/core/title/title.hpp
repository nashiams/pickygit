#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct Logged {
  std::string subject{};
  std::vector<std::string> files{};
  bool operator==(const Logged&) const = default;
};
struct History {
  std::vector<Logged> commits{};
  bool commitlint{};
  std::string template_line{};
  bool operator==(const History&) const = default;
};
struct Style {
  bool conventional{};
  bool scoped{};
  bool capital{};
  std::map<std::string, std::map<std::string, std::uint32_t>> types{};
  std::map<std::string, std::string> scopes{};
  std::map<std::string, std::set<std::string>> folders{};
};
Style style_of(const History& history);
std::vector<std::string> drafts(std::span<const ChangedFile> files, std::span<const Slot> slots,
                                const Plan& planned, const Style& style);
}
