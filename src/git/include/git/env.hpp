#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
namespace pickygit {
std::string variable(std::string_view name);
std::vector<std::filesystem::path> git_candidates();
std::function<void()> lend_terminal();
Result<std::filesystem::path> on_disk(std::string_view text);
}
