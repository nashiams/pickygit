#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/base.hpp"
#include "git/git.hpp"
namespace pickygit {
class Folder {
 public:
  explicit Folder(std::string path);
  Folder(Folder&& other) noexcept;
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  Folder& operator=(Folder&&) = delete;
  ~Folder();
  [[nodiscard]] const std::string& path() const;

 private:
  std::string path_;
};

class PathVariable {
 public:
  explicit PathVariable(const std::vector<std::string>& folders);
  PathVariable(const PathVariable&) = delete;
  PathVariable& operator=(const PathVariable&) = delete;
  ~PathVariable();

 private:
  std::vector<std::string> old_;
};

struct Ran {
  int status{};
  std::string out{};
};

Folder temp_folder();
Folder fixture(std::string_view name);
Ran run_git(const std::string& folder, const std::vector<std::string>& args,
            std::string_view input = {});
std::string relative_to_here(const std::string& folder);
Git git_in(const std::string& folder);
void write_file(const std::string& path, std::string_view text);
void remove_file(const std::string& path);
void move_file(const std::string& from, const std::string& to);
std::string file_text(const std::string& path);
std::vector<std::string> names_in(const std::string& folder);
std::int64_t file_time(const std::string& path);
void set_file_time(const std::string& path, std::int64_t seconds);

template <class T>
std::string usage_error(const Result<T>& result) {
  if (result || result.error().exit != Exit::usage) {
    return "(not a usage error)";
  }
  return result.error().message;
}
}
