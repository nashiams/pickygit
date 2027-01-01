#pragma once
#include <expected>
#include <filesystem>
#include <optional>
#include <system_error>

#include "app/folder.hpp"
namespace pickygit::app_detail {
using Locked = std::expected<Lock, std::error_code>;
std::optional<std::filesystem::path> config_folder();
Locked try_lock(const std::filesystem::path& path);
}
