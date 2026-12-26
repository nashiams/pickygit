#include <doctest/doctest.h>

#include <cstddef>
#include <ranges>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "core/base.hpp"
#include "fixture.hpp"
#include "git/git.hpp"

namespace pickygit {
namespace {
constexpr std::size_t threads = 16;

std::vector<std::string> outcomes(const Git& git, const std::vector<std::string>& args,
                                  std::size_t runs) {
  std::vector<Result<std::string>> results(threads * runs);
  std::vector<std::thread> started{};
  for (const std::size_t thread : std::views::iota(std::size_t{}, threads)) {
    started.emplace_back([&git, &args, &results, runs, thread] {
      for (const std::size_t run : std::views::iota(std::size_t{}, runs)) {
        results[thread * runs + run] = git.run(args);
      }
    });
  }
  for (std::thread& thread : started) {
    thread.join();
  }
  std::vector<std::string> seen{};
  for (const Result<std::string>& result : results) {
    seen.push_back(result.value_or(usage_error(result)));
  }
  return seen;
}
}

TEST_CASE("runs started together each start, and give what one run alone gives" *
          doctest::timeout(300) * doctest::test_suite("heavy")) {
  const Folder folder = temp_folder();
  const Git git = git_in(folder.path());
  const std::string version = git.run({"version"}).value_or("");
  CHECK(version.starts_with("git version "));
  CHECK(outcomes(git, {"version"}, 25) == std::vector<std::string>(threads * 25, version));
}

TEST_CASE("runs started together that cannot start each fail with the start's reason" *
          doctest::timeout(300) * doctest::test_suite("heavy")) {
  const Folder repo = fixture("states/basic");
  const Git git{git_in(repo.path()).program, repo.path() + "/missing"};
  constexpr int bad_directory = 267;
  const std::error_code reason(
      posix() ? static_cast<int>(std::errc::no_such_file_or_directory) : bad_directory,
      std::system_category());
  CHECK(outcomes(git, {"status"}, 100) ==
        std::vector<std::string>(threads * 100, "git status failed: " + reason.message()));
}
}
