#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/group/group.hpp"
#include "core/names/calls.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/test_files.hpp"

namespace pickygit {
using names_detail::stem_of;

namespace {
constexpr std::ptrdiff_t enough = 3;

enum class Letter { sign, small, capital };

Letter letter_of(char letter) {
  const bool small = (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') ||
                     static_cast<unsigned char>(letter) >= 0x80;
  return letter >= 'A' && letter <= 'Z' ? Letter::capital : small ? Letter::small : Letter::sign;
}
}

std::vector<std::string> name_words(std::string_view name) {
  std::vector<std::string> words;
  for (const auto run : name | std::views::chunk_by([](char one, char next) {
                          const Letter before = letter_of(one);
                          const Letter now = letter_of(next);
                          return now == before ||
                                 (before == Letter::capital && now == Letter::small);
                        })) {
    if (letter_of(run.front()) != Letter::sign) {
      words.push_back(folded(std::string_view(run.begin(), run.end())));
    }
  }
  return words;
}

bool names_test(std::string_view path, const std::set<std::string>& marks) {
  return std::ranges::any_of(name_words(names_detail::without_ending(path)),
                             [&marks](const std::string& word) { return marks.contains(word); });
}

std::set<std::string> test_marks(std::span<const std::string> paths) {
  std::set<std::string> marks{"test", "tests"};
  if (std::ranges::count_if(
          paths, [&marks](const std::string& path) { return names_test(path, marks); }) >= enough) {
    return marks;
  }
  std::set<std::vector<std::string>> names;
  for (const std::string& path : paths) {
    names.insert(name_words(stem_of(path)));
  }
  std::map<std::pair<std::string, std::string>, std::ptrdiff_t> pairs;
  std::pair<std::ptrdiff_t, std::string> commonest{{}, "test"};
  for (const std::string& path : paths) {
    const std::string folder = plan_detail::folder_of(path);
    std::vector<std::string> name = name_words(stem_of(path));
    if (name.size() > 1) {
      const std::string last = name.back();
      name.pop_back();
      if (names.contains(name) && names_test(folder, {last})) {
        const std::ptrdiff_t times = ++pairs[{folder, last}];
        commonest = times < enough ? commonest : std::max(commonest, {times, last});
      }
    }
  }
  marks.insert(commonest.second);
  return marks;
}

std::vector<ChangedFile> with_tests(std::vector<ChangedFile> files,
                                    std::span<const std::string> paths) {
  const std::set<std::string> marks = test_marks(paths);
  for (ChangedFile& file : files) {
    file.test = names_test(file.diff.new_path, marks);
  }
  return files;
}
}
