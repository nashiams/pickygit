#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "git/repo.hpp"
namespace pickygit {
inline constexpr int plan_context = 3;
struct Uncommitted {
  std::string base{};
  std::string tree{};
  std::string diff{};
  std::optional<std::string> branch{};
  bool unborn{};
};
struct FileText {
  std::array<std::string, 4> raw{};
  std::string old_text{};
  std::string new_text{};
  std::uint64_t new_bytes{};
  std::string filter{};
  bool binary{};
};
Result<Uncommitted> read_change(const Repo& repo);
Result<std::vector<FileText>> read_files(const Repo& repo, const Uncommitted& change,
                                         std::span<const FileDiff> files);
Result<Sample> read_sample(const Repo& repo, const Uncommitted& change);
Result<std::string> diff_trees(const Repo& repo, const Uncommitted& change, int context);
}
