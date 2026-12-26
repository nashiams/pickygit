#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>

#include "core/title/history.hpp"
namespace pickygit {
struct Style {
  bool conventional{};
  bool scoped{};
  bool capital{};
  std::map<std::string, std::string> types{};
  std::map<std::string, std::pair<std::uint32_t, std::string>> scopes{};
};
Style style_of(const History& history);
}
