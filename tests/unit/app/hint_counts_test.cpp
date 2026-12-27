#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "app/hints.hpp"
#include "fixture.hpp"

namespace pickygit {
namespace {
struct Place {
  std::optional<std::string> appdata;
  std::optional<std::string> xdg;
  std::optional<std::string> home;
  std::optional<std::string> posix_folder;
  std::optional<std::string> windows_folder;
};

std::vector<Setting> settings(const Place& place, const std::string& root) {
  const auto under = [&root](const std::optional<std::string>& given) {
    return given.transform([&root](const std::string& name) {
      return name.starts_with("relative") ? name : root + "/" + name;
    });
  };
  return {{"APPDATA", under(place.appdata)},
          {"XDG_CONFIG_HOME", under(place.xdg)},
          {"HOME", under(place.home)}};
}
}

TEST_CASE("hint counts are kept in the user's config folder and read again on the next run") {
  const Folder root = temp_folder();
  const Variables set({{"APPDATA", root.path() + "/roaming"},
                       {"XDG_CONFIG_HOME", root.path() + "/xdg"},
                       {"HOME", root.path() + "/home"}});
  CHECK(read_hint_counts() == HintCounts{});
  write_hint_counts({{"x", 1}});
  CHECK(read_hint_counts() == HintCounts{{"x", 1}});
  write_hint_counts({{"space", 2}, {"x", 2}});
  CHECK(read_hint_counts() == HintCounts{{"space", 2}, {"x", 2}});
  CHECK(file_text(root.path() + (posix() ? "/xdg" : "/roaming") + "/pickygit/hints") ==
        "space 2\nx 2\n");
}

TEST_CASE(
    "the folder is APPDATA on Windows, else XDG_CONFIG_HOME, else HOME/.config, if absolute") {
  const std::vector<Place> places{
      {"roaming", "xdg", "home", "xdg/pickygit", "roaming/pickygit"},
      {"relative/roaming", "relative/xdg", "home", "home/.config/pickygit", std::nullopt},
      {std::nullopt, std::nullopt, "home", "home/.config/pickygit", std::nullopt},
      {"roaming", "relative/xdg", "relative/home", std::nullopt, "roaming/pickygit"},
      {"relative/roaming", std::nullopt, "relative/home", std::nullopt, std::nullopt},
      {std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt},
  };
  for (const Place& place : places) {
    const Folder root = temp_folder();
    const Variables set(settings(place, root.path()));
    const std::optional<std::string> folder = posix() ? place.posix_folder : place.windows_folder;
    CAPTURE(folder.value_or("none"));
    write_hint_counts({{"x", 1}});
    CHECK(read_hint_counts() == (folder ? HintCounts{{"x", 1}} : HintCounts{}));
    if (folder) {
      CHECK(file_text(root.path() + "/" + *folder + "/hints") == "x 1\n");
    }
  }
}

TEST_CASE("a config folder that can't be written keeps no counts and fails nothing") {
  const Folder root = temp_folder();
  write_file(root.path() + "/taken", "");
  const Variables set({{"APPDATA", root.path() + "/taken"},
                       {"XDG_CONFIG_HOME", root.path() + "/taken"},
                       {"HOME", root.path() + "/taken"}});
  write_hint_counts({{"x", 2}});
  CHECK(read_hint_counts() == HintCounts{});
  const Variables writable(
      {{"APPDATA", root.path() + "/free"}, {"XDG_CONFIG_HOME", root.path() + "/free"}});
  write_hint_counts({{"x", 2}});
  CHECK(read_hint_counts() == HintCounts{{"x", 2}});
}

TEST_CASE("a damaged hints file gives the counts of its good lines") {
  const Folder root = temp_folder();
  const Variables set(
      {{"APPDATA", root.path()}, {"XDG_CONFIG_HOME", root.path()}, {"HOME", root.path()}});
  write_file(root.path() + "/pickygit/hints", "x 2\nbad\n12\ny z\n\nw 3");
  CHECK(read_hint_counts() == HintCounts{{"w", 3}, {"x", 2}});
}

TEST_CASE("a folder, fifo or /dev/zero link at hints, or a fifo at hints.tmp, never blocks") {
  const Folder root = temp_folder();
  const Variables set(
      {{"APPDATA", root.path()}, {"XDG_CONFIG_HOME", root.path()}, {"HOME", root.path()}});
  const std::string hints = root.path() + "/pickygit/hints";
  write_file(hints + "/keep", "x 2\n");
  CHECK(read_hint_counts() == HintCounts{});
  write_hint_counts({{"x", 1}});
  CHECK(read_hint_counts() == HintCounts{});
  if (posix()) {
    remove_file(hints + "/keep");
    remove_file(hints);
    CHECK(run_program({"mkfifo", hints}).status == 0);
    CHECK(read_hint_counts() == HintCounts{});
    write_hint_counts({{"x", 1}});
    CHECK(read_hint_counts() == HintCounts{{"x", 1}});
    remove_file(hints);
    link_file("/dev/zero", hints);
    CHECK(read_hint_counts() == HintCounts{});
    write_hint_counts({{"x", 2}});
    CHECK(read_hint_counts() == HintCounts{{"x", 2}});
    CHECK(run_program({"mkfifo", hints + ".tmp"}).status == 0);
    write_hint_counts({{"x", 3}});
    CHECK(read_hint_counts() == HintCounts{{"x", 3}});
  }
}
}
