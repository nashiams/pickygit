#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <ranges>
#include <utility>

#include "running.hpp"
namespace pickygit {
struct Running {
  reproc::process leader{};
  std::optional<int> code{};
  ~Running() { static_cast<void>(leader.close(reproc::stream::in)); }
};

namespace {
int told(Running& running) {
  std::uint8_t byte{};
  if (running.leader.read(reproc::stream::err, &byte, sizeof(byte)).second) {
    running.code = reproc::signal::kill;
  }
  return byte;
}

[[noreturn]] void run(const std::vector<std::string>& args) {
  static_cast<void>(setpgrp());
  reproc::options options{};
  options.redirect.in.type = reproc::redirect::discard;
  options.redirect.out.handle = dup(STDOUT_FILENO);
  options.redirect.err.type = reproc::redirect::stdout_;
  reproc::process program{};
  static_cast<void>(dprintf(STDERR_FILENO, "%c", program.start(args, options).value()));
  int status{};
  static_cast<void>(waitpid(program.pid().first, &status, 0));
  const int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  _exit(dprintf(STDERR_FILENO, "%c", code));
}

bool kill_others() {
  const std::map<pid_t, int> signals{{getpid(), SIGKILL}};
  bool found = false;
  for (const pid_t other : check_detail::processes()) {
    const auto ours = signals.find(getsid(other));
    if (other != 0 && other != getpid() && ours != signals.end()) {
      found |= !kill(other, ours->second);
    }
  }
  return found;
}

int end_session() {
  for ([[maybe_unused]] const int turn : std::views::iota(int{}, 1'000)) {
    if (!kill_others()) {
      return EXIT_SUCCESS;
    }
    static_cast<void>(usleep(5'000));
  }
  return EXIT_FAILURE;
}

[[noreturn]] void lead(const std::vector<std::string>& args) {
  static_cast<void>(setsid());
  sigset_t all{};
  static_cast<void>(sigfillset(&all));
  static_cast<void>(sigprocmask(SIG_BLOCK, &all, nullptr));
  if (fork() == 0) {
    run(args);
  }
  static_cast<void>(close(STDERR_FILENO));
  char byte{};
  [[maybe_unused]] const ssize_t closed = read(STDIN_FILENO, &byte, sizeof(byte));
  _exit(end_session());
}
}

check_detail::Launched check_detail::launch(const std::vector<std::string>& args,
                                            reproc::options& options) {
  options.redirect.in.type = reproc::redirect::pipe;
  options.redirect.err.type = reproc::redirect::pipe;
  reproc::process leader{};
  const auto [inside, error] = leader.fork(options);
  if (inside) {
    lead(args);
  }
  if (error) {
    return std::unexpected(error);
  }
  auto running = std::make_shared<Running>(std::move(leader));
  const std::error_code refused(told(*running), std::system_category());
  if (refused) {
    return std::unexpected(refused);
  }
  return running;
}

std::optional<int> Program::wait(std::chrono::milliseconds longest) const {
  const reproc::milliseconds turn(static_cast<int>(longest.count()));
  if (!running->code && running->leader.poll(reproc::event::err, turn).first != 0) {
    const int last = told(*running);
    running->code = running->code.value_or(last);
  }
  return running->code;
}
}
