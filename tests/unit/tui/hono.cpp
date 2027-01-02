#include <algorithm>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "core/json/plan_json.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "hono.hpp"
#include "session/sessions.hpp"

namespace pickygit {
const Hono& hono() {
  static const Hono kept = [] {
    const Folder repo = real_change("hono", "602ee7762c..92a154668f");
    const std::string text = file_text("tests/fixtures/plans/hono.json");
    const nlohmann::json json = nlohmann::json::parse(text);
    Hono made{.files = opened(repo.path()).changes().files};
    plan_detail::Graph& waits = made.links.waits.emplace_back(made.files.size());
    for (const nlohmann::json& wait : json.at("waits")) {
      waits[wait.at(0).get<std::size_t>()].push_back(wait.at(1).get<std::uint32_t>());
    }
    made.plan = read_plan_json(text, made.files).value_or(SavedPlan{}).plan;
    for (const nlohmann::json& commit : json.at("commits")) {
      made.facts.push_back({.lines = commit.at("facts").get<std::vector<std::string>>(),
                            .flag = commit.at("flag").get<bool>(),
                            .reading = commit.at("reading").get<ReadingLevel>(),
                            .needs = commit.at("imports").get<std::vector<std::uint32_t>>()});
    }
    for (const nlohmann::json& row : json.at("log")) {
      made.log.push_back({row.at("id").get<std::string>(), row.at("subject").get<std::string>()});
    }
    return made;
  }();
  return kept;
}

State as_drafts(State state) {
  std::ranges::for_each(state.plan, [](PlanRow& row) { row.draft = true; });
  return state;
}

State screen_of(const Plan& planned, View view) {
  State state = as_drafts(opened(hono().files, hono().links, planned, Style{}));
  state.view = view;
  state.repo = "hono";
  state.branch = "main";
  state.log = hono().log;
  return state;
}

State saved_screen(View view) {
  State state = screen_of(hono().plan, view);
  for (std::size_t at = 0; at < state.plan.size(); ++at) {
    state.plan[at].facts = hono().facts[at];
  }
  return state;
}
}
