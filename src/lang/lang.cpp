#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>

#include "core/plan/plan.hpp"
#include "lang/lang.hpp"

namespace pickygit {
namespace {
struct Row {
  std::vector<std::string_view> extensions{};
  std::vector<TestName> tests{};
};
}

std::optional<Language> language_of(std::string_view path) {
  static const std::vector<Row> rows{
      {.extensions = {".ts", ".tsx", ".mts", ".cts", ".js", ".jsx", ".mjs", ".cjs"},
       .tests = {{.suffix = ".spec.ts"},
                 {.suffix = ".test.ts"},
                 {.suffix = ".spec.tsx"},
                 {.suffix = ".test.tsx"},
                 {.suffix = ".spec.mts"},
                 {.suffix = ".test.mts"},
                 {.suffix = ".spec.cts"},
                 {.suffix = ".test.cts"},
                 {.suffix = ".spec.js"},
                 {.suffix = ".test.js"},
                 {.suffix = ".spec.jsx"},
                 {.suffix = ".test.jsx"},
                 {.suffix = ".spec.mjs"},
                 {.suffix = ".test.mjs"},
                 {.suffix = ".spec.cjs"},
                 {.suffix = ".test.cjs"}}},
      {.extensions = {".cpp", ".hpp", ".h", ".cc", ".cxx", ".ipp"},
       .tests = {{.suffix = "_test.cpp"}, {.suffix = ".test.cpp"}}},
      {.extensions = {".rs"}},
      {.extensions = {".py"}, .tests = {{.prefix = "test_"}, {.suffix = "_test.py"}}},
      {.extensions = {".go"}, .tests = {{.suffix = "_test.go"}}}};
  const std::string_view extension = path.substr(std::min(path.rfind('.'), path.size()));
  const auto found = std::ranges::find_if(
      rows, [&](const Row& row) { return std::ranges::contains(row.extensions, extension); });
  return found == rows.end() ? std::nullopt : std::optional(Language{.tests = found->tests});
}
}
