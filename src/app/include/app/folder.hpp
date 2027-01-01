#pragma once
#include <cstddef>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

#include "core/base.hpp"
namespace pickygit {
struct Repo;
using Lock = std::shared_ptr<void>;
inline constexpr std::string_view message_file = "COMMIT_EDITMSG";
struct SavedFolder {
  std::filesystem::path path{};
  std::string name{};
  Result<void> create() const;
  Result<Lock> hold(std::string_view file, const std::string& busy) const;
  Result<void> locked(const std::function<Result<void>()>& work) const;
  Result<std::string> read(std::string_view file) const;
  Result<std::string> read_or_empty(std::string_view file) const;
  Result<void> replace(std::string_view file, const std::string& text) const;
  Result<void> append(std::string_view file, const std::string& text) const;
  Result<void> cut(std::string_view file, std::size_t size) const;
  Result<void> remove(std::string_view file) const;
  SavedFolder inside(const std::string& folder) const;
  std::string file(std::string_view file) const;
};
SavedFolder saved_folder(const Repo& repo);
Result<std::filesystem::path> cache_folder();
std::expected<std::string, std::error_code> read_text(const std::filesystem::path& path);
std::error_code replace_text(const std::filesystem::path& path, const std::string& text);
}
