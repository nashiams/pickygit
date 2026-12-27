#pragma once
#include <span>
#include <vector>

#include "core/plan/plan.hpp"
#include "tui/tui.hpp"
namespace pickygit::tui_detail {
std::vector<FileRow> tree_of(std::span<const ChangedFile> files, const Plan& planned);
}
