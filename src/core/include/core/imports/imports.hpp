#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace pickygit {
enum class Match { path, suffix, module, relative, package };
struct Candidate {
  Match match{};
  std::string text{};
  bool operator==(const Candidate&) const = default;
};
using Import = std::vector<Candidate>;
struct PathKey {
  std::uint32_t path{};
  std::size_t from{};
  std::size_t size{};
};
struct PathIndex {
  std::vector<std::string> names{};
  std::vector<PathKey> paths{};
  std::vector<PathKey> tails{};
  std::vector<PathKey> folders{};
};
enum class Modules { script, include, crate, dotted, folder };
struct TestName {
  std::string_view prefix{};
  std::string_view suffix{};
};
struct Language {
  Modules modules{};
  std::vector<std::string_view> extensions{};
  std::vector<TestName> tests{};
};
PathIndex index_paths(std::span<const std::string> paths, const std::vector<bool>& packaged);
std::vector<std::span<const PathKey>> ranges_of(const PathIndex& index, const Import& import);
std::vector<Import> candidates(const Language& language, std::string_view importer,
                               std::string_view text);
namespace imports_detail {
struct Keys {
  std::span<const std::string> names{};
  std::span<const PathKey> keys{};
  std::size_t depth{};
};
struct Matched {
  std::set<std::pair<std::uint32_t, std::size_t>> taken{};
  std::vector<std::span<const PathKey>> ranges{};
  void take(std::span<const PathKey> keys);
};
Keys narrowed(Keys within, std::string_view piece);
std::span<const PathKey> whole(Keys within);
void module_matches(Keys tails, std::string_view tree, Matched& matched);
void relative_matches(Keys paths, std::string_view text, Matched& matched);
std::optional<std::string> resolve(std::string_view importer, std::string_view relative);
std::vector<Import> typescript_candidates(std::string_view importer, std::string_view specifier,
                                          std::span<const std::string_view> extensions);
std::vector<Import> cpp_candidates(std::string_view importer, std::string_view include);
std::vector<Import> rust_candidates(std::string_view importer, std::string_view text);
std::vector<Import> python_candidates(std::string_view importer, std::string_view text);
std::vector<Import> go_candidates(std::string_view path);
}
}
