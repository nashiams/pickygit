#include <doctest/doctest.h>

#include <csignal>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "git/git.hpp"

namespace pickygit {
namespace {
volatile std::sig_atomic_t signals = 0;

void count_signal(int) { signals = signals + 1; }

template <typename Run>
void with_signals(Run run) {
  signals = 0;
  const auto before = std::signal(SIGTERM, count_signal);
  run();
  static_cast<void>(std::signal(SIGTERM, before));
  CHECK(signals > 0);
}
}

TEST_CASE("signals during a long git run lose none of its input or its answer" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const std::string signalled =
      "alias.x=!to=$(ps -o ppid= -p $PPID); for i in 1 2 3 4 5; do sleep 0.1; kill -s TERM $to; "
      "done; cat";
  const std::string request = std::string(300000, 'a') + "\n";
  with_signals([&] {
    CHECK(git_in(folder.path()).exchange({"-c", signalled, "x"}, {request}, Answer::line) ==
          std::vector<std::string>{request});
  });
}

TEST_CASE("signals after git closed its output don't stop the wait for its end" *
          doctest::skip(!posix())) {
  const Folder folder = temp_folder();
  const Git git{folder.path() + "/git", folder.path()};
  for (const std::string end : {"0", "3"}) {
    CAPTURE(end);
    make_script(git.program,
                "#!/bin/sh\ncat\necho fatal: ended >&2\nexec 1>&- 2>&-\n"
                "for i in 1 2 3 4 5; do sleep 0.1; kill -s TERM $PPID; done\nexit " +
                    end + "\n");
    with_signals([&] {
      const Result<std::string> out = git.run({"x"}, "text");
      CHECK((out ? *out : usage_error(out)) ==
            std::string(end == "0" ? "text" : "git x failed: fatal: ended"));
    });
  }
}
}
