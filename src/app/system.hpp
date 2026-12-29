#pragma once
#include <expected>
#include <filesystem>
#include <optional>
#include <system_error>
namespace pickygit::app_detail {
std::optional<std::filesystem::path> config_folder();
std::expected<int, std::error_code> try_lock(const std::filesystem::path& path);
void unlock(int file);
}
