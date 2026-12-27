#pragma once
#include <cstddef>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"
namespace pickygit {
enum class View { normal, half, full };
struct Size {
  std::size_t width{};
  std::size_t height{};
};
struct State {
  std::vector<FileDiff> files{};
  std::size_t open{};
  View view{};
  std::string message{};
};
std::string render(const State& state, Size size);
std::string looks(const State& state, Size size);
}
