#include <chrono>
#include <iostream>
#include <string>

#include "app/changeset.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "core/group/group.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"

using namespace pickygit;

int main() {
  std::string folder, base, tip;
  const auto now = [] { return std::chrono::steady_clock::now(); };
  const auto ms = [](auto time) { return std::chrono::duration<double, std::milli>(time).count(); };
  while (std::cin >> folder >> base >> tip) {
    const auto repo = find_git(folder).and_then([](const Git& git) { return find_repo(git); });
    if (!repo) { std::cout << "E repo " << repo.error().message << "\n"; continue; }
    Uncommitted change{.base = base, .tree = tip};
    const auto diff = diff_trees(*repo, change, plan_context);
    if (!diff) { std::cout << "E diff " << diff.error().message << "\n"; continue; }
    change.diff = *diff;
    const auto a = now();
    const auto sample = read_sample(*repo, change);
    const auto b = now();
    if (!sample) { std::cout << "E sample " << sample.error().message << "\n"; continue; }
    const auto with = changes_in(*repo, change, *sample);
    const auto c = now();
    const auto without = changes_in(*repo, change, Sample{});
    const auto d = now();
    if (!with || !without) { std::cout << "E changes " << with.error().message << "\n"; continue; }
    std::size_t bytes = 0;
    for (const std::string& text : sample->texts) bytes += text.size();
    std::cout << "C " << base << " " << tip << " " << with->changes.files.size() << " " << sample->texts.size() << " " << bytes << " " << ms(b - a) << " " << ms(c - b) << " " << ms(d - c) << "\n";
    for (std::size_t at = 0; at < with->changes.files.size(); ++at)
      for (std::size_t step = 0; step < with->changes.links.waits.size(); ++step)
        for (const std::uint32_t to : with->changes.links.waits[step][at])
          std::cout << "W\t" << with->changes.files[at].diff.new_path << "\t" << with->changes.files[to].diff.new_path << "\t" << step << "\n";
  }
}
