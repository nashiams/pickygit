#include <doctest/doctest.h>

#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "app/folder.hpp"
#include "core/base.hpp"
#include "fixture.hpp"
#include "git/repo.hpp"

namespace pickygit {
namespace {
struct Place {
  std::optional<std::string> local;
  std::optional<std::string> xdg;
  std::optional<std::string> home;
  std::optional<std::string> posix_folder;
  std::optional<std::string> windows_folder;
};

std::optional<std::string> under(const std::string& root, const std::optional<std::string>& name) {
  return name.transform([&root](const std::string& folder) {
    return folder.empty() || folder.starts_with("relative") ? folder : root + "/" + folder;
  });
}
}

TEST_CASE("a lock keeps others out until it is dropped, and a waiting one then gets it") {
  const Folder folder = temp_folder();
  const SavedFolder saved{.path = native(folder.path()), .name = "saved"};
  Result<Lock> first = saved.hold("lock", "someone is busy");
  REQUIRE(first);
  CHECK(usage_error(saved.hold("lock", "someone is busy")) ==
        "cannot write saved/lock: someone is busy");
  CHECK(saved.hold("other", "someone is busy"));
  first->reset();
  CHECK(saved.hold("lock", "someone is busy"));
}

TEST_CASE("the cache folder is LOCALAPPDATA on Windows, else XDG_CACHE_HOME, else HOME/.cache") {
  const std::vector<Place> places{
      {"local", "xdg", "home", "xdg/pickygit", "local/pickygit"},
      {"relative/local", "relative/xdg", "home", "home/.cache/pickygit", std::nullopt},
      {"", "", "home", "home/.cache/pickygit", std::nullopt},
      {"local", std::nullopt, "relative/home", std::nullopt, "local/pickygit"},
      {std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt}};
  const Folder root = temp_folder();
  for (const Place& place : places) {
    const Variables set({{"LOCALAPPDATA", under(root.path(), place.local)},
                         {"XDG_CACHE_HOME", under(root.path(), place.xdg)},
                         {"HOME", under(root.path(), place.home)}});
    const std::optional<std::string> expected =
        under(root.path(), posix() ? place.posix_folder : place.windows_folder);
    const auto found = cache_folder();
    CHECK(found.has_value() == expected.has_value());
    if (found && expected) {
      CHECK(*found == native(*expected));
    } else {
      CHECK(usage_error(found) ==
            (posix() ? "no cache folder: set XDG_CACHE_HOME or HOME to a full path"
                     : "no cache folder: set LOCALAPPDATA to a full path"));
    }
  }
}
}
