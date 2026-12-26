#pragma once
#include <span>
#include <string>
#include <vector>

#include "core/plan/plan.hpp"
#include "core/title/style.hpp"
namespace pickygit {
std::vector<std::string> drafts(std::span<const ChangedFile> files, const Plan& planned,
                                const Style& style);
}
