#pragma once
#include <optional>
#include <span>
#include <string>
namespace pickygit {
std::optional<std::string> first_non_utf8(std::span<const std::string> paths);
}
