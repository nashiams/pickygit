#pragma once
#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace pickygit {
enum class Match { path, suffix, package };
struct Candidate {
  Match match{};
  std::string text{};
  auto operator<=>(const Candidate&) const = default;
};
using Import = std::vector<Candidate>;
using PathIndex = std::multimap<Candidate, std::uint32_t>;
PathIndex index_paths(std::span<const std::string> paths);
std::vector<std::uint32_t> imported(const PathIndex& index, std::uint32_t importer,
                                    std::span<const Import> imports);
enum class Language { typescript, cpp, rust, python, go };
Import candidates(Language language, std::string_view importer, std::string_view text);
namespace imports_detail {
std::optional<std::string> resolve(std::string_view importer, std::string_view relative);
Import typescript_candidates(std::string_view importer, std::string_view specifier);
Import cpp_candidates(std::string_view importer, std::string_view include);
Import rust_candidates(std::string_view importer, std::string_view text);
Import python_candidates(std::string_view importer, std::string_view module);
Import go_candidates(std::string_view path);
}
}
