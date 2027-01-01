#pragma once
#include <chrono>
#include <ranges>
#include <thread>
namespace pickygit {
template <typename Attempt>
auto patiently(const Attempt& attempt) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  auto result = attempt();
  for ([[maybe_unused]] const int turn : std::views::iota(0, 40)) {
    if (!result && std::chrono::steady_clock::now() < end) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      result = attempt();
    }
  }
  return result;
}
}
