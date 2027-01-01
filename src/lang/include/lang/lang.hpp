#pragma once
#include <optional>
#include <string_view>

#include "core/plan/plan.hpp"
namespace pickygit {
std::optional<Language> language_of(std::string_view path);
}
