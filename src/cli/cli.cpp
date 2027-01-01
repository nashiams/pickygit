#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "app/editor.hpp"
#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "cli/cli.hpp"
#include "core/base.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/problems.hpp"
#include "core/version.hpp"
#include "dry_run.hpp"
#include "json.hpp"
#include "screen.hpp"
#include "terminal.hpp"

namespace pickygit {
namespace {
int refused(const Error& error) {
  std::cerr << "pickygit: " << error.message << '\n';
  return static_cast<int>(error.exit);
}

int to_stdout(const std::string& text, bool good = true) {
  std::cout << text << std::flush;
  if (!std::cout) {
    std::cerr << "pickygit: cannot write to stdout\n";
  }
  return static_cast<int>(good && std::cout ? Exit::ok : Exit::problems);
}

int print_json(const Session& session, bool applies) {
  const Changeset& changes = session.changes();
  const Links links = links_of(changes.files);
  const Problems found =
      problems(changes.files, slots_of(changes.files), session.saved().plan, links);
  const bool sound = found == Problems{.left_out_ids = found.left_out_ids};
  if (!applies) {
    return to_stdout(plan_json(changes, session.saved(), found, links), sound);
  }
  const Result<Progress> run = dry_run(session, sound);
  return run ? to_stdout(dry_run_json(found, *run),
                         run->stage == Stage::ready && run->problems.empty())
             : refused(run.error());
}
}

int run_cli(const std::vector<std::string>& args) {
  const std::string command = args.size() == 2 ? args[1] : std::string();
  if (command == "--version") {
    return to_stdout("pickygit " + std::string(version()) + "\n");
  }
  const bool applies = command == "apply";
  if (args.size() != 1 && !applies) {
    std::cerr << "usage: pickygit [apply | --version]\n";
    return static_cast<int>(Exit::usage);
  }
  Result<Session> session = Session::open(".");
  if (!session) {
    return refused(session.error());
  }
  if (in_a_terminal() && !dumb_terminal()) {
    const Result<int> ended = open_screen(std::move(*session), applies);
    return ended ? *ended : refused(ended.error());
  }
  if (!session->notice().empty()) {
    std::cerr << "pickygit: " << session->notice() << '\n';
  }
  return print_json(*session, applies);
}
}
