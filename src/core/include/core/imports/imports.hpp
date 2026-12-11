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
enum class Match { path, suffix, module, script, relative, package };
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
PathIndex index_paths(std::span<const std::string> paths);
std::vector<std::uint32_t> imported(const PathIndex& index, std::uint32_t importer,
                                    std::span<const Import> imports);
enum class Language { typescript, cpp, rust, python, go };
std::vector<Import> candidates(Language language, std::string_view importer, std::string_view text);
namespace imports_detail {
struct Keys {
  std::span<const std::string> names{};
  std::span<const PathKey> keys{};
  std::size_t depth{};
};
struct Matched {
  std::set<std::pair<std::uint32_t, std::size_t>> taken{};
  std::set<std::uint32_t> paths{};
  void take(std::span<const PathKey> keys);
};
Keys narrowed(Keys within, std::string_view piece);
std::span<const PathKey> whole(Keys within);
void module_matches(Keys tails, std::string_view tree, Matched& matched);
void script_matches(Keys paths, std::string_view path, Matched& matched);
void relative_matches(Keys paths, std::string_view text, Matched& matched);
std::optional<std::string> resolve(std::string_view importer, std::string_view relative);
std::vector<Import> typescript_candidates(std::string_view importer, std::string_view specifier);
std::vector<Import> cpp_candidates(std::string_view importer, std::string_view include);
std::vector<Import> rust_candidates(std::string_view importer, std::string_view text);
std::vector<Import> python_candidates(std::string_view importer, std::string_view text);
std::vector<Import> go_candidates(std::string_view path);
}
}
