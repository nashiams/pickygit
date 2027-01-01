#include <chrono>
#include <utility>

#include "turns.hpp"
namespace pickygit {
namespace {
constexpr std::chrono::milliseconds longest_wait{50};
}

void Turns::add(Task task) { tasks_.push_back(std::move(task)); }

Result<void> Turns::run(const Command& command, Then then) {
  return start(command).transform([&](Program started) {
    running_ = std::move(started);
    then_ = std::move(then);
  });
}

Result<void> Turns::step() {
  Result<void> done{};
  if (!running_ && !tasks_.empty()) {
    const Task task = std::move(tasks_.front());
    tasks_.pop_front();
    done = task();
  }
  if (const std::optional<int> code = running_ ? running_->wait(longest_wait) : std::nullopt) {
    running_.reset();
    done = std::exchange(then_, {})(*code);
  }
  if (!done) {
    tasks_.clear();
  }
  return done;
}
}
