#include <cerrno>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <system_error>

#include "app/editor.hpp"
#include "core/base.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
Result<void> edit_file(const Repo& repo, const std::string& path, std::size_t line) {
  return repo.git.edit(repo.git.folder + "/" + path, line);
}

Result<std::string> edit_message(const Repo& repo, const std::string& message) {
  const std::filesystem::path file = git_path(repo, "pickygit/COMMIT_EDITMSG");
  std::ofstream out(file, std::ios::binary);
  out << message << '\n';
  out.close();
  if (!out) {
    return std::unexpected(
        Error{Exit::usage, "cannot write " + repo.git_dir + "/pickygit/COMMIT_EDITMSG: " +
                               std::error_code(errno, std::generic_category()).message()});
  }
  const std::u8string name = file.generic_u8string();
  return repo.git.edit(std::string(name.begin(), name.end()), 1)
      .and_then([&repo, &file] {
        std::ifstream in(file, std::ios::binary);
        return repo.git.run({"stripspace"}, std::string{std::istreambuf_iterator<char>(in),
                                                        std::istreambuf_iterator<char>()});
      })
      .and_then([&message](const std::string& text) -> Result<std::string> {
        const std::string edited = text.substr(0, text.find_last_not_of('\n') + 1);
        if (edited == message) {
          return std::unexpected(Error{Exit::usage, "title unchanged"});
        }
        return edited;
      });
}
}
