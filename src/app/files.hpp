#pragma once
#include <expected>
#include <filesystem>
#include <string>
#include <system_error>
namespace pickygit::app_detail {
std::error_code stream_error();
std::error_code replaced(const std::filesystem::path& path, const std::string& text);
std::expected<std::string, std::error_code> read_text(const std::filesystem::path& path);
}
