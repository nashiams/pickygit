#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include "../src/core/order/order.cpp"
using namespace pickygit;
using namespace pickygit::order_detail;
namespace {
std::vector<ChangedFile> files_of(const std::string& status) {
  std::vector<ChangedFile> files;
  for (std::size_t at = 0; at < status.size(); ++at) {
    ChangedFile file;
    file.diff.old_path = file.diff.new_path = "f" + std::to_string(at);
    file.diff.old_mode = status[at] == 'A' ? "" : "100644";
    file.diff.new_mode = status[at] == 'D' ? "" : "100644";
    if (status[at] == 'R') file.diff.old_path = "old" + std::to_string(at);
    files.push_back(file);
  }
  return files;
}
void timed(const std::string& name, const std::string& status, const Graph& waits, const std::vector<std::uint32_t>& before) {
  const auto files = files_of(status);
  const std::vector<Graph> steps{waits};
  const auto start = std::chrono::steady_clock::now();
  const auto after = needed_first(paths_needed(files, steps), before);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  std::cout << "RESULT needed time " << name << ", " << status.size() << " files: " << ms << " ms, " << std::ranges::max(after) + 1 << " commits\n";
}
}
int main(int, char** argv) {
  std::ifstream in(argv[1]);
  std::string line;
  std::size_t same = 0;
  std::size_t all = 0;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string name;
    std::string status;
    std::size_t count = 0;
    row >> name >> status >> count;
    Graph waits(status.size());
    for (std::size_t k = 0; k < count; ++k) {
      std::uint32_t a = 0;
      std::uint32_t b = 0;
      row >> a >> b;
      waits[a].push_back(b);
    }
    std::vector<std::uint32_t> before(status.size());
    std::vector<std::uint32_t> want(status.size());
    for (auto& one : before) row >> one;
    for (auto& one : want) row >> one;
    const auto files = files_of(status);
    const std::vector<Graph> steps{waits};
    const auto got = needed_first(paths_needed(files, steps), before);
    ++all;
    same += got == want ? 1U : 0U;
    if (got != want) std::cout << "RESULT needed DIFFERS " << name << "\n";
  }
  std::cout << "RESULT needed same " << same << " of " << all << "\n";
  for (const std::uint32_t n : {10000U, 20000U, 40000U}) {
    std::vector<std::uint32_t> each(n);
    std::vector<std::uint32_t> two(n);
    two[n - 1] = 1;
    Graph star(n);
    Graph chain(n);
    for (std::uint32_t at = 0; at < n; ++at) {
      each[at] = at;
      if (at + 1 < n) {
        star[at].push_back(n - 1);
        chain[at].push_back(at + 1);
      }
    }
    Graph ring = chain;
    ring[n - 1].push_back(0);
    timed("all need one new file, a commit each", std::string(n, 'A'), star, each);
    timed("all need one new file, two commits", std::string(n, 'A'), star, two);
    timed("a chain, a commit each", std::string(n, 'A'), chain, each);
    timed("a ring, a commit each", std::string(n, 'A'), ring, each);
  }
}
