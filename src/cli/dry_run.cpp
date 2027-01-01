#include <cstdint>
#include <ranges>

#include "dry_run.hpp"
namespace pickygit {
Result<Progress> dry_run(const Session& session, bool sound) {
  Preparation preparation(session);
  const Progress& progress = preparation.progress();
  Result<void> worked{};
  for ([[maybe_unused]] const auto turn : std::views::iota(std::size_t{}, SIZE_MAX)) {
    if (!sound || progress.all == 0 || progress.stage == Stage::ready || !worked) {
      break;
    }
    worked = preparation.work();
  }
  return worked.transform([&progress] { return progress; });
}
}
