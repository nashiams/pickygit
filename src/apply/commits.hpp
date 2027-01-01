#pragma once
#include <string>
#include <vector>

#include "core/base.hpp"
namespace pickygit {
class Session;
struct ReadyCommit {
  std::string message{};
  std::string tree{};
};
Result<std::string> write_commits(const Session& planned, const std::vector<ReadyCommit>& commits,
                                  bool sign);
}
