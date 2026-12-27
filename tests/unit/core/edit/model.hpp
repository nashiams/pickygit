#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <numeric>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/edit/edit.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "edits.hpp"

namespace pickygit {
struct Where {
  Held held{};
  std::uint32_t id{};
  auto operator<=>(const Where&) const = default;
};

struct Kept {
  std::uint32_t id{};
  Commit commit{};
};

struct Model {
  std::vector<Kept> commits;
  std::vector<std::vector<Where>> lines;
  std::uint32_t next_id{};
};

inline std::uint32_t width(const Slot& slot) {
  return static_cast<std::uint32_t>(std::max<std::size_t>(slot.signs.size(), 1));
}

inline std::vector<Spot> canonical(std::vector<Spot> spots) {
  if (std::ranges::all_of(spots, [&spots](const Spot& spot) { return spot == spots[0]; })) {
    spots.resize(1);
  }
  return spots;
}

inline Model model_of(std::span<const Slot> slots, const Plan& planned) {
  Model model;
  for (const Commit& commit : planned.commits) {
    model.commits.push_back(Kept{.id = model.next_id++, .commit = commit});
  }
  for (std::uint32_t slot = 0; slot < slots.size(); ++slot) {
    const std::vector<Spot>& spots = planned.spots[slot];
    std::vector<Where>& lines = model.lines.emplace_back();
    for (std::uint32_t line = 0; line < width(slots[slot]); ++line) {
      const Spot spot = spots[spots.size() > 1 ? line : 0];
      const bool held = spot.held == Held::commit;
      lines.push_back(Where{.held = spot.held, .id = held ? model.commits[spot.commit].id : 0});
    }
  }
  return model;
}

inline Plan plan_of(const Model& model) {
  Plan planned;
  std::map<std::uint32_t, std::uint32_t> at;
  for (const Kept& kept : model.commits) {
    at[kept.id] = static_cast<std::uint32_t>(planned.commits.size());
    planned.commits.push_back(kept.commit);
  }
  for (const std::vector<Where>& lines : model.lines) {
    std::vector<Spot> spots;
    for (const Where& where : lines) {
      spots.push_back(where.held == Held::commit ? in(at[where.id]) : Spot{.held = where.held});
    }
    planned.spots.push_back(canonical(spots));
  }
  return planned;
}

inline void unmark(Model& model, const Where& where) {
  for (Kept& kept : model.commits) {
    if (where.held == Held::commit && kept.id == where.id) {
      kept.commit.reviewed = false;
    }
  }
}

inline void place(Model& model, std::span<const Piece> pieces, const Where& to) {
  for (const Piece& piece : pieces) {
    std::vector<Where>& lines = model.lines[piece.slot];
    std::vector<std::uint32_t> which = piece.lines;
    if (which.empty()) {
      which.resize(lines.size());
      std::iota(which.begin(), which.end(), 0U);
    }
    for (const std::uint32_t line : which) {
      if (lines[line] != to) {
        unmark(model, lines[line]);
        unmark(model, to);
        lines[line] = to;
      }
    }
  }
}

inline std::string paragraphs(const std::vector<std::string>& texts) {
  std::string text;
  for (const std::string& part : texts) {
    if (!part.empty()) {
      text += (text.empty() ? "" : "\n\n") + part;
    }
  }
  return text;
}

struct Act {
  Model& model;

  [[nodiscard]] bool has(std::uint32_t commit) const { return commit < model.commits.size(); }

  void operator()(const Move& move) const {
    if (move.to.held != Held::commit) {
      place(model, move.pieces, Where{.held = move.to.held});
    } else if (has(move.to.commit)) {
      place(model, move.pieces,
            Where{.held = Held::commit, .id = model.commits[move.to.commit].id});
    }
  }
  void operator()(const MoveToNew& move) const {
    if (move.below <= model.commits.size()) {
      const std::uint32_t id = model.next_id++;
      model.commits.insert(model.commits.begin() + move.below, Kept{.id = id});
      place(model, move.pieces, Where{.held = Held::commit, .id = id});
    }
  }
  void operator()(const Squash& squash) const {
    if (squash.commit == 0 || !has(squash.commit)) {
      return;
    }
    const Kept upper = model.commits[squash.commit];
    Commit& lower = model.commits[squash.commit - 1].commit;
    lower.body = squash.keep_lower
                     ? lower.body
                     : paragraphs({lower.body, upper.commit.title, upper.commit.body});
    lower.note = paragraphs({lower.note, upper.commit.note});
    lower.comments.insert(lower.comments.end(), upper.commit.comments.begin(),
                          upper.commit.comments.end());
    lower.reviewed = false;
    for (std::vector<Where>& lines : model.lines) {
      std::ranges::replace(lines, Where{.held = Held::commit, .id = upper.id},
                           Where{.held = Held::commit, .id = model.commits[squash.commit - 1].id});
    }
    model.commits.erase(model.commits.begin() + squash.commit);
  }
  void operator()(const Swap& swap) const {
    if (has(swap.lower + 1)) {
      std::swap(model.commits[swap.lower], model.commits[swap.lower + 1]);
    }
  }
  void operator()(const Reword& reword) const {
    if (has(reword.commit)) {
      model.commits[reword.commit].commit.title = reword.title;
      model.commits[reword.commit].commit.body = reword.body;
    }
  }
  void operator()(const SetNote& note) const {
    if (has(note.commit)) {
      model.commits[note.commit].commit.note = note.note;
    }
  }
  void operator()(const AddComment& add) const {
    if (has(add.commit)) {
      model.commits[add.commit].commit.comments.push_back(add.comment);
    }
  }
  void operator()(const MarkReviewed& mark) const {
    if (has(mark.commit)) {
      model.commits[mark.commit].commit.reviewed = mark.reviewed;
    }
  }
};

inline void drop_empty(Model& model) {
  std::set<std::uint32_t> used;
  for (const std::vector<Where>& lines : model.lines) {
    for (const Where& where : lines) {
      if (where.held == Held::commit) {
        used.insert(where.id);
      }
    }
  }
  std::erase_if(model.commits, [&used](const Kept& kept) { return !used.contains(kept.id); });
}

struct Story {
  Model now;
  std::vector<Model> done;
  std::vector<Model> undone;

  bool take(const Step& step) {
    if (std::holds_alternative<Edit>(step)) {
      Model next = now;
      std::visit(Act{.model = next}, std::get<Edit>(step));
      drop_empty(next);
      if (plan_of(next) == plan_of(now)) {
        return false;
      }
      done.push_back(std::exchange(now, std::move(next)));
      undone.clear();
      return true;
    }
    const bool undo = std::holds_alternative<Undo>(step);
    std::vector<Model>& from = undo ? done : undone;
    std::vector<Model>& to = undo ? undone : done;
    if (from.empty()) {
      return false;
    }
    to.push_back(std::exchange(now, from.back()));
    from.pop_back();
    return true;
  }
};
}
