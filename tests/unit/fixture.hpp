#pragma once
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
  std::string path_{};
};

class PathVariable {
 public:
  explicit PathVariable(const std::vector<std::string>& folders);
  PathVariable(const PathVariable&) = delete;
  PathVariable& operator=(const PathVariable&) = delete;
  ~PathVariable();

 private:
  std::vector<std::string> old_{};
};

struct Ran {
  int status{};
  std::string out{};
};

std::string through_file(std::string_view text);
bool posix();
void link_file(const std::string& target, const std::string& path);
std::string stat_error(const std::string& path);
Folder temp_folder();
Folder fixture(std::string_view name);
Ran run_git(const std::string& folder, const std::vector<std::string>& args,
            std::string_view input = {});
std::string relative_to_here(const std::string& folder);
Git git_in(const std::string& folder);
std::string fake_git(const std::string& folder, std::string_view stop);
void write_file(const std::string& path, std::string_view text);

template <class T>
std::string usage_error(const Result<T>& result) {
  if (result || result.error().exit != Exit::usage) {
    return "(not a usage error)";
  }
  return result.error().message;
}
}
