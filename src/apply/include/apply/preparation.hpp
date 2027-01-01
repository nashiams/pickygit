#pragma once
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "core/base.hpp"
namespace pickygit {
class Session;
enum class Stage { titles, trees, builds, ready };
struct Refusal {
  std::size_t commit{};
  bool build{};
  std::vector<std::string> lines{};
  std::string log{};
};
struct Progress {
  Stage stage{};
  std::size_t done{};
  std::size_t all{};
  std::string command{};
  bool signs{};
  std::vector<Refusal> problems{};
  std::vector<std::string> warnings{};
};
class Preparation {
 public:
  explicit Preparation(const Session& session);
  Preparation(Preparation&&) = default;
  Preparation& operator=(Preparation&&) = default;
  const Progress& progress() const;
  Result<void> work();

 private:
  friend Result<std::string> apply(Session& session, const Preparation& prepared);
  class Work;
  std::shared_ptr<Work> work_;
};
Result<std::string> apply(Session& session, const Preparation& prepared);
}
