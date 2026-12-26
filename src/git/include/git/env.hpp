#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace pickygit {
using Environment = std::vector<std::pair<std::string, std::string>>;
Environment own_environment();
bool same_name(std::string_view one, std::string_view other);
std::vector<std::filesystem::path> git_candidates();
}
