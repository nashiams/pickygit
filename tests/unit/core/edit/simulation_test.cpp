#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "app/session.hpp"
#include "core/diff/diff.hpp"
#include "core/edit/edit.hpp"
#include "core/edit/model.hpp"
#include "core/json/plan_json.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "corpus.hpp"
#include "edits.hpp"
#include "fixture.hpp"
#include "session/sessions.hpp"

namespace pickygit {
namespace {
struct Dice {
  std::mt19937 random;

  std::uint32_t below(std::size_t limit) {
    return static_cast<std::uint32_t>(random() % static_cast<std::uint32_t>(limit));
  }
};

std::vector<Piece> some_pieces(Dice& dice, std::span<const Slot> slots) {
  std::vector<Piece> pieces;
  const std::uint32_t count = 1 + dice.below(3);
  for (std::uint32_t at = 0; at < count; ++at) {
    Piece& piece = pieces.emplace_back(Piece{.slot = dice.below(slots.size())});
    const Slot& slot = slots[piece.slot];
    for (std::uint32_t line = 0; slot.hunk && slot.signs.size() > 1 && line < slot.signs.size();
         ++line) {
      if (dice.below(2) == 0) {
        piece.lines.push_back(line);
      }
    }
  }
  return pieces;
}

Step random_step(Dice& dice, std::span<const Slot> slots, std::size_t commits) {
  const std::vector<std::string> words{"", "feat: a", "fix: b\nmore"};
  const std::uint32_t commit = dice.below(commits + 2);
  const std::uint32_t kind = dice.below(16);
  if (kind < 6) {
    const Spot to = kind < 4 ? in(commit) : kind == 4 ? unplaced : left_out;
    return Edit{Move{.pieces = some_pieces(dice, slots), .to = to}};
  }
  const std::vector<Step> others{
      Edit{MoveToNew{.pieces = some_pieces(dice, slots), .below = commit}},
      Edit{Squash{.commit = commit, .keep_lower = dice.below(2) == 0}},
      Edit{Swap{.lower = commit}},
      Edit{Reword{.commit = commit, .title = words[dice.below(3)], .body = words[dice.below(3)]}},
      Edit{SetNote{.commit = commit, .note = words[dice.below(3)]}},
      Edit{AddComment{.commit = commit, .comment = {.text = words[dice.below(3)]}}},
      Edit{MarkReviewed{.commit = commit, .reviewed = dice.below(4) != 0}},
      Edit{MarkReviewed{.commit = commit, .reviewed = true}},
      Undo{},
      Redo{}};
  return others[kind - 6];
}

struct Moved {
  std::vector<ChangedFile> files;
  std::vector<FileDiff> moved;
};

FileDiff moved_in(const FileDiff& diff, std::uint32_t after) {
  return FileDiff{.old_path = diff.new_path,
                  .new_path = diff.new_path,
                  .old_mode = diff.new_mode,
                  .new_mode = diff.new_mode,
                  .hunks = {Hunk{.old_start = after,
                                 .old_count = 0,
                                 .new_start = after + 1,
                                 .new_count = 1,
                                 .lines = {"+pickygit"}}}};
}

Moved grown(const std::vector<ChangedFile>& files, const Slot& slot) {
  Moved next{.files = files, .moved = {}};
  FileDiff& diff = next.files[slot.file].diff;
  Hunk& hunk = diff.hunks[*slot.hunk];
  const auto kept = std::ranges::count_if(hunk.lines, [](const std::string& line) {
    return line.starts_with(' ') || line.starts_with('+');
  });
  const std::uint32_t at = hunk.new_start + static_cast<std::uint32_t>(kept);
  hunk.lines.emplace_back("+pickygit");
  for (std::size_t later = *slot.hunk + 1; later < diff.hunks.size(); ++later) {
    diff.hunks[later].new_start += 1;
  }
  next.moved.push_back(moved_in(diff, at - 1));
  return next;
}

Moved topped(const std::vector<ChangedFile>& files, std::uint32_t file) {
  Moved next{.files = files, .moved = {}};
  FileDiff& diff = next.files[file].diff;
  for (Hunk& hunk : diff.hunks) {
    hunk.new_start += 1;
  }
  diff.hunks.insert(diff.hunks.begin(),
                    Hunk{.old_start = 1, .new_start = 1, .new_count = 1, .lines = {"+pickygit"}});
  next.moved.push_back(moved_in(diff, 0));
  return next;
}

void check_carry(const std::vector<ChangedFile>& files, Plan planned, Dice& dice) {
  const std::vector<Slot> slots = slots_of(files);
  for (Commit& commit : planned.commits) {
    commit.reviewed = true;
  }
  CHECK(carried(files, planned, {}, files) == planned);
  std::set<std::uint32_t> topped_files;
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    CAPTURE(slot);
    const FileDiff& diff = files[slots[slot].file].diff;
    if (!slots[slot].hunk || diff.new_mode.empty() || dice.below(slots.size()) >= 8) {
      continue;
    }
    std::vector<Spot> spots = planned.spots[slot];
    const Spot first = spots[0];
    spots.resize(width(slots[slot]), first);
    Plan expected = planned;
    for (const Spot& spot : spots) {
      if (spot.held == Held::commit) {
        expected.commits[spot.commit].reviewed = false;
      }
    }
    spots.push_back(unplaced);
    expected.spots[slot] = canonical(spots);
    const Moved bigger = grown(files, slots[slot]);
    CHECK(carried(files, planned, bigger.moved, bigger.files) == expected);
    if (!diff.old_mode.empty() && topped_files.insert(slots[slot].file).second) {
      const Moved lower = topped(files, slots[slot].file);
      Plan shifted = planned;
      const auto top = std::ranges::find(slots, slots[slot].file, &Slot::file) - slots.begin();
      shifted.spots.insert(shifted.spots.begin() + top, std::vector<Spot>{unplaced});
      CHECK(carried(files, planned, lower.moved, lower.files) == shifted);
    }
  }
}

std::string layout_text(std::span<const ChangedFile> files, const Plan& planned) {
  std::string text;
  for (const std::string& line : laid_out(files, planned)) {
    text += "\n" + line;
  }
  return text;
}

std::size_t kind_of(const Step& step) {
  return std::holds_alternative<Edit>(step) ? std::get<Edit>(step).index()
                                            : std::variant_size_v<Edit> + step.index() - 1;
}

void simulate(const Session& session, std::uint32_t seed, std::uint32_t steps,
              std::set<std::size_t>& kinds) {
  CAPTURE(seed);
  const std::vector<ChangedFile>& files = session.changes().files;
  const std::vector<Slot> slots = slots_of(files);
  Dice dice{.random = std::mt19937(seed)};
  const SavedPlan& saved = session.saved();
  EditHistory history{.now = saved, .start = saved.plan, .done = {}, .undone = {}};
  Story story{.now = model_of(slots, saved.plan), .done = {}, .undone = {}};
  std::string log = write_plan_json(files, slots_of(files), saved);
  for (std::uint32_t at = 0; at < steps; ++at) {
    CAPTURE(at);
    const Step step = random_step(dice, slots, history.now.plan.commits.size());
    const std::uint64_t before = history.now.version;
    const bool took = take_step(slots, history, step);
    REQUIRE(took == story.take(step));
    INFO("pickygit:" << layout_text(files, history.now.plan));
    INFO("model:" << layout_text(files, plan_of(story.now)));
    REQUIRE(history.now.plan == plan_of(story.now));
    REQUIRE(history.now.version == before + (took ? 1 : 0));
    log += took ? log_line(files, slots_of(files), before, step) : "";
    if (took) {
      kinds.insert(kind_of(step));
    }
  }
  const std::optional<Log> read = read_log(log, files);
  REQUIRE(read);
  CHECK(read->good == log.size());
  CHECK(read->history.now == history.now);
  check_carry(files, history.now.plan, dice);
  std::uint32_t undone = 0;
  while (undone < steps && take_step(slots, history, Undo{})) {
    ++undone;
  }
  CHECK(history.now.plan == saved.plan);
}

using Changes = std::vector<std::pair<std::string, std::string>>;

std::size_t simulate_all(const Changes& changes, std::uint32_t seeds, std::uint32_t steps) {
  std::set<std::size_t> kinds;
  for (const auto& [repo, range] : changes) {
    CAPTURE(repo);
    CAPTURE(range);
    const Folder folder = real_change(repo, range);
    const Session session = opened(folder.path());
    for (std::uint32_t seed = 1; seed <= seeds; ++seed) {
      simulate(session, seed, steps, kinds);
    }
  }
  return kinds.size();
}

constexpr std::size_t every_kind = std::variant_size_v<Edit> + std::variant_size_v<Step> - 1;
}

TEST_CASE("random edits, undos and redos on real changes keep the plan whole") {
  CHECK(simulate_all({{"flask", "514fc6b3e8..7203feabf7"},
                      {"cobra", "db3ddb5cf4..c8289c1030"},
                      {"cobra", "adbc881390..7e34714457"}},
                     2, 80) == every_kind);
}

TEST_CASE("a long mixed list of edits, replayed at once, ends where doing them one by one does") {
  const Folder folder = real_change("cobra", "adbc881390..7e34714457");
  const Session planned = opened(folder.path());
  const std::vector<Slot> slots = slots_of(planned.changes().files);
  Dice dice{.random = std::mt19937(7)};
  std::vector<Edit> edits;
  std::set<std::size_t> kinds;
  std::size_t refused = 0;
  Plan one_by_one = planned.saved().plan;
  for (std::uint32_t at = 0; at < 1000; ++at) {
    const Step step = random_step(dice, slots, one_by_one.commits.size());
    if (!std::holds_alternative<Edit>(step)) {
      continue;
    }
    edits.push_back(std::get<Edit>(step));
    std::optional<Plan> next = edited(slots, one_by_one, edits.back());
    if (next) {
      kinds.insert(edits.back().index());
      one_by_one = std::move(*next);
    } else {
      ++refused;
    }
  }
  CHECK(kinds.size() == std::variant_size_v<Edit>);
  CHECK(refused > 0);
  CHECK(replayed(slots, planned.saved().plan, edits) == one_by_one);
}

TEST_CASE("a long run of squashes, replayed at once, ends where one by one does, none empty") {
  const Folder folder = real_change("hono", "602ee7762c..92a154668f");
  const std::vector<Slot> slots = slots_of(opened(folder.path()).changes().files);
  REQUIRE(slots.size() > 50);
  Plan apart{.commits = std::vector<Commit>(slots.size()), .spots = {}};
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    apart.spots.push_back({in(slot)});
  }
  Dice dice{.random = std::mt19937(7)};
  std::vector<Edit> edits;
  Plan one_by_one = apart;
  for (std::size_t left = slots.size(); left > 2; --left) {
    edits.emplace_back(Squash{.commit = 1 + dice.below(left - 1), .keep_lower = true});
    one_by_one = edited(slots, one_by_one, edits.back()).value_or(Plan{});
    REQUIRE(one_by_one.commits.size() == left - 1);
  }
  const Plan replay = replayed(slots, apart, edits);
  CHECK(replay == one_by_one);
  CHECK(replay.commits.size() == 2);
  CHECK(pieces_of(replay).size() == 2);
}

TEST_CASE("random edits on every quick change, longer" * doctest::timeout(600) *
          doctest::test_suite("heavy")) {
  Changes changes;
  const std::string rows = file_text("tests/corpus/changes.tsv");
  for (const auto line : std::views::split(rows, '\n')) {
    std::vector<std::string> fields;
    for (const auto field : std::views::split(line, '\t')) {
      fields.emplace_back(field.begin(), field.end());
    }
    if (fields.size() == 5 && fields[4] == "quick") {
      changes.emplace_back(fields[0], fields[1] + ".." + fields[2]);
    }
  }
  REQUIRE(changes.size() >= 6);
  CHECK(simulate_all(changes, 20, 300) == every_kind);
}
}
