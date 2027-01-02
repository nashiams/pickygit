#pragma once
#include <doctest/doctest.h>

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "agent/answers.hpp"
#include "agent/commands.hpp"
#include "app/session.hpp"
#include "core/base.hpp"
#include "core/edit/edit.hpp"
#include "corpus.hpp"
#include "fixture.hpp"
#include "session/sessions.hpp"

namespace pickygit {
using Json = nlohmann::json;
using Asking = std::vector<std::string>;

inline const std::string look = "the plan is not the one last shown; run `pickygit show` first";

inline Folder linter_change() { return real_change("cobra", "db3ddb5cf4..c8289c1030"); }

inline Session agent_in(const Folder& repo) {
  Session session = opened(repo.path());
  REQUIRE(looked(session));
  return session;
}

inline void person_did(Session& session, const Step& step) {
  took(session, step);
  REQUIRE(looked(session));
}

inline Result<std::string> asked(Session& session, const Asking& words) {
  const std::optional<AgentCommand> command = command_of(words);
  REQUIRE(command);
  return run_command(session, *command);
}

inline Json answer(Session& session, const Asking& words) {
  const Result<std::string> said = asked(session, words);
  REQUIRE(said);
  CHECK(said->find('\n') == said->size() - 1);
  return Json::parse(*said, nullptr, false);
}

inline std::string refused(Session& session, const Asking& words) {
  return usage_error(asked(session, words));
}

inline Json commits_in(const Session& session) {
  return Json::parse(commits_json(session, problems_of(session)).dump(), nullptr, false);
}

inline std::string log_of(const Folder& repo) {
  return file_text(repo.path() + "/.git/pickygit/ops.jsonl");
}
}
