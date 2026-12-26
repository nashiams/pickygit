#pragma once
#include <string>
#include <vector>
namespace pickygit {
struct Logged {
  std::string subject{};
  std::vector<std::string> files{};
  bool operator==(const Logged&) const = default;
};
struct History {
  std::vector<Logged> commits{};
  bool commitlint{};
  std::string template_line{};
  bool operator==(const History&) const = default;
};
}
