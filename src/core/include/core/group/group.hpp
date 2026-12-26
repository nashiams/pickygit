#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
struct Documents {
  std::uint64_t count{};
  std::map<std::string, std::uint64_t, std::less<>> holding{};
  bool operator==(const Documents&) const = default;
};
struct Weight {
  std::string key{};
  std::uint64_t value{};
  bool operator==(const Weight&) const = default;
};
using Weights = std::vector<Weight>;
std::vector<std::string> words_in(std::string_view text);
std::vector<std::size_t> sample_picks(std::size_t blobs);
Documents documents_of(std::span<const std::string> sample,
                       std::span<const std::vector<std::string>> changed);
std::uint64_t isqrt(std::uint64_t value);
std::uint64_t idf(std::uint64_t count, std::uint64_t holding);
Weights weights_of(std::string_view path, std::span<const std::string> words,
                   const Documents& documents);
std::uint64_t dot_of(std::span<const Weight> one, std::span<const Weight> other);
std::vector<std::uint32_t> groups_of(std::span<const Weights> files);
bool content_file(const ChangedFile& file);
std::vector<std::uint32_t> content_groups(std::span<const ChangedFile> files,
                                          std::span<const std::string> sample);
}
