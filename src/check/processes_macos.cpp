#include <libproc.h>

#include <algorithm>
#include <ranges>
#include <span>

#include "running.hpp"
std::vector<int> pickygit::check_detail::processes() {
  std::vector<int> room(100'000);
  const auto bytes = static_cast<int>(std::span(room).size_bytes());
  const int listed = std::clamp(proc_listallpids(room.data(), bytes), int{}, 100'000);
  const auto found = room | std::views::take(listed);
  return {found.begin(), found.end()};
}
