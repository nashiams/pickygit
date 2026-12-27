#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <ostream>
#include <string>
#include <system_error>

#include "files.hpp"
namespace pickygit::app_detail {
namespace {
bool written(const std::filesystem::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary);
  return static_cast<bool>(out << text << std::flush);
}
}

std::error_code replaced(const std::filesystem::path& path, const std::string& text) {
  std::filesystem::path temp = path;
  temp += ".tmp";
  std::error_code error;
  static_cast<void>(std::filesystem::remove(temp, error));
  if (error) {
    return error;
  }
  if (written(temp, text)) {
    std::filesystem::rename(temp, path, error);
  } else {
    error = std::error_code(errno, std::generic_category());
  }
  if (error) {
    std::error_code ignored;
    static_cast<void>(std::filesystem::remove(temp, ignored));
  }
  return error;
}

std::expected<std::string, std::error_code> read_text(const std::filesystem::path& path) {
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  if (error) {
    return std::unexpected(error);
  }
  std::string text(static_cast<std::size_t>(size), '\0');
  std::ifstream in(path, std::ios::binary);
  if (!in.read(text.data(), static_cast<std::streamsize>(size))) {
    return std::unexpected(std::error_code(errno, std::generic_category()));
  }
  return text;
}
}
