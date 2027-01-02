#include <iostream>
#include <random>
#include "../tests/unit/changes.hpp"
using namespace pickygit;
int main() {
  std::mt19937 rng(7);
  const auto under = [&rng](std::uint32_t n) { return static_cast<std::uint32_t>(rng() % n); };
  std::size_t runs = 0;
  std::size_t unsound = 0;
  std::size_t warned = 0;
  std::size_t empty = 0;
  std::size_t late = 0;
  std::size_t shown_cases = 0;
  for (std::uint32_t round = 0; round < 6000; ++round) {
    const std::uint32_t n = 4 + under(56);
    std::vector<ChangedFile> files;
    std::string status;
    for (std::uint32_t at = 0; at < n; ++at) {
      ChangedFile file;
      const std::string path = "d" + std::to_string(at) + "/n" + std::to_string(at) + ".zz";
      file.diff.old_path = file.diff.new_path = path;
      file.diff.old_mode = file.diff.new_mode = "100644";
      const char kind = "MMMAADR"[under(7)];
      if (kind == 'A') file.diff.old_mode = "";
      if (kind == 'D') file.diff.new_mode = "";
      if (kind == 'R') file.diff.old_path = "o" + path;
      status += kind;
      files.push_back(file);
    }
    Links links{.waits = std::vector<plan_detail::Graph>(3, plan_detail::Graph(n)), .beside = plan_detail::index_list(n)};
    const std::uint32_t edges = under(2 * n);
    for (std::uint32_t k = 0; k < edges; ++k) {
      const std::uint32_t a = under(n);
      const std::uint32_t b = under(n);
      if (a != b) links.waits[under(3)][a].push_back(b);
    }
    for (auto& graph : links.waits) {
      for (auto& row : graph) {
        std::ranges::sort(row);
        row.erase(std::ranges::unique(row).begin(), row.end());
      }
    }
    for (std::uint32_t k = under(n / 2); k > 0; --k) links.beside[under(n)] = under(n);
    const Plan planned = plan(files, changed_words(files, std::span<const std::string>{}), links);
    const std::vector<Slot> slots = slots_of(files);
    const Problems found = problems(files, slots, planned, links);
    const Pieces pieces = pieces_of(planned);
    empty += pieces.size() != planned.commits.size() ? 1U : 0U;
    std::vector<std::uint32_t> commit(n);
    for (const auto& [spot, held] : pieces) {
      for (const std::uint32_t at : files_in(slots, held)) commit[at] = spot.commit;
    }
    std::size_t behind = 0;
    for (std::uint32_t a = 0; a < n; ++a) {
      for (const std::uint32_t b : links.waits[0][a]) {
        const bool counts = status[b] == 'A' || status[b] == 'R' || status[a] == 'D' || status[a] == 'R';
        behind += counts && commit[b] > commit[a] ? 1U : 0U;
      }
    }
    ++runs;
    late += behind > 0 ? 1U : 0U;
    warned += found.warnings.empty() ? 0U : 1U;
    if (!found.order.empty()) {
      ++unsound;
      if (n < 24 && ++shown_cases < 4) {
        std::cout << "RESULT sound case " << round << " " << status << " problem " << found.order.front().n << " needs " << found.order.front().needs << " commits";
        for (const std::uint32_t c : commit) std::cout << " " << c + 1;
        std::cout << "\n";
      }
    }
  }
  std::cout << "RESULT sound: " << runs << " plans, " << unsound << " with an order problem, " << warned << " with a warning, " << late << " with a needed file too late, " << empty << " with an empty commit\n";
}
