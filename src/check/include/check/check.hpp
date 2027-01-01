#pragma once
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/base.hpp"
namespace pickygit {
struct Command {
  std::vector<std::string> args{};
  std::string folder{};
  std::vector<std::string> env{};
  std::string log{};
};
struct Running;
class Program {
 public:
  Program(Program&&) = default;
  Program& operator=(Program&&) = default;
  std::optional<int> wait(std::chrono::milliseconds longest) const;

 private:
  explicit Program(std::shared_ptr<Running> started) : running(std::move(started)) {}
  friend Result<Program> start(const Command& command);
  std::shared_ptr<Running> running;
};
Result<Program> start(const Command& command);
std::string build_script(const std::string& command);
}
