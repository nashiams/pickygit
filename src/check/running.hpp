#pragma once
#include <expected>
#include <memory>
#include <reproc++/reproc.hpp>
#include <string>
#include <system_error>
#include <vector>

#include "check/check.hpp"
namespace pickygit::check_detail {
using Launched = std::expected<std::shared_ptr<Running>, std::error_code>;
Launched launch(const std::vector<std::string>& args, reproc::options& options);
std::vector<int> processes();
}
