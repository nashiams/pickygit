#pragma once
#include <string>
#include <vector>
namespace pickygit {
struct Entry {
  std::string path{};
  std::string mode{};
  std::string id{};
  std::string text{};
};
struct TreeStep {
  std::vector<std::string> removed{};
  std::vector<Entry> entries{};
};
}
