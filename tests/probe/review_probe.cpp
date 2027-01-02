#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "check/check.hpp"
#include "core/base.hpp"
#include "tui/tui.hpp"

bool binary_streams();

namespace {
constexpr std::size_t quiet = 100;

void held(std::vector<std::string> command, const std::string& step) {
  command.push_back(step);
  const pickygit::Result<pickygit::Program> program =
      pickygit::start({.args = std::move(command), .folder = ".", .log = step + ".log"});
  PICKYGIT_ASSERT(program.has_value());
  const bool ended = program->wait(std::chrono::minutes(2)).has_value();
  PICKYGIT_ASSERT(ended);
}

pickygit::State prepared(pickygit::State state, std::size_t turn,
                         const std::vector<std::string>& command) {
  pickygit::ApplyPopup& popup = std::get<pickygit::ApplyPopup>(state.popup);
  if (popup.done == 0) {
    popup.done = 1;
  } else if (!popup.problems.empty() || turn < quiet) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } else if (turn == quiet) {
    held(command, "problem");
    popup.problems = {{.what = "#1 the title"}};
  } else {
    held(command, "ready");
    popup.stage = pickygit::ApplyStage::ready;
  }
  return state;
}

pickygit::State written(pickygit::State state, const std::vector<std::string>& command) {
  held(command, "written");
  state.message = pickygit::written_words(state.plan.size(), "refs/a/1");
  state.plan.resize(1);
  state.listed = {0};
  return state;
}
}

int main(int argc, char* argv[]) {
  const bool binary = binary_streams();
  PICKYGIT_ASSERT(binary);
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  const std::vector<std::string> command(args.begin() + 1, args.end());
  std::size_t turn{};
  pickygit::State shown{
      .plan = std::vector<pickygit::PlanRow>(2), .focus = pickygit::Panel::files, .listed = {0, 1}};
  return pickygit::review(std::move(shown),
                          [&command, &turn](pickygit::State state, const pickygit::Action& action) {
                            if (std::holds_alternative<pickygit::Step>(action)) {
                              std::abort();
                            }
                            if (std::holds_alternative<pickygit::PrepareApply>(action)) {
                              return prepared(std::move(state), ++turn, command);
                            }
                            if (std::holds_alternative<pickygit::WriteCommits>(action)) {
                              return written(std::move(state), command);
                            }
                            if (!std::holds_alternative<pickygit::CancelApply>(action) &&
                                !std::holds_alternative<std::monostate>(action)) {
                              PICKYGIT_ASSERT(state.plan.size() == 1);
                            }
                            return state;
                          });
}
