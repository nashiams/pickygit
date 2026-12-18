#include <CLI/App.hpp>
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <nlohmann/json.hpp>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "app/plan.hpp"
#include "cli/cli.hpp"
#include "core/base.hpp"
#include "core/diff/utf8.hpp"
#include "core/plan/plan.hpp"
#include "core/version.hpp"

namespace pickygit {
namespace {
int usage() {
  std::cerr << "usage: pickygit [--version]\n";
  return static_cast<int>(Exit::usage);
}

int to_stdout(const std::string& text) {
  std::cout << text << std::flush;
  if (!std::cout) {
    std::cerr << "pickygit: cannot write to stdout\n";
    return static_cast<int>(Exit::problems);
  }
  return static_cast<int>(Exit::ok);
}

std::optional<bool> wants_version(const std::vector<std::string>& args) {
  const auto given = args | std::views::drop(1);
  if (std::ranges::any_of(given, [](const std::string& arg) { return arg.contains('='); })) {
    return std::nullopt;
  }
  std::vector<std::string> reversed(given.begin(), given.end());
  std::ranges::reverse(reversed);
  bool asked = false;
  CLI::App app;
  app.allow_windows_style_options(false);
  app.add_flag("--version", asked)->multi_option_policy(CLI::MultiOptionPolicy::Throw);
  try {
    app.parse(reversed);
  } catch (const CLI::Error&) {
    return std::nullopt;
  }
  if (given.size() != (asked ? 1U : 0U)) {
    return std::nullopt;
  }
  return asked;
}

std::string plan_json(const Planned& planned) {
  const Counts counts = count(planned.files, planned.plan);
  nlohmann::ordered_json commits = nlohmann::ordered_json::array();
  for (std::size_t at = 0; at < counts.commits.size(); ++at) {
    nlohmann::ordered_json commit = {
        {"n", at + 1}, {"files", counts.commits[at].files}, {"lines", counts.commits[at].lines}};
    if (planned.plan.commits[at].mechanical) {
      commit["kind"] = "mechanical";
    }
    commits.push_back(std::move(commit));
  }
  nlohmann::ordered_json branch = nullptr;
  if (planned.branch) {
    branch = escape_non_utf8(*planned.branch);
  }
  const nlohmann::ordered_json json = {
      {"schema", 1},
      {"plan", 1},
      {"branch", branch},
      {"base", planned.base},
      {"files", counts.total.files},
      {"lines", counts.total.lines},
      {"binary", {{"files", counts.binary_files}, {"bytes", counts.binary_bytes}}},
      {"problems", nlohmann::ordered_json::array()},
      {"commits", commits}};
  return json.dump() + "\n";
}
}

int run_cli(const std::vector<std::string>& args, bool binary) {
  if (!binary) {
    std::cerr << "pickygit: cannot set binary output\n";
    return static_cast<int>(Exit::problems);
  }
  const std::optional<bool> asked = wants_version(args);
  if (!asked) {
    return usage();
  }
  if (*asked) {
    return to_stdout("pickygit " + std::string(version()) + "\n");
  }
  const Result<Planned> planned = plan_uncommitted(".");
  if (!planned) {
    std::cerr << "pickygit: " << planned.error().message << '\n';
    return static_cast<int>(planned.error().exit);
  }
  return to_stdout(plan_json(*planned));
}
}
