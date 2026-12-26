#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "core/title/title.hpp"
#include "corpus.hpp"
#include "fixture.hpp"

namespace pickygit {
TEST_CASE("hono's last 300 subjects teach the type and scope of each file and folder") {
  const Style style =
      style_of(real_history("hono", "92a154668f..e5918fd32b", corpus_folder() + "/hono.git"));
  CHECK(style.types.at("src/context.ts") == "feat");
  CHECK(style.types.at("src/hono-base.ts") == "feat");
  CHECK(style.types.at("src/helper/ssg/ssg.ts") == "fix");
  CHECK(!style.types.contains("src/types.ts"));
  CHECK(style.scopes.at("src/context.ts") == std::pair<std::uint32_t, std::string>{72, "handler"});
  CHECK(style.scopes.at("src/client/") == std::pair<std::uint32_t, std::string>{15, "client"});
  CHECK(style.scopes.at("src/helper/ssg/ssg.ts") ==
        std::pair<std::uint32_t, std::string>{0, "ssg"});
  CHECK(style.scopes.at("") == std::pair<std::uint32_t, std::string>{1, "deps"});
}

TEST_CASE("each real repo's last 300 subjects give its style") {
  struct Expected {
    std::string_view repo;
    std::string_view range;
    bool conventional;
    bool scoped;
    bool capital;
    std::size_t types;
    std::size_t scopes;
  };
  for (const Expected& expected :
       {Expected{"hono", "92a154668f..e5918fd32b", true, true, false, 241, 327},
        Expected{"ripgrep", "b674410666..4a51093f78", false, false, false, 48, 7},
        Expected{"flask", "514fc6b3e8..7203feabf7", false, false, false, 0, 0},
        Expected{"cobra", "adbc881390..7e34714457", false, false, true, 26, 19},
        Expected{"tigerbeetle", "50ff094547..af734adf50", false, false, false, 3, 0},
        Expected{"fmt", "427452b47f..ec3aa082b5", false, false, true, 5, 0}}) {
    CAPTURE(expected.repo);
    const Style style =
        style_of(real_history(expected.repo, expected.range,
                              corpus_folder() + "/" + std::string(expected.repo) + ".git"));
    CHECK(style.conventional == expected.conventional);
    CHECK(style.scoped == expected.scoped);
    CHECK(style.capital == expected.capital);
    CHECK(style.types.size() == expected.types);
    CHECK(style.scopes.size() == expected.scopes);
  }
}

}
