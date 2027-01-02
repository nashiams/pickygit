#include <iostream>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "agent/answers.hpp"
#include "agent/commands.hpp"
#include "app/editor.hpp"
#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "cli/cli.hpp"
#include "core/base.hpp"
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
  const Problems found = problems_of(session);
  if (!applies) {
    return to_stdout(plan_json(session, found), sound(found));
  }
  const Result<Progress> run = dry_run(session, sound(found));
  return run ? to_stdout(dry_run_json(found, *run),
                         run->stage == Stage::ready && run->problems.empty())
             : refused(run.error());
}
}

int run_cli(const std::vector<std::string>& args) {
  const std::string word = args.size() == 2 ? args[1] : std::string();
  if (word == "--version") {
    return to_stdout("pickygit " + std::string(version()) + "\n");
  }
  const bool applies = word == "apply";
  const bool shows = word == "show";
  const std::optional<AgentCommand> command =
      command_of(std::span<const std::string>(args | std::views::drop(1)));
  if (args.size() != 1 && !applies && !shows && !command) {
    std::cerr
        << "usage: pickygit [apply | show [N] | move HUNK... --to N|new | msg N TITLE [BODY] | "
           "note N TEXT | undo | --version]\n";
    return static_cast<int>(Exit::usage);
  }
  Result<Session> session = Session::open(".");
  if (!session) {
    return refused(session.error());
  }
  if (!shows && !command && in_a_terminal() && !dumb_terminal()) {
    const Result<int> ended = open_screen(std::move(*session), applies);
    return ended ? *ended : refused(ended.error());
  }
  if (!session->notice().empty()) {
    std::cerr << "pickygit: " << session->notice() << '\n';
  }
  if (command) {
    const Result<std::string> answer = run_command(*session, *command);
    return answer ? to_stdout(*answer) : refused(answer.error());
  }
  const Result<void> seen = shows ? looked(*session) : Result<void>();
  return seen ? print_json(*session, applies) : refused(seen.error());
}
}
