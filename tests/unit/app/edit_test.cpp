#include <doctest/doctest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/editor.hpp"
#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
std::string slashed(std::string path) {
  std::ranges::replace(path, '\\', '/');
  return path;
}

Repo repo_in(const std::string& folder) {
  const Result<Repo> repo = find_repo(git_in(folder));
  REQUIRE(repo);
  return repo.value_or(Repo{});
}

struct Editing {
  Folder repo = real_change("flask", "514fc6b3e8..7203feabf7");
  Folder tools = temp_folder();
  Repo found = repo_in(repo.path());
  std::string report = slashed(tools.path()) + "/report";

  [[nodiscard]] std::string editor(const std::string& name, const std::string& body) const {
    const std::string path = slashed(tools.path()) + "/my editors/" + name;
    make_script(path, "#!/bin/sh\n" + body);
    return "'" + path + "'";
  }

  [[nodiscard]] std::string reporting() const {
    return "printf '%s\\n' \"$@\" > '" + report + "'\n";
  }
};

std::string lines(const std::vector<std::string>& words) {
  std::string text{};
  for (const std::string& word : words) {
    text += word + "\n";
  }
  return text;
}
}

TEST_CASE("e runs git's editor on the file at its line, on the terminal, and waits for it") {
  const Editing editing;
  const std::string editor =
      editing.editor("vim", "sleep 0.2\nprintf '%100000s' ''\n" + editing.reporting());
  const Variables set({{"GIT_EDITOR", editor}});
  CHECK(edit_file(editing.found, "a folder/some file.txt", 2));
  CHECK(file_text(editing.report) ==
        lines({"+2", "--", editing.found.git.folder + "/a folder/some file.txt"}));
}

TEST_CASE("e gives the line in the form lazygit's presets use, and other editors get the file") {
  const Editing editing;
  const std::string file = editing.found.git.folder + "/a folder/some file.txt";
  const std::string at = file + ":7";
  const std::vector<std::string> plus{"+7", "--", file};
  const std::vector<std::string> colon{"--", at};
  const std::vector<std::pair<std::string, std::vector<std::string>>> forms{
      {"vi", plus},
      {"vim", plus},
      {"nvim", plus},
      {"lvim", plus},
      {"emacs", plus},
      {"nano", plus},
      {"kak", plus},
      {"bbedit", plus},
      {"micro", {"+7", file}},
      {"helix", colon},
      {"hx", colon},
      {"subl", colon},
      {"zed", colon},
      {"code", {"--goto", "--", at}},
      {"Code.exe", {"--goto", "--", at}},
      {"xed", {"--line", "7", "--", file}},
      {"notepad", {file}},
      {"emacsclient", {file}},
  };
  for (const auto& [name, args] : forms) {
    CAPTURE(name);
    const Variables set({{"GIT_EDITOR", editing.editor(name, editing.reporting())}});
    CHECK(edit_file(editing.found, "a folder/some file.txt", 7));
    CHECK(file_text(editing.report) == lines(args));
  }
}

TEST_CASE("the editor's name follows the last slash or backslash and ends before the last dot") {
  const Editing editing;
  const std::string file = editing.found.git.folder + "/a folder/some file.txt";
  static_cast<void>(editing.editor("nvim.sh", editing.reporting()));
  static_cast<void>(editing.editor("code", editing.reporting()));
  make_script(slashed(editing.tools.path()) + "/micro", "#!/bin/sh\n" + editing.reporting());
  const std::string spaced = slashed(editing.tools.path()) + "/my editors/";
  const std::string backslashed = spaced + "back\\vim";
  make_script(posix() ? backslashed : spaced + "back/vim", "#!/bin/sh\n" + editing.reporting());
  const std::vector<std::pair<std::string, std::vector<std::string>>> editors{
      {"'" + backslashed + "'", {"+7", "--", file}},
      {"\"" + spaced + "nvim.sh\" -u NONE", {"-u", "NONE", "+7", "--", file}},
      {"'" + spaced + "code' --wait", {"--wait", "--goto", "--", file + ":7"}},
      {slashed(editing.tools.path()) + "/micro -q", {"-q", "+7", file}},
  };
  for (const auto& [editor, args] : editors) {
    CAPTURE(editor);
    const Variables set({{"GIT_EDITOR", editor}});
    CHECK(edit_file(editing.found, "a folder/some file.txt", 7));
    CHECK(file_text(editing.report) == lines(args));
  }
}

TEST_CASE("the editor sees the user's own LANGUAGE, never the LANGUAGE=C that pickygit gives git") {
  const Editing editing;
  const std::string editor =
      editing.editor("vim", "printf '%s\\n' \"${LANGUAGE-unset}\" > '" + editing.report + "'\n");
  for (const std::optional<std::string>& language :
       std::vector<std::optional<std::string>>{std::nullopt, "de"}) {
    const Variables set({{"GIT_EDITOR", editor}, {"LANGUAGE", language}});
    CHECK(edit_file(editing.found, "a folder/some file.txt", 1));
    CHECK(file_text(editing.report) == language.value_or("unset") + "\n");
  }
}

TEST_CASE("an editor's exit code and a missing editor come back as the message") {
  const Editing editing;
  const std::vector<std::pair<std::string, std::string>> editors{
      {editing.editor("vim", "exit 3\n"), "the editor ended with exit 3"},
      {editing.editor("nano", "exit 0\n"), "(not a usage error)"},
      {":", "(not a usage error)"},
      {"no-such-editor-here", "the editor ended with exit 128"},
      {"'" + slashed(editing.tools.path()) + "/my editors/missing'",
       "the editor ended with exit 127"},
  };
  for (const auto& [editor, message] : editors) {
    CAPTURE(editor);
    const Variables set({{"GIT_EDITOR", editor}});
    CHECK(usage_error(edit_file(editing.found, "a folder/some file.txt", 1)) == message);
  }
}

TEST_CASE("an editor setting that is not utf-8 is a usage error on every system") {
  const Editing editing;
  const Variables set(
      {{"GIT_EDITOR", std::nullopt}, {"VISUAL", std::nullopt}, {"EDITOR", std::nullopt}});
  const std::string config = editing.repo.path() + "/.git/config";
  write_file(config, file_text(config) +
                         "[core]\n\teditor = no\xe9"
                         "ditor\n");
  const std::string expected =
      posix() ? "the editor ended with exit 128" : "git pickygit-edit failed: ";
  const std::string message = usage_error(edit_file(editing.found, "a folder/some file.txt", 1));
  CHECK(message.substr(0, expected.size()) == expected);
}

TEST_CASE("an empty editor setting, or none on a dumb terminal, says git has no editor") {
  const Editing editing;
  const Variables set({{"GIT_EDITOR", std::nullopt},
                       {"VISUAL", std::nullopt},
                       {"EDITOR", std::nullopt},
                       {"TERM", "dumb"},
                       {"GIT_CONFIG_NOSYSTEM", "1"},
                       {"GIT_CONFIG_GLOBAL", editing.tools.path() + "/no config"}});
  const std::string config = editing.repo.path() + "/.git/config";
  const std::string kept = file_text(config);
  CHECK(usage_error(edit_file(editing.found, "a folder/some file.txt", 1)) ==
        "git has no editor set");
  write_file(config, kept + "[core]\n\teditor =\n");
  CHECK(usage_error(edit_file(editing.found, "a folder/some file.txt", 1)) ==
        "git has no editor set");
  write_file(config, kept + "[core]\n\teditor = " + editing.editor("vim", "exit 0\n") + "\n");
  CHECK(edit_file(editing.found, "a folder/some file.txt", 1));
}

TEST_CASE("R edits the message in COMMIT_EDITMSG and returns it cleaned as git cleans it") {
  const Editing editing;
  write_file(editing.repo.path() + "/.git/pickygit/COMMIT_EDITMSG", "an old message\n");
  const Variables set(
      {{"GIT_EDITOR",
        editing.editor("vim",
                       editing.reporting() +
                           "printf '  new title  \\r\\n\\r\\n\\r\\nbody\\t\\n\\n' > \"$3\"\n")}});
  CHECK(edit_message(editing.found, "fix: old title\n\nold body") == "  new title\n\nbody");
  CHECK(file_text(editing.report) ==
        lines({"+1", "--", editing.found.git.folder + "/.git/pickygit/COMMIT_EDITMSG"}));
}

TEST_CASE("R keeps no message when the editor leaves it as it was or fails") {
  const Editing editing;
  write_file(editing.repo.path() + "/.git/pickygit/COMMIT_EDITMSG", "");
  const std::vector<std::pair<std::string, std::string>> editors{
      {"exit 0\n", "title unchanged"},
      {"exit 130\n", "title unchanged"},
      {"printf '\\n\\n' >> \"$3\"\n", "title unchanged"},
      {"printf 'new\\n' > \"$3\"\nexit 3\n", "the editor ended with exit 3"},
      {"printf 'fix: caf\\351\\n' > \"$3\"\n", "the message is not UTF-8"},
      {"printf 'new\\n' > \"$3\"\n", "(not a usage error)"},
      {"printf 'new\\n' > \"$3\"\nexit 130\n", "(not a usage error)"},
      {"printf 'new\\n' > \"$3\"\nexit 131\n", "(not a usage error)"},
  };
  for (const auto& [body, message] : editors) {
    CAPTURE(body);
    const Variables set({{"GIT_EDITOR", editing.editor("vim", body)}});
    for (const std::string before : {"fix: title\n\nbody", "fix: title  \n\n\nbody\n"}) {
      CHECK(usage_error(edit_message(editing.found, before)) == message);
    }
  }
  const Variables set({{"GIT_EDITOR", editing.editor("vim", ": > \"$3\"\n")}});
  CHECK(edit_message(editing.found, "fix: title") == "");
}

TEST_CASE("R gives the path and the system's reason when COMMIT_EDITMSG can't be written") {
  const Editing editing;
  write_file(editing.repo.path() + "/.git/pickygit/COMMIT_EDITMSG.tmp/keep", "x");
  constexpr std::string_view prefix = "cannot write .git/pickygit/COMMIT_EDITMSG: ";
  const std::string message = usage_error(edit_message(editing.found, "fix: title"));
  CHECK(message.starts_with(prefix));
  CHECK(message.substr(prefix.size()) != "");
}

TEST_CASE("R gives the path and the system's reason when the editor leaves no file to read") {
  const Editing editing;
  write_file(editing.repo.path() + "/.git/pickygit/COMMIT_EDITMSG", "");
  std::vector<std::string> bodies{"rm -f \"$3\"\n"};
  if (posix()) {
    bodies.emplace_back("rm -f \"$3\"\nmkfifo \"$3\"\n");
  }
  bodies.emplace_back("rm -f \"$3\"\nmkdir \"$3\"\n");
  constexpr std::string_view prefix = "cannot read .git/pickygit/COMMIT_EDITMSG: ";
  for (const std::string& body : bodies) {
    CAPTURE(body);
    const Variables set({{"GIT_EDITOR", editing.editor("vim", body)}});
    const std::string message = usage_error(edit_message(editing.found, "fix: title"));
    CHECK(message.starts_with(prefix));
    CHECK(message.substr(prefix.size()) != "");
  }
}
}
