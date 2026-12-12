#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
namespace pickygit {
struct Git {
  std::string program{};
  std::string folder{};
  Result<std::string> run(const std::vector<std::string>& args, std::string_view input = {},
                          const std::string& index = {}) const;
};
Result<void> check_version(std::string_view out);
Result<Git> find_git(const std::string& folder);
}
