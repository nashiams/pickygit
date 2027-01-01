#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "app/editor.hpp"
#include "app/session.hpp"
#include "cli/cli.hpp"
#include "core/base.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
#include "core/version.hpp"
#include "json.hpp"
#include "screen.hpp"
#include "terminal.hpp"

namespace pickygit {
namespace {
int usage() {
  std::cerr << "usage: pickygit [--version]\n";
  return static_cast<int>(Exit::usage);
}

int refused(const Error& error) {
  std::cerr << "pickygit: " << error.message << '\n';
  return static_cast<int>(error.exit);
}

int to_stdout(const std::string& text) {
  std::cout << text << std::flush;
  if (!std::cout) {
    std::cerr << "pickygit: cannot write to stdout\n";
    return static_cast<int>(Exit::problems);
  }
  return static_cast<int>(Exit::ok);
}
}

int run_cli(const std::vector<std::string>& args) {
  if (args.size() == 2 && args[1] == "--version") {
    return to_stdout("pickygit " + std::string(version()) + "\n");
  }
  if (args.size() != 1) {
    return usage();
  }
  Result<Session> session = Session::open(".");
  if (!session) {
    return refused(session.error());
  }
  if (in_a_terminal() && !dumb_terminal()) {
    const Result<int> ended = open_screen(std::move(*session));
    return ended ? *ended : refused(ended.error());
  }
  if (!session->notice().empty()) {
    std::cerr << "pickygit: " << session->notice() << '\n';
  }
  const std::vector<ChangedFile>& files = session->changes().files;
  const Links links = links_of(files);
  const Problems found = problems(files, slots_of(files), session->saved().plan, links);
  const int written = to_stdout(plan_json(session->changes(), session->saved(), found, links));
  return found == Problems{.left_out_ids = found.left_out_ids} ? written
                                                               : static_cast<int>(Exit::problems);
}
}
