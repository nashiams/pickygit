#pragma once
#include <string>
#include <vector>

#include "core/base.hpp"
#include "git/write/trees.hpp"
namespace pickygit {
class Session;
bool can_apply(const Session& planned);
std::vector<std::string> messages_of(const Session& planned);
std::vector<std::string> warnings_of(const Session& planned);
Result<void> still_planned(const Session& planned);
Result<std::vector<Draft>> write_drafts(const Session& planned);
}
