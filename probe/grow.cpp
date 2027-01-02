#include <algorithm>
#include <chrono>
#include <iostream>
#include "../src/core/include/core/order/order.hpp"
#include "../src/core/include/core/plan/plan.hpp"
using namespace pickygit;
using plan_detail::Graph;
namespace {
std::string name_of(std::uint32_t at) { return "f" + std::to_string(1000000 + at) + ".zz"; }
void timed(const std::string& what, const std::vector<bool>& fresh, const Graph& waits) {
  std::vector<ChangedFile> files;
  for (std::uint32_t at = 0; at < fresh.size(); ++at) {
    ChangedFile file;
    file.diff.old_path = file.diff.new_path = name_of(at);
    file.diff.old_mode = fresh[at] ? "" : "100644";
    file.diff.new_mode = "100644";
    files.push_back(file);
  }
  const std::vector<Graph> steps{waits, Graph(files.size()), Graph(files.size())};
  const auto start = std::chrono::steady_clock::now();
  const auto rank = order_detail::ordered(files, steps, plan_detail::index_list(files.size()));
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  std::size_t late = 0;
  for (std::uint32_t at = 0; at < fresh.size(); ++at) {
    for (const std::uint32_t to : waits[at]) late += fresh[to] && rank[to] > rank[at] ? 1U : 0U;
  }
  std::cout << "RESULT grow " << what << ", " << files.size() << " files: " << ms << " ms, " << std::ranges::max(rank) + 1 << " commits, " << late << " too late\n";
}
}
int main() {
  for (const std::uint32_t n : {10000U, 20000U, 40000U}) {
    Graph ring(n);
    std::vector<bool> last(n);
    std::vector<bool> all(n, true);
    last[n - 1] = true;
    all[0] = false;
    for (std::uint32_t at = 0; at < n; ++at) ring[at].push_back((at + 1) % n);
    Graph star = ring;
    for (std::uint32_t at = 0; at + 2 < n; ++at) star[at].push_back(n - 1);
    timed("no rule: a ring of edited files", std::vector<bool>(n), ring);
    Graph chain = ring;
    chain[n - 1].clear();
    timed("no rule: a chain of new files that nothing holds up", all, chain);
    timed("all need one new file", last, star);
    timed("a chain of new files", all, ring);
  }
}
