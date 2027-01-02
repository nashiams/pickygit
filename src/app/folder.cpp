#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>

#include "app/folder.hpp"
#include "app/patiently.hpp"
#include "core/base.hpp"
#include "git/repo.hpp"
#include "system.hpp"
namespace pickygit {
namespace {
std::unexpected<Error> cannot(std::string_view verb, const SavedFolder& folder,
                              std::string_view file, const std::string& reason) {
  return std::unexpected(Error{Exit::usage, "cannot " + std::string(verb) + " " + folder.name +
                                                "/" + std::string(file) + ": " + reason});
}

Result<void> written(const SavedFolder& folder, std::string_view file,
                     const std::error_code& error) {
  if (error) {
    return cannot("write", folder, file, error.message());
  }
  return {};
}

std::error_code stream_error() {
  const std::error_code error(errno, std::generic_category());
  return error ? error : std::make_error_code(std::errc::io_error);
}

std::error_code write_text(const std::filesystem::path& path, const std::string& text,
                           std::ios::openmode mode) {
  std::ofstream out(path, std::ios::binary | mode);
  if (out << text << std::flush) {
    return {};
  }
  return stream_error();
}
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
    return std::unexpected(stream_error());
  }
  return text;
}

std::error_code replace_text(const std::filesystem::path& path, const std::string& text) {
  std::filesystem::path temp = path;
  temp += ".tmp";
  std::error_code error;
  static_cast<void>(std::filesystem::remove(temp, error));
  error = error ? error : write_text(temp, text, std::ios::out);
  if (!error) {
    static_cast<void>(patiently([&] {
      std::filesystem::rename(temp, path, error);
      return !error;
    }));
  }
  if (error) {
    std::error_code ignored;
    static_cast<void>(std::filesystem::remove(temp, ignored));
  }
  return error;
}

Result<void> SavedFolder::create() const {
  std::error_code error;
  std::filesystem::create_directory(path, error);
  if (error) {
    return std::unexpected(Error{Exit::usage, "cannot write " + name + ": " + error.message()});
  }
  return {};
}

Result<Lock> SavedFolder::hold(std::string_view file, const std::string& busy) const {
  const app_detail::Locked lock = app_detail::try_lock(path / file);
  if (!lock) {
    return cannot("write", *this, file, lock.error() ? lock.error().message() : busy);
  }
  return *lock;
}

Result<void> SavedFolder::locked(const std::function<Result<void>()>& work) const {
  return patiently([this] {
           return hold("plan.lock", "another pickygit is writing; try again when it's done");
         })
      .and_then([&work](const Lock&) { return work(); });
}

Result<std::string> SavedFolder::read(std::string_view file) const {
  return read_text(path / file).or_else([&](const std::error_code& error) -> Result<std::string> {
    return cannot("read", *this, file, error.message());
  });
}

Result<std::string> SavedFolder::read_or_empty(std::string_view file) const {
  std::error_code error;
  const std::filesystem::file_type found = std::filesystem::status(path / file, error).type();
  return found == std::filesystem::file_type::not_found ? std::string() : read(file);
}

Result<void> SavedFolder::replace(std::string_view file, const std::string& text) const {
  return written(*this, file, replace_text(path / file, text));
}

Result<void> SavedFolder::append(std::string_view file, const std::string& text) const {
  return written(*this, file, write_text(path / file, text, std::ios::app));
}

Result<void> SavedFolder::cut(std::string_view file, std::size_t size) const {
  std::error_code error;
  std::filesystem::resize_file(path / file, size, error);
  return written(*this, file, error);
}

Result<void> SavedFolder::remove(std::string_view file) const {
  std::error_code error;
  static_cast<void>(std::filesystem::remove(path / file, error));
  return written(*this, file, error);
}

SavedFolder SavedFolder::inside(const std::string& folder) const {
  return {.path = path / folder, .name = name + "/" + folder};
}

std::string SavedFolder::file(std::string_view file) const {
  const std::u8string text = (path / file).generic_u8string();
  return {text.begin(), text.end()};
}

SavedFolder saved_folder(const Repo& repo) {
  return SavedFolder{.path = git_path(repo, "pickygit"), .name = repo.git_dir + "/pickygit"};
}
}
