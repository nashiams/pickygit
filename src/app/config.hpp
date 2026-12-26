#pragma once
#include <filesystem>
#include <optional>
namespace pickygit::app_detail {
std::optional<std::filesystem::path> config_folder();
}
