#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <system_error>

#include "app/editor.hpp"
#include "core/base.hpp"
#include "core/diff/utf8.hpp"
#include "files.hpp"
#include "git/env.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
Result<std::string> stripped(const Repo& repo, const std::string& message) {
  return repo.git.run({"stripspace"}, message).transform([](const std::string& text) {
    return text.substr(0, text.find_last_not_of('\n') + 1);
  });
}
}

bool dumb_terminal() { return variable("TERM") == "dumb"; }

Result<void> edit_file(const Repo& repo, const std::string& path, std::size_t line) {
  return repo.git.edit(repo.git.folder + "/" + path, line);
}

Result<std::string> edit_message(const Repo& repo, const std::string& message) {
  const std::filesystem::path file = git_path(repo, "pickygit/COMMIT_EDITMSG");
  const std::string shown = repo.git_dir + "/pickygit/COMMIT_EDITMSG: ";
  const std::error_code error = app_detail::replaced(file, message + '\n');
  if (error) {
    return std::unexpected(Error{Exit::usage, "cannot write " + shown + error.message()});
  }
  const std::u8string name = file.generic_u8string();
  return repo.git.edit(std::string(name.begin(), name.end()), 1)
      .and_then([&file, &shown] {
        return app_detail::read_text(file).transform_error([&shown](const std::error_code& failed) {
          return Error{Exit::usage, "cannot read " + shown + failed.message()};
        });
      })
      .and_then([&repo](const std::string& text) { return stripped(repo, text); })
      .and_then([&repo, &message](const std::string& edited) -> Result<std::string> {
        const bool same = stripped(repo, message) == edited;
        if (same || escape_non_utf8(edited) != edited) {
          return std::unexpected(
              Error{Exit::usage, same ? "title unchanged" : "the message is not UTF-8"});
        }
        return edited;
      });
}
}
