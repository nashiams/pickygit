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
#include "core/plan/phases.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/test_files.hpp"

namespace pickygit {
using names_detail::stem_of;

namespace {
constexpr std::ptrdiff_t enough = 3;

bool capital(char letter) { return letter >= 'A' && letter <= 'Z'; }

bool sign(char letter) {
  return letter == '_' || (!in_word(letter) && static_cast<unsigned char>(letter) < 0x80);
}
}

std::vector<std::string> name_words(std::string_view name) {
  std::vector<std::string> words;
  const auto joined = [name](std::uint32_t one, std::uint32_t next) {
    const std::string_view after = name.substr(next + 1, 1);
    const bool last = after >= "a" && after <= "z";
    const bool begins = capital(name[next]) && (last || !capital(name[one]));
    return sign(name[one]) == sign(name[next]) && !begins;
  };
  for (const auto run : plan_detail::indexes(name.size()) | std::views::chunk_by(joined)) {
    if (!sign(name[run[0]])) {
      words.push_back(folded(name.substr(run[0], run.size())));
    }
  }
  return words;
}

bool names_test(std::string_view path, const std::set<std::string>& marks) {
  return std::ranges::any_of(name_words(names_detail::without_ending(path)),
                             [&marks](const std::string& word) { return marks.contains(word); });
}

std::vector<std::string> name_without(std::string_view path, const std::set<std::string>& marks) {
  std::vector<std::string> words = name_words(stem_of(path));
  std::erase_if(words, [&marks](const std::string& word) { return marks.contains(word); });
  return words;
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
    file.name = name_without(file.diff.new_path, marks);
  }
  return files;
}

namespace plan_detail {
std::vector<std::uint32_t> test_groups(std::span<const ChangedFile> files) {
  std::map<std::vector<std::string>, std::vector<std::uint32_t>> tested;
  for (const std::uint32_t at : indexes(files.size())) {
    if (!files[at].test && !files[at].name.empty()) {
      tested[files[at].name].push_back(at);
    }
  }
  std::vector<std::uint32_t> group = index_list(files.size());
  for (const std::uint32_t at : indexes(files.size())) {
    const std::vector<std::uint32_t>& same = tested[files[at].name];
    if (same.size() == 1) {
      group[at] = same.at(0);
    }
  }
  return group;
}
}
}
