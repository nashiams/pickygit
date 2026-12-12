#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/plan.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::span<const std::uint8_t> input(data, size);
  const std::string text(input.begin(), input.end());
  const std::string_view whole(text);
  const std::size_t nul = whole.find('\0');
  const std::optional<std::vector<pickygit::FileDiff>> diffs =
      nul == whole.npos ? std::nullopt : pickygit::parse_diff(whole.substr(0, nul));
  std::vector<pickygit::ChangedFile> files{};
  for (const pickygit::FileDiff& diff : diffs.value_or(std::vector<pickygit::FileDiff>{})) {
    files.push_back(pickygit::ChangedFile{.diff = diff});
  }
  static_cast<void>(pickygit::read_plan_json(diffs ? whole.substr(nul + 1) : whole, files));
  return 0;
}
