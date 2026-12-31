#pragma once
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
namespace pickygit {
std::string text_with(std::string_view old_text, std::span<const Hunk> hunks,
                      const std::vector<bool>& in);
}
