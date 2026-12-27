#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
namespace pickygit {
std::string variable(std::string_view name);
bool set_variable(std::string_view name, const std::string& value);
bool remove_variable(std::string_view name);
std::vector<std::filesystem::path> git_candidates();
}
