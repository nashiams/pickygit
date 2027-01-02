#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "fixture.hpp"

namespace pickygit {
struct Programs {
  std::string pickygit;
  std::string assert_probe;
  std::string bug_probe;
  std::string unit;
  std::string keys_probe;
  std::string missing_handle;
};
const Programs& programs(const std::vector<std::string>& given = {});
Ran pickygit_in(const std::string& folder, const std::vector<std::string>& args = {});
std::string bug_line(const std::string& expr, const std::string& file, int line);
Ran cut_file(Ran ran, const std::string& file);
std::string hex(std::string_view bytes);
std::vector<std::string> bug_probe_command(std::string_view out, std::string_view expr);
}
