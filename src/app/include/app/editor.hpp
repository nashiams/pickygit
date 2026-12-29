#pragma once
#include <cstddef>
#include <string>

#include "core/base.hpp"
namespace pickygit {
struct Repo;
bool dumb_terminal();
Result<void> edit_file(const Repo& repo, const std::string& path, std::size_t line);
Result<std::string> edit_message(const Repo& repo, const std::string& message);
}
