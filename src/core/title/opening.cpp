#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/test_files.hpp"
#include "core/title/opening.hpp"

namespace pickygit {
using plan_detail::indexes;

namespace {
constexpr std::size_t shortest_name = 3;
constexpr std::uint64_t few_files = 2;
constexpr std::size_t longest_line = 500;
constexpr std::int64_t named = std::int64_t{1} << 31;
constexpr std::int64_t defined = named << 1;

using NameTable = std::unordered_map<std::string_view, std::int64_t>;
struct LineNames {
  std::vector<std::string_view> in_main;
  NameTable before;
  NameTable lines;
};

std::vector<std::string_view> changed_lines(std::span<const Hunk> hunks) {
  std::vector<std::string_view> lines;
  for (const Hunk& hunk : hunks) {
    std::ranges::copy_if(hunk.lines, std::back_inserter(lines), [](const std::string& line) {
      return line.starts_with('+') || line.starts_with('-');
    });
  }
  return lines;
}

NameCounts names_of(const ChangedFile& file, std::string_view old_text) {
  if (file.whole || !content_file(file)) {
    return {};
  }
  std::string changed = lines_of(file.diff, '+') + lines_of(file.diff, '-');
  std::ranges::replace_if(changed, [](unsigned char letter) { return letter >= 0x80; }, '_');
  NameTable names;
  each_run(changed, in_word, [&names](std::string_view name) {
    if (name.size() >= shortest_name && name.front() > '9') {
      names.try_emplace(name);
    }
  });
  each_run(old_text, in_word, [&names](std::string_view name) {
    const auto found = name.size() < shortest_name ? names.end() : names.find(name);
    if (found != names.end()) {
      ++found->second;
    }
  });
  return NameCounts(names.begin(), names.end());
}

std::int64_t use_of(std::string_view line, std::string_view name) {
  const std::size_t at = line.find(name);
  const std::size_t end = at + name.size();
  const char left = line[at - 1];
  const char right = end < line.size() ? line[end] : ' ';
  const bool whole = !in_word(left) && (left != '-' || at == 1);
  const bool first = line.find_first_not_of("+- \t\"'") == at;
  const bool defines = !first && left == ' ' && line.find_first_of("=(\"'") == end &&
                       right == '(' && std::string_view("{:(").contains(line.back());
  const bool used = (first && right == ':') || std::string_view("(=<>").contains(right) ||
                    line.substr(end).starts_with(" =") || name.contains('_') ||
                    std::ranges::adjacent_find(name, std::ranges::less{}, is_capital) != name.end();
  return !whole ? 0 : defines ? named + defined : used ? named : 0;
}

void read_line(std::string_view line, bool in_main, NameTable& held, LineNames& said) {
  std::set<std::string_view> names;
  each_run(line, in_word, [&](std::string_view name) {
    const auto found = held.find(name);
    if (found != held.end()) {
      if (in_main && said.before.try_emplace(name, found->second).second) {
        said.in_main.push_back(name);
      }
      found->second += line.starts_with('+') ? 1 : -1;
      std::int64_t& lines = said.lines[name];
      lines += names.insert(name).second ? 1 : 0;
      lines |= in_main && line.size() <= longest_line ? use_of(line, name) : 0;
    }
  });
}

std::string opening_of(const LineNames& said, const NameTable& held, std::string_view shown) {
  const std::vector<std::string> told = name_words(shown);
  std::string best;
  std::int64_t most = named - 1;
  for (const std::string_view name : said.in_main) {
    const bool kept = said.before.at(name) != 0 && held.at(name) != 0;
    const std::int64_t weight = kept ? said.lines.at(name) % defined : said.lines.at(name);
    if (weight > most && name_words(name) != told) {
      best = name;
      most = weight;
    }
  }
  return best.empty()                ? best
         : said.before.at(best) == 0 ? "add " + best + " to "
         : held.at(best) == 0        ? "remove " + best + " from "
                                     : "update " + best + " in ";
}
}

std::vector<ChangedFile> with_names(std::vector<ChangedFile> files, std::span<const Texts> texts,
                                    const Sample& sample) {
  std::vector<std::string> names;
  for (const std::uint32_t at : indexes(files.size())) {
    files[at].names = names_of(files[at], texts[at].before);
    std::ranges::copy(files[at].names | std::views::keys, std::back_inserter(names));
  }
  const std::vector<std::string_view> sampled(sample.texts.begin(), sample.texts.end());
  const Documents documents = documents_of(sampled, names, Letters::kept);
  const std::uint64_t limit = std::max(few_files, documents.count / common_above_one_in);
  for (ChangedFile& file : files) {
    std::erase_if(file.names, [&](const auto& one) { return common(documents, one.first, limit); });
  }
  return files;
}

std::vector<std::string> openings(std::span<const ChangedFile> files, std::span<const Slot> slots,
                                  const Plan& planned, std::span<const Title> titles) {
  std::vector<std::vector<std::string_view>> lines;
  for (const Slot& slot : slots) {
    const std::span<const Hunk> hunks(files[slot.file].diff.hunks);
    lines.push_back(changed_lines(slot.hunk ? hunks.subspan(*slot.hunk, 1) : hunks));
  }
  std::vector<NameTable> held;
  for (const ChangedFile& file : files) {
    held.emplace_back(file.names.begin(), file.names.end());
  }
  const Pieces pieces = pieces_of(planned);
  std::vector<std::string> opened;
  for (const std::uint32_t at : indexes(titles.size())) {
    const Title& title = titles[at];
    LineNames said;
    for (const Piece& piece : pieces.at(Spot{.held = Held::commit, .commit = at})) {
      const std::uint32_t file = slots[piece.slot].file;
      const std::vector<std::string_view>& changed = lines[piece.slot];
      std::vector<std::uint32_t> order =
          piece.lines.empty() ? plan_detail::index_list(changed.size()) : piece.lines;
      std::ranges::stable_partition(
          order, [&changed](std::uint32_t line) { return changed[line].starts_with('+'); });
      for (const std::uint32_t line : order) {
        read_line(changed[line], file == title.file, held[file], said);
      }
    }
    const bool whole_file = title.verb == "add" || title.verb == "remove";
    opened.push_back(whole_file ? "" : opening_of(said, held[title.file], title.name));
  }
  return opened;
}
}
