#pragma once
#include <doctest/doctest.h>

#include <ranges>
#include <string>
#include <utility>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "core/base.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"
#include "session/sessions.hpp"

namespace pickygit {
inline Folder own_change() {
  Folder folder = real_change("cobra", "db3ddb5cf4..c8289c1030");
  said(folder.path(), {"config", "user.name", "Pickygit"});
  said(folder.path(), {"config", "user.email", "pickygit@example.com"});
  return folder;
}

inline Result<void> worked(Preparation& preparation) {
  Result<void> result{};
  for ([[maybe_unused]] const int turn : std::views::iota(0, 4000)) {
    result = preparation.work();
    if (!result || preparation.progress().stage == Stage::ready) {
      break;
    }
  }
  return result;
}

template <typename Value>
std::string message_of(const Result<Value>& result) {
  return result ? std::string("(no error)") : result.error().message;
}

inline Preparation prepared(const Session& session) {
  Preparation preparation(session);
  CHECK(message_of(worked(preparation)) == "(no error)");
  REQUIRE(preparation.progress().stage == Stage::ready);
  return preparation;
}

inline void applied(Session& session) {
  CHECK(message_of(apply(session, prepared(session))) == "(no error)");
}

inline std::string head_of(const std::string& folder) {
  return said(folder, {"rev-parse", "HEAD"});
}

inline std::string status_of(const std::string& folder) {
  return said(folder, {"status", "--porcelain"});
}

inline void hooked(const std::string& folder, const std::string& name, const std::string& text) {
  make_script(folder + "/.git/hooks/" + name, "#!/bin/sh\n" + text);
}
}
