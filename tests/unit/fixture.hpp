#pragma once
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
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

using Setting = std::pair<std::string, std::optional<std::string>>;

class Variables {
 public:
  explicit Variables(const std::vector<Setting>& settings);
  Variables(const Variables&) = delete;
  Variables& operator=(const Variables&) = delete;
  ~Variables();

 private:
  std::vector<Setting> old_{};
};

enum class Full { none, out, err };

struct Ran {
  int status{};
  std::string out{};
  std::string err{};
  bool operator==(const Ran&) const = default;
};
std::ostream& operator<<(std::ostream& stream, const Ran& ran);

void release_freed_memory();
std::string joined(const std::vector<std::string>& folders);
bool posix();
void link_file(const std::string& target, const std::string& path);
void link_folder(const std::string& target, const std::string& path);
void symlink_folder(const std::string& target, const std::string& path);
std::string stat_error(const std::string& path);
std::string directory_error(const std::string& path);
std::string copy_error(const std::string& from, const std::string& to);
Folder temp_folder();
Folder fixture(std::string_view name);
Folder fixture_from(std::string_view stream);
Ran run_program(const std::vector<std::string>& command, const std::string& folder = ".",
                std::string_view input = {}, Full full = Full::none);
Ran run_git(const std::string& folder, const std::vector<std::string>& args,
            std::string_view input = {});
std::string relative_to_here(const std::string& folder);
Git git_in(const std::string& folder);
std::string fake_git(const std::string& folder, std::string_view stop);
void make_script(const std::string& path, std::string_view text);
void write_file(const std::string& path, std::string_view text);
void remove_file(const std::string& path);
void move_file(const std::string& from, const std::string& to);
std::string file_text(const std::string& path);
void set_read_only(const std::string& path, bool read_only);
void set_write_only(const std::string& path, bool write_only);
bool path_exists(const std::string& path);
bool holds_non_utf8_names();
std::vector<std::string> path_without_git();
std::optional<std::string> environment(const std::string& name);
bool set_environment(const std::string& name, const std::string& value);
bool remove_environment(const std::string& name);
int hold(const std::string& path);
bool let_go(int file);
std::vector<std::string> names_in(const std::string& folder);
std::vector<std::string> entries_in(const std::string& folder);
std::string unnumbered(std::string text);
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
