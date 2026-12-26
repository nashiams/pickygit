#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "core/title/style.hpp"
#include "corpus.hpp"
#include "fixture.hpp"

namespace pickygit {
TEST_CASE("hono's last 300 subjects teach the type and scope of each file and folder") {
  const Style style = style_of(real_history("hono", corpus_folder() + "/hono.git"));
  CHECK(style.types.at("src/context.ts") == "feat");
  CHECK(style.types.at("src/hono-base.ts") == "refactor");
  CHECK(style.types.at("src/helper/ssg/ssg.ts") == "feat");
  CHECK(style.scopes.at("src/context.ts") == std::pair<std::uint32_t, std::string>{55, "types"});
  CHECK(style.scopes.at("src/client/") == std::pair<std::uint32_t, std::string>{0, "client"});
  CHECK(style.scopes.at("src/helper/ssg/ssg.ts") ==
        std::pair<std::uint32_t, std::string>{101, "ssg"});
  CHECK(style.scopes.at("") == std::pair<std::uint32_t, std::string>{7, "ci"});
}

TEST_CASE("each real repo's last 300 subjects give its style") {
  struct Expected {
    std::string_view repo;
    bool conventional;
    bool scoped;
    bool capital;
    std::size_t types;
    std::size_t scopes;
  };
  for (const Expected& expected :
       {Expected{"hono", true, true, false, 157, 234},
        Expected{"ripgrep", false, false, true, 0, 0}, Expected{"flask", false, false, false, 0, 0},
        Expected{"cobra", false, false, true, 21, 16},
        Expected{"tigerbeetle", false, false, false, 3, 0},
        Expected{"fmt", false, false, true, 2, 0}}) {
    CAPTURE(expected.repo);
    const Style style = style_of(
        real_history(expected.repo, corpus_folder() + "/" + std::string(expected.repo) + ".git"));
    CHECK(style.conventional == expected.conventional);
    CHECK(style.scoped == expected.scoped);
    CHECK(style.capital == expected.capital);
    CHECK(style.types.size() == expected.types);
    CHECK(style.scopes.size() == expected.scopes);
  }
}

}
