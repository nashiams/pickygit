#pragma once
#include <optional>
#include <span>
#include <string>
#include <string_view>
namespace pickygit {
std::string escape_non_utf8(std::string_view text);
std::optional<std::string> first_non_utf8(std::span<const std::string> paths);
}
