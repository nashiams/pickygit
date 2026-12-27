#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
namespace pickygit {
enum class Answer { object, attribute, line };
struct Index {
  std::string file{};
  std::string log{};
};
struct Git {
  std::string program{};
  std::string folder{};
  Result<std::string> run(const std::vector<std::string>& args, std::string_view input = {},
                          const Index& index = {}) const;
  Result<std::vector<std::string>> exchange(const std::vector<std::string>& args,
                                            const std::vector<std::string>& requests,
                                            Answer answer) const;
  Result<void> edit(const std::string& file, std::size_t line) const;
};
Result<void> check_version(std::string_view out);
Result<Git> find_git(const std::string& folder);
}
