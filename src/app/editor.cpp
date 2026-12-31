#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

#include "app/editor.hpp"
#include "app/folder.hpp"
#include "core/base.hpp"
#include "core/diff/utf8.hpp"
#include "git/env.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
constexpr std::string_view message_file = "COMMIT_EDITMSG";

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
  const SavedFolder folder = saved_folder(repo);
  const std::u8string name = (folder.path / message_file).generic_u8string();
  return folder.replace(message_file, message + '\n')
      .and_then([&] { return repo.git.edit(std::string(name.begin(), name.end()), 1); })
      .and_then([&folder] { return folder.read(message_file); })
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
