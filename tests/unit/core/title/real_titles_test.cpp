#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "app/session.hpp"
#include "core/diff/diff.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
std::vector<std::string> titles_in(const std::string& folder) {
  const Session session = opened(folder);
  const std::vector<ChangedFile>& files = session.changes().files;
  return drafts(files, slots_of(files), session.saved().plan, session.changes().style);
}

std::vector<std::string> split_at_spaces(const std::string& text) {
  std::vector<std::string> words;
  for (const auto word : std::views::split(text, ' ')) {
    words.emplace_back(word.begin(), word.end());
  }
  return words;
}

std::string lines_changed_by(const Session& session, std::uint32_t commit) {
  const std::vector<ChangedFile>& files = session.changes().files;
  const Pieces pieces = pieces_of(session.saved().plan);
  std::string lines;
  for (const std::uint32_t file :
       files_in(slots_of(files), pieces.at(Spot{.held = Held::commit, .commit = commit}))) {
    for (const Hunk& hunk : files[file].diff.hunks) {
      for (const std::string& line : hunk.lines) {
        lines += line.starts_with(' ') ? "" : line + "\n";
      }
    }
  }
  return lines;
}
}

TEST_CASE("every name in a real change's titles stands on a line that its commit changes") {
  std::uint32_t named = 0;
  for (const auto& [repo, range] :
       {std::pair{"flask", "514fc6b3e8..7203feabf7"}, std::pair{"cobra", "db3ddb5cf4..c8289c1030"},
        std::pair{"hono", "602ee7762c..92a154668f"}}) {
    CAPTURE(repo);
    const Folder folder = real_change(repo, range);
    const Session session = opened(folder.path());
    const std::vector<ChangedFile>& files = session.changes().files;
    const std::vector<std::string> titles =
        drafts(files, slots_of(files), session.saved().plan, Style{});
    for (std::uint32_t at = 0; at < titles.size(); ++at) {
      CAPTURE(titles[at]);
      const std::vector<std::string> words = split_at_spaces(titles[at]);
      const bool says_folder = std::ranges::any_of(files, [&words](const ChangedFile& file) {
        return words.size() == 4 && file.diff.new_path.contains(words[3] + "/" + words[1]);
      });
      if (words.size() == 4 && !says_folder) {
        CHECK(lines_changed_by(session, at).contains(words[1]));
        ++named;
      }
    }
  }
  CHECK(named >= 6);
}

TEST_CASE("a small repository in a language pickygit never saw gets titles that say the change") {
  const Folder repo = empty_repo();
  write_file(repo.path() + "/src/queue.odin", "push :: proc(q: ^Queue) {\n\tlock(q)\n}\n");
  CHECK(titles_in(repo.path()) == std::vector<std::string>{"add queue"});
  write_file(repo.path() + "/src/pool.odin", "take :: proc(p: ^Pool) {\n\tlock(p)\n}\n");
  write_file(repo.path() + "/src/log.odin", "say :: proc(text: string) {\n\tlock(text)\n}\n");
  committed(repo.path(), "base");
  write_file(repo.path() + "/src/queue.odin",
             "push :: proc(q: ^Queue) {\n\tlock(q)\n\tunlock(q) // proc lock\n}\n");
  CHECK(titles_in(repo.path()) == std::vector<std::string>{"add unlock to queue"});
}
}
