#pragma once
#include <doctest/doctest.h>

#include <chrono>
#include <optional>
#include <ranges>
#include <string>
#include <thread>

#include "check/check.hpp"
#include "core/base.hpp"
#include "fixture.hpp"

namespace pickygit {
constexpr std::chrono::seconds enough{30};
inline const std::string leaves_a_child =
    "perl -e 'setpgrp; $| = 1; print qq($$\\n); sleep 120' > child & ";

inline Command shell(const std::string& folder, const std::string& text) {
  return {.args = {"git", "-c", "alias.check=!" + text, "check"},
          .folder = folder,
          .log = folder + "/log"};
}

inline std::optional<int> code_of(const Command& command) {
  const Result<Program> program = start(command);
  return program ? program->wait(enough) : std::nullopt;
}

template <class Ready>
bool soon(const Ready& ready) {
  for ([[maybe_unused]] const int turn : std::views::iota(0, 200)) {
    if (ready()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  return false;
}

inline std::string left_behind(const std::string& folder) {
  REQUIRE(soon([&folder] { return file_text(folder + "/child").ends_with('\n'); }));
  const std::string text = file_text(folder + "/child");
  return text.substr(0, text.find('\n'));
}
}
