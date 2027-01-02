#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string_view>
#include <unordered_map>
#include <vector>
namespace pickygit::names_detail {
inline constexpr std::size_t most_alike = 256;
using Names = std::vector<std::string_view>;
using Paths = std::set<std::string_view>;
using Index = std::unordered_map<std::string_view, std::vector<std::uint32_t>>;
struct Name {
  std::string_view folder{};
  std::string_view text{};
};
struct Calls {
  std::vector<std::vector<Name>> names_of{};
  Index paths{};
  Index tails{};
  Index names{};
  Index folders{};
};
enum class Clarity : std::uint8_t { none, folder, word, path };
using Heard = std::map<std::uint32_t, Clarity>;
std::string_view folder_in(std::string_view path);
std::string_view stem_of(std::string_view path);
std::string_view without_ending(std::string_view path);
void put(Index& index, std::string_view key, std::uint32_t at);
Calls calls_of(const Names& paths, const Paths& shared);
Heard named_in(std::string_view text, const WordSet& words, std::string_view by,
               const Calls& calls);
}
