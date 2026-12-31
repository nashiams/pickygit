#pragma once
#include <cstddef>
#include <expected>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <system_error>

#include "core/base.hpp"
namespace pickygit {
struct Repo;
struct SavedFolder {
  std::filesystem::path path{};
  std::string name{};
  Result<void> create() const;
  Result<void> locked(const std::function<Result<void>()>& work) const;
  Result<std::string> read(std::string_view file) const;
  Result<std::string> read_or_empty(std::string_view file) const;
  Result<void> replace(std::string_view file, const std::string& text) const;
  Result<void> append(std::string_view file, const std::string& text) const;
  Result<void> cut(std::string_view file, std::size_t size) const;
};
SavedFolder saved_folder(const Repo& repo);
std::expected<std::string, std::error_code> read_text(const std::filesystem::path& path);
std::error_code replace_text(const std::filesystem::path& path, const std::string& text);
}
