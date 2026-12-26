#pragma once
#include <unistd.h>

#include <cstddef>
#include <ranges>
#include <string_view>

#include "git/env.hpp"
namespace pickygit {
template <class Entries>
Environment environment_of(const Entries& entries) {
  Environment variables{};
  for (const long at : std::views::iota(long{}, sysconf(_SC_ARG_MAX))) {
    if (entries[at] == nullptr) {
      return variables;
    }
    const std::string_view entry(entries[at]);
    const std::size_t equals = entry.find('=');
    if (equals != std::string_view::npos) {
      variables.emplace_back(entry.substr(0, equals), entry.substr(equals + 1));
    }
  }
  return variables;
}
}
