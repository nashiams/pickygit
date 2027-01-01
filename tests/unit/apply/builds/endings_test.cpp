#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "app/session.hpp"
#include "apply/preparation.hpp"
#include "apply/prepared.hpp"
#include "built.hpp"
#include "fixture.hpp"
#include "git/write/written.hpp"

namespace pickygit {
namespace {
struct Ending {
  std::string command;
  bool passes;
  std::vector<std::string> lines;
};

std::vector<Ending> endings() {
  std::vector<Ending> all{{"true", true, {}},
                          {"false\ntrue", true, {}},
                          {"false", false, {"exit 1"}},
                          {"true &&\nfalse", false, {"exit 1"}},
                          {"exit 3", false, {"exit 3"}},
                          {"exit 87", false, {"exit 87"}},
                          {"echo out; exit 87", false, {"out", "exit 87"}},
                          {"kill $$; exit 4", false, {}},
                          {"trap 'kill 0' EXIT; exit 1", false, {}},
                          {"exec sh -c 'kill -SEGV $$'", false, {}}};
  for (const std::string signal : {"SEGV", "KILL", "USR1"}) {
    const std::vector<std::string> lines =
        posix() ? std::vector<std::string>{} : std::vector<std::string>{"killed"};
    all.push_back({"kill -" + signal + " $$", false, {}});
    all.push_back({"kill -" + signal + " 0", false, lines});
  }
  if (!posix()) {
    all.push_back({"kill -KILL $$", false, {"exit 137"}});
    all.push_back({"cmd //c 'exit -1073741819'", false, {}});
    all.push_back({"exec cmd //c 'exit -1073741819'", false, {}});
  }
  return all;
}

std::string file_of(std::size_t at) { return "d" + std::to_string(at + 10) + "/f.txt"; }
}

TEST_CASE("a build passes only if it got to its end with code 0, and a failed one says its code") {
  const Built built;
  const Folder repo = empty_repo();
  const std::vector<Ending> all = endings();
  for (std::size_t at = 0; at < all.size(); ++at) {
    write_file(repo.path() + "/" + file_of(at), "old\n");
  }
  committed(repo.path(), "base");
  for (std::size_t at = 0; at < all.size(); ++at) {
    write_file(repo.path() + "/" + file_of(at), all[at].command + "\n");
  }
  said(repo.path(), {"config", "core.autocrlf", "false"});
  said(repo.path(), {"config", "pickygit.check",
                     R"sh(eval "$(cat "$(grep -L '^old$' d*/f.txt | tail -n 1)")")sh"});
  const Session session = commit_each(repo.path(), static_cast<std::uint32_t>(all.size()));
  REQUIRE(session.saved().plan.commits.size() == all.size());
  const Preparation preparation = prepared(session);
  const std::vector<Refusal>& problems = preparation.progress().problems;
  for (std::size_t at = 0; at < all.size(); ++at) {
    CAPTURE(all[at].command);
    const auto found = std::ranges::find(problems, at, &Refusal::commit);
    CHECK((found == problems.end()) == all[at].passes);
    if (found != problems.end()) {
      CHECK(found->build);
      CHECK(!found->lines.empty());
      CHECK((all[at].command.ends_with(" 0") || !file_text(found->log).contains("PICKYGIT")));
      CHECK((all[at].lines.empty() || found->lines == all[at].lines));
    }
  }
  CHECK(names_in(repo.path() + "/.git/pickygit/checks").size() == 2);
}
}
