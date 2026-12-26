#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "corpus.hpp"
#include "fixture.hpp"

namespace pickygit {
const std::string& corpus_folder(const std::vector<std::string>& given) {
  static const std::string saved = [&given] {
    const auto rest = given | std::views::drop(1);
    const auto found =
        std::ranges::find_if(rest, [](const std::string& arg) { return !arg.starts_with('-'); });
    return found == rest.end() ? std::string{} : *found;
  }();
  return saved;
}

Folder real_change(std::string_view repo, std::string_view range) {
  constexpr std::string_view dots = "..";
  const std::size_t at = range.find(dots);
  REQUIRE(at != std::string_view::npos);
  const std::string_view base = range.substr(0, at);
  const std::string_view tip = range.substr(at + dots.size());
  const std::string rows = file_text("tests/corpus/changes.tsv");
  std::vector<std::string> row;
  for (const auto line : std::views::split(rows, '\n')) {
    std::vector<std::string> fields;
    for (const auto field : std::views::split(line, '\t')) {
      fields.emplace_back(field.begin(), field.end());
    }
    if (fields.size() == 5 && fields[0] == repo && fields[1].starts_with(base) &&
        fields[2].starts_with(tip)) {
      row = fields;
    }
  }
  REQUIRE_MESSAGE(row.size() == 5, "tests/corpus/changes.tsv has no " << repo << " row " << range);
  Folder folder = temp_folder();
  CHECK(run_git(folder.path(),
                {"clone", "-q", "--shared", "--no-checkout", "-c", "core.autocrlf=false",
                 corpus_folder() + "/" + std::string(repo) + ".git", "."})
            .status == 0);
  CHECK(run_git(folder.path(), {"checkout", "-q", "--detach", row[2]}).status == 0);
  CHECK(run_git(folder.path(), {"reset", "-q", row[1]}).status == 0);
  return folder;
}
}
