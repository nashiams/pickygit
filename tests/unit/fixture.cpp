#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <ostream>
#include <random>
#include <ranges>
#include <reproc++/drain.hpp>
#include <reproc++/reproc.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/git.hpp"

namespace pickygit {
namespace {
std::string utf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

std::filesystem::path native(const std::string& text) {
  return std::u8string(text.begin(), text.end());
}

char path_separator() { return std::filesystem::path::preferred_separator == '/' ? ':' : ';'; }

std::string new_temp_folder() {
  const std::filesystem::path path = std::filesystem::temp_directory_path() /
                                     ("pickygit-" + std::to_string(std::random_device{}()));
  CHECK(std::filesystem::create_directory(path));
  return utf8(path);
}

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void send(reproc::process& process, std::string_view input) {
  std::vector<std::uint8_t> bytes(input.size());
  std::ranges::transform(input, bytes.begin(),
                         [](char letter) { return static_cast<std::uint8_t>(letter); });
  if (!bytes.empty()) {
    const auto [written, error] = process.write(bytes.data(), bytes.size());
    CHECK(!error);
    CHECK(written == bytes.size());
  }
  CHECK(!process.close(reproc::stream::in));
}

void apply(const Setting& setting) {
  CHECK((setting.second ? set_environment(setting.first, *setting.second)
                        : remove_environment(setting.first)));
}

void set_denied(const std::string& path, std::filesystem::perms perms, bool denied) {
  std::error_code error{};
  std::filesystem::permissions(
      native(path), perms,
      denied ? std::filesystem::perm_options::remove : std::filesystem::perm_options::add, error);
  CHECK(!error);
}
}

std::string joined(const std::vector<std::string>& folders) {
  std::string text{};
  for (const std::string& folder : folders) {
    text += folder + path_separator();
  }
  if (!text.empty()) {
    text.pop_back();
  }
  return text;
}

bool posix() { return std::filesystem::path::preferred_separator == '/'; }

void link_file(const std::string& target, const std::string& path) {
  std::error_code error{};
  std::filesystem::create_symlink(native(target), native(path), error);
  CHECK(!error);
}

void link_folder(const std::string& target, const std::string& path) {
  if (posix()) {
    link_file(target, path);
    return;
  }
  const auto shown = [](const std::string& text) { return native(text).make_preferred().string(); };
  CHECK(run_program({"cmd", "/c", "mklink", "/J", shown(path), shown(target)}).status == 0);
}

void symlink_folder(const std::string& target, const std::string& path) {
  std::error_code error{};
  std::filesystem::create_directory_symlink(native(target), native(path), error);
  CHECK(!error);
}

std::string stat_error(const std::string& path) {
  std::error_code error{};
  static_cast<void>(std::filesystem::exists(native(path), error));
  return error.message();
}

std::string directory_error(const std::string& path) {
  std::error_code error{};
  static_cast<void>(std::filesystem::create_directory(native(path), error));
  return error.message();
}

std::string copy_error(const std::string& from, const std::string& to) {
  std::error_code error{};
  static_cast<void>(std::filesystem::copy_file(
      native(from), native(to), std::filesystem::copy_options::overwrite_existing, error));
  return error.message();
}

Folder::Folder(std::string path) : path_(std::move(path)) {}

Folder::Folder(Folder&& other) noexcept : path_(std::exchange(other.path_, {})) {}

Folder::~Folder() {
  std::error_code error{};
  if (!path_.empty()) {
    static_cast<void>(std::filesystem::remove_all(native(path_), error));
    release_freed_memory();
  }
}

const std::string& Folder::path() const { return path_; }

Variables::Variables(const std::vector<Setting>& settings) {
  for (const Setting& setting : settings) {
    old_.emplace_back(setting.first, environment(setting.first));
    apply(setting);
  }
}

Variables::~Variables() {
  for (const Setting& setting : old_) {
    apply(setting);
  }
}

Folder temp_folder() { return Folder(new_temp_folder()); }

Folder fixture(std::string_view name) {
  const std::string stream =
      read_file(std::filesystem::path("tests/fixtures/repos") / (std::string(name) + ".fi"));
  CHECK(!stream.empty());
  return fixture_from(stream);
}

Folder fixture_from(std::string_view stream) {
  Folder repo = temp_folder();
  CHECK(run_git(repo.path(), {"init", "-q"}).status == 0);
  CHECK(run_git(repo.path(), {"fast-import", "--quiet"}, stream).status == 0);
  const std::filesystem::path config = native(repo.path()) / ".git" / "config";
  write_file(utf8(config),
             read_file(config) +
                 "[filter \"lfs\"]\n\tprocess =\n\tclean =\n\tsmudge =\n\trequired = false\n");
  CHECK(run_git(repo.path(), {"checkout", "-q", "main"}).status == 0);
  if (run_git(repo.path(), {"rev-list", "--count", "main"}).out == "1\n") {
    CHECK(run_git(repo.path(), {"update-ref", "-d", "HEAD"}).status == 0);
    CHECK(run_git(repo.path(), {"read-tree", "--empty"}).status == 0);
  } else {
    CHECK(run_git(repo.path(), {"reset", "-q", "--mixed", "HEAD~1"}).status == 0);
  }
  return repo;
}

std::ostream& operator<<(std::ostream& stream, const Ran& ran) {
  return stream << "exit " << ran.status << ", stdout [" << ran.out << "], stderr [" << ran.err
                << "]";
}

Ran run_program(const std::vector<std::string>& command, const std::string& folder,
                std::string_view input, Full full) {
  reproc::options options{};
  options.redirect.in.type = reproc::redirect::pipe;
  options.redirect.out.type = reproc::redirect::pipe;
  options.redirect.err.type = reproc::redirect::pipe;
  if (full == Full::out) {
    options.redirect.out.type = reproc::redirect::path_;
    options.redirect.out.path = "/dev/full";
  }
  if (full == Full::err) {
    options.redirect.err.type = reproc::redirect::path_;
    options.redirect.err.path = "/dev/full";
  }
  options.working_directory = folder.c_str();
  reproc::process process{};
  CHECK(process.start(command, options) == std::error_code{});
  send(process, input);
  Ran ran{};
  CHECK(!reproc::drain(process, reproc::sink::string(ran.out), reproc::sink::string(ran.err)));
  const auto [status, error] = process.wait(reproc::infinite);
  CHECK(!error);
  ran.status = status;
  return ran;
}

Ran run_git(const std::string& folder, const std::vector<std::string>& args,
            std::string_view input) {
  std::vector<std::string> command{"git", "-c", "user.name=Pickygit", "-c",
                                   "user.email=pickygit@example.com"};
  command.insert(command.end(), args.begin(), args.end());
  return run_program(command, folder, input);
}

std::string relative_to_here(const std::string& folder) {
  return utf8(std::filesystem::relative(native(folder)));
}

Git git_in(const std::string& folder) {
  CHECK(set_environment("GIT_TEST_DISALLOW_ABBREVIATED_OPTIONS", "1"));
  const Result<Git> git = find_git(folder);
  REQUIRE(git);
  return *git;
}

std::string fake_git(const std::string& folder, std::string_view stop) {
  const std::string path = folder + "/git";
  const std::string fatal = "fatal: the test stops " + std::string(stop);
  make_script(path, "#!/bin/sh\ncase \" $* \" in *\" " + std::string(stop) + " \"*)\n  echo '" +
                        fatal + "' >&2\n  exit 128 ;;\nesac\nexec '" + git_in(folder).program +
                        "' \"$@\"\n");
  return path;
}

void make_script(const std::string& path, std::string_view text) {
  write_file(path, text);
  std::error_code error{};
  std::filesystem::permissions(native(path), std::filesystem::perms::owner_exec,
                               std::filesystem::perm_options::add, error);
  CHECK(!error);
}

void write_file(const std::string& path, std::string_view text) {
  const std::filesystem::path file = native(path);
  std::error_code error{};
  std::filesystem::create_directories(file.parent_path(), error);
  std::ofstream out(file, std::ios::binary);
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
  CHECK(out.good());
}

void remove_file(const std::string& path) {
  std::error_code error{};
  CHECK(std::filesystem::remove(native(path), error));
}

void move_file(const std::string& from, const std::string& to) {
  std::error_code error;
  std::filesystem::rename(native(from), native(to), error);
  CHECK(!error);
}

std::string file_text(const std::string& path) { return read_file(native(path)); }

void set_read_only(const std::string& path, bool read_only) {
  set_denied(path,
             std::filesystem::perms::owner_write | std::filesystem::perms::group_write |
                 std::filesystem::perms::others_write,
             read_only);
}

void set_write_only(const std::string& path, bool write_only) {
  set_denied(path,
             std::filesystem::perms::owner_read | std::filesystem::perms::group_read |
                 std::filesystem::perms::others_read,
             write_only);
}

bool path_exists(const std::string& path) {
  std::error_code error;
  return std::filesystem::exists(native(path), error);
}

bool holds_non_utf8_names() {
  if (!posix()) {
    return false;
  }
  std::error_code error{};
  const std::filesystem::path name =
      std::filesystem::temp_directory_path(error) /
      native("pickygit-" + std::to_string(std::random_device{}()) + "-caf" + '\xFF' + "e");
  const bool held = std::ofstream(name).good();
  static_cast<void>(std::filesystem::remove(name, error));
  return held;
}

std::vector<std::string> path_without_git() {
  std::vector<std::string> kept;
  for (const auto part : std::views::split(environment("PATH").value_or(""), path_separator())) {
    const std::filesystem::path folder = native(std::string(part.begin(), part.end()));
    std::error_code error;
    if (!std::filesystem::is_regular_file(folder / "git", error) &&
        !std::filesystem::is_regular_file(folder / "git.exe", error)) {
      kept.push_back(utf8(folder));
    }
  }
  return kept;
}

std::vector<std::string> names_in(const std::string& folder) {
  std::vector<std::string> names;
  std::error_code error;
  for (const std::filesystem::directory_entry& entry :
       std::filesystem::directory_iterator(native(folder), error)) {
    names.push_back(utf8(entry.path().filename()));
  }
  CHECK(!error);
  std::ranges::sort(names);
  return names;
}

std::vector<std::string> entries_in(const std::string& folder) {
  const std::filesystem::path top = native(folder);
  std::vector<std::string> entries{};
  for (const std::filesystem::directory_entry& entry :
       std::filesystem::recursive_directory_iterator(top)) {
    const std::filesystem::file_status found = entry.symlink_status();
    const std::u8string name = entry.path().lexically_relative(top).generic_u8string();
    const std::string text(name.begin(), name.end());
    if (is_regular_file(found)) {
      entries.push_back(text + "=" + read_file(entry.path()));
    } else {
      entries.push_back(text + (is_directory(found) ? "/" : "@"));
    }
  }
  std::ranges::sort(entries);
  return entries;
}

std::string unnumbered(std::string text) {
  const std::string_view kept = "files.";
  const std::size_t at = text.find(kept);
  if (at != std::string::npos) {
    const std::size_t from = at + kept.size();
    const std::size_t to = std::min(text.find_first_not_of("0123456789", from), text.size());
    text.erase(from, to > from ? to - from + 1 : 0);
  }
  return text;
}

std::int64_t file_time(const std::string& path) {
  std::error_code error{};
  const std::filesystem::file_time_type time =
      std::filesystem::last_write_time(native(path), error);
  CHECK(!error);
  return std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count();
}

void set_file_time(const std::string& path, std::int64_t seconds) {
  std::error_code error{};
  std::filesystem::last_write_time(
      native(path), std::filesystem::file_time_type(std::chrono::seconds(seconds)), error);
  CHECK(!error);
}
}
