#include <CLI/App.hpp>
#include <algorithm>
#include <iostream>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include "cli/cli.hpp"
#include "core/base.hpp"
#include "core/version.hpp"

namespace pickygit {
namespace {
int usage() {
  std::cerr << "usage: pickygit --version\n";
  return static_cast<int>(Exit::usage);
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
}

int run_cli(const std::vector<std::string>& args, bool binary) {
  if (!binary) {
    std::cerr << "pickygit: cannot set binary output\n";
    return static_cast<int>(Exit::problems);
  }
  if (!wants_version(args).value_or(false)) {
    return usage();
  }
  std::cout << "pickygit " << version() << '\n' << std::flush;
  if (!std::cout) {
    std::cerr << "pickygit: cannot write to stdout\n";
    return static_cast<int>(Exit::problems);
  }
  return static_cast<int>(Exit::ok);
}
}
