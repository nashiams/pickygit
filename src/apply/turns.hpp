#pragma once
#include <deque>
#include <functional>
#include <optional>

#include "check/check.hpp"
#include "core/base.hpp"
namespace pickygit {
class Turns {
 public:
  using Task = std::function<Result<void>()>;
  using Then = std::function<Result<void>(int)>;
  void add(Task task);
  Result<void> run(const Command& command, Then then);
  Result<void> step();

 private:
  std::deque<Task> tasks_{};
  std::optional<Program> running_{};
  Then then_{};
};
}
