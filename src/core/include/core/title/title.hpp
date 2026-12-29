#pragma once
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>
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
  std::map<std::string, std::string> types{};
  std::map<std::string, std::pair<std::uint32_t, std::string>> scopes{};
};
Style style_of(const History& history);
std::vector<std::string> drafts(std::span<const ChangedFile> files,
                                std::span<const std::vector<Holding>> held, const Style& style);
}
