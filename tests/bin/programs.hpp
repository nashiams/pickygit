#pragma once
#include <string>
#include <vector>

#include "fixture.hpp"

namespace pickygit {
struct Programs {
  std::string pickygit;
  std::string assert_probe;
  std::string unit;
  std::string missing_handle;
};
const Programs& programs(const std::vector<std::string>& given = {});
std::string bug_line(const std::string& expr, const std::string& file, int line);
Ran cut_file(Ran ran, const std::string& file);
}
