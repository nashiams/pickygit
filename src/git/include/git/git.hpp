#pragma once
#include <cstddef>
#include <expected>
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
struct GitCommand {
  std::vector<std::string> args{};
  std::vector<std::string> env{};
};
struct Git {
  std::string program{};
  std::string folder{};
  GitCommand command(const std::vector<std::string>& args, const std::string& index = {}) const;
  Result<std::string> run(const std::vector<std::string>& args, std::string_view input = {},
                          const Index& index = {}) const;
  Result<std::string> run_lent(const std::vector<std::string>& args) const;
  Result<std::vector<std::string>> exchange(const std::vector<std::string>& args,
                                            const std::vector<std::string>& requests,
                                            Answer answer) const;
  Result<void> edit(const std::string& file, std::size_t line) const;
};
inline std::unexpected<Error> refuse(std::string_view message) {
  return std::unexpected(Error{Exit::usage, std::string(message)});
}
constexpr auto one_line = [](const std::string& out) { return out.substr(0, out.size() - 1); };
Result<void> check_version(std::string_view out);
Result<Git> find_git(const std::string& folder);
}
