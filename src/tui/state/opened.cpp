#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/title/title.hpp"
#include "state/state.hpp"
#include "tui/tui.hpp"
namespace pickygit {
namespace tui_detail {
namespace {
std::string order_words(const OutOfOrder& wrong) {
  if (wrong.mate == 0) {
    return "needs #" + std::to_string(wrong.needs) + " first · move it up: ctrl+k";
  }
  const std::string mate = "#" + std::to_string(wrong.mate);
  return "needs " + mate + ", which needs it too · " +
         (wrong.mate == wrong.n + 1 ? "squash them: s on " + mate
                                    : "move " + mate + " down: ctrl+j");
}

std::size_t start_of(const std::vector<PlanRow>& plan) {
  std::size_t first = plan.size();
  for (std::size_t at = 0; at < plan.size(); ++at) {
    if (plan[at].reviewed) {
      continue;
    }
    if (plan[at].facts.reading == ReadingLevel::closely) {
      return at;
    }
    first = std::min(first, at);
  }
  return first == plan.size() ? 0 : first;
}

PlanRow row_of(const Commit& commit, std::string draft, std::uint64_t lines, Facts noted) {
  PlanRow row{.title = commit.title.empty() ? std::move(draft) : commit.title,
              .draft = commit.title.empty(),
              .lines = lines,
              .facts = std::move(noted),
              .problem = {},
              .note = commit.note,
              .comments = {},
              .reviewed = commit.reviewed};
  for (const Comment& comment : commit.comments) {
    row.comments.push_back(comment.text);
  }
  return row;
}
}
}

State opened(std::span<const ChangedFile> files, const Plan& planned, const Style& style) {
  const std::vector<std::string> titles = drafts(files, planned, style);
  const Links links = links_of(files);
  const std::vector<Facts> noted = facts(files, planned, links);
  const Counts counts = count(files, planned);
  const Problems found = problems(files, planned, links);
  State state{};
  for (const ChangedFile& file : files) {
    state.files.push_back(file.diff);
  }
  for (std::size_t at = 0; at < planned.commits.size(); ++at) {
    state.plan.push_back(
        tui_detail::row_of(planned.commits[at], titles[at], counts.commits[at].lines, noted[at]));
    state.reviewed += state.plan.back().reviewed ? 1U : 0U;
    state.changing +=
        !state.plan.back().reviewed && noted[at].reading == ReadingLevel::closely ? 1U : 0U;
  }
  for (const NeedsLeftOut& missing : found.left_out) {
    state.plan[missing.n - 1].problem =
        "needs " + missing.hunk + ", which is left out · place it: ctrl+p in [2]";
  }
  for (const OutOfOrder& wrong : found.order) {
    state.plan[wrong.n - 1].problem = tui_detail::order_words(wrong);
  }
  state.problems = found.order.size() + found.unplaced.size() + found.left_out.size();
  state.tree = tui_detail::tree_of(files, planned);
  const std::size_t start = tui_detail::start_of(state.plan);
  state.at[static_cast<std::size_t>(std::to_underlying(Panel::plan))] = start;
  const std::vector<std::vector<Holding>> held = holdings(files, planned);
  state.open = held.empty() ? 0 : held[start].front().file;
  return state;
}
}
