#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <vector>

#include "core/group/group.hpp"

namespace pickygit {
using Words = std::vector<std::string>;

TEST_CASE("a word starts with a letter or underscore, goes on with digits too, and is lowercased") {
  CHECK(words_in("abc zyx ABD ZYW _uv q09 0123456789rst 9tuv xyz @bcd[deg`fgh{hij/jkl:lmn") ==
        Words{"_uv", "abc", "abd", "bcd", "deg", "fgh", "hij", "jkl", "lmn", "q09", "rst", "tuv",
              "xyz", "zyw", "zyx"});
}

TEST_CASE("words are sorted, each once, three letters or more, and never a language keyword") {
  CHECK(words_in("beta alpha beta ab abc") == Words{"abc", "alpha", "beta"});
  CHECK(words_in("class Return WHILE nullptr elif self classes returned") ==
        Words{"classes", "returned", "self"});
  CHECK(words_in("and_eq xor_eq co_await wchar_t _a") == Words{});
  CHECK(words_in(
            "ALIGNAS ALIGNOF AND AND_EQ ASM ASSERT ASYNC AUTO AWAIT BITAND BITOR BOOL BREAK CASE "
            "CATCH CHAR CHAR16_T CHAR32_T CHAR8_T CLASS CO_AWAIT CO_RETURN CO_YIELD COMPL "
            "CONCEPT CONST CONST_CAST CONSTEVAL CONSTEXPR CONSTINIT CONTINUE DECLTYPE DEF "
            "DEFAULT DEL DELETE DOUBLE DYNAMIC_CAST ELIF ELSE ENUM EXCEPT EXPLICIT EXPORT EXTERN "
            "FALSE FINALLY FLOAT FOR FRIEND FROM GLOBAL GOTO IMPORT INLINE INT LAMBDA LONG MATCH "
            "MUTABLE NAMESPACE NEW NOEXCEPT NONE NONLOCAL NOT NOT_EQ NULLPTR OPERATOR OR_EQ PASS "
            "PRIVATE PROTECTED PUBLIC RAISE REGISTER REINTERPRET_CAST REQUIRES RETURN SHORT "
            "SIGNED SIZEOF STATIC STATIC_ASSERT STATIC_CAST STRUCT SWITCH TEMPLATE THIS "
            "THREAD_LOCAL THROW TRUE TRY TYPE TYPEDEF TYPEID TYPENAME UNION UNSIGNED USING "
            "VIRTUAL VOID VOLATILE WCHAR_T WHILE WITH XOR XOR_EQ YIELD") == Words{});
  CHECK(words_in("") == Words{});
}

TEST_CASE("the base sample leaves out blobs over 1 MiB and stops before 16 MiB in all") {
  constexpr std::uint64_t mib = std::uint64_t{1} << 20;
  CHECK(sample_within(std::vector<std::uint64_t>{mib + 1, mib, 0, 5}) ==
        std::vector<std::size_t>{1, 2, 3});
  std::vector<std::uint64_t> sizes(16, mib);
  sizes.insert(sizes.begin() + 3, mib + 1);
  sizes.insert(sizes.end(), {0, 1, 0});
  std::vector<std::size_t> kept{0, 1, 2};
  for (std::size_t at = 4; at < 18; ++at) {
    kept.push_back(at);
  }
  CHECK(sample_within(sizes) == kept);
  sizes.assign(17, mib);
  sizes.front() = 1;
  kept.resize(16);
  std::iota(kept.begin(), kept.end(), std::size_t{});
  CHECK(sample_within(sizes) == kept);
  CHECK(sample_within(std::vector<std::uint64_t>{}) == std::vector<std::size_t>{});
}

TEST_CASE("the base sample takes every blob up to 256, then 256 spread evenly") {
  CHECK(sample_picks(0) == std::vector<std::size_t>{});
  CHECK(sample_picks(3) == std::vector<std::size_t>{0, 1, 2});
  std::vector<std::size_t> first(256);
  for (std::size_t at = 0; at < first.size(); ++at) {
    first[at] = at;
  }
  CHECK(sample_picks(256) == first);
  CHECK(sample_picks(257) == first);
  const std::vector<std::size_t> spread = sample_picks(1000);
  REQUIRE(spread.size() == 256);
  CHECK(spread[1] == 3);
  CHECK(spread[2] == 7);
  CHECK(spread[255] == 996);
}

TEST_CASE("documents count base blobs without a NUL in their first 8000 bytes") {
  const std::vector<std::string> sample{
      "alpha gamma", "beta beta alpha", std::string(1, '\0') + " alpha",
      std::string(7999, ' ') + '\0' + " beta", std::string(8000, ' ') + '\0' + " beta"};
  const std::vector<Words> changed{{"alpha", "beta"}, {"beta", "delta"}};
  CHECK(documents_of(sample, changed) ==
        Documents{.count = 3, .holding = {{"alpha", 2}, {"beta", 2}}});
}

TEST_CASE("each of a thousand changed words is counted once per base blob that holds it") {
  Words words;
  std::string every;
  std::string others;
  Documents want{.count = 3, .holding = {}};
  for (int at = 0; at < 1000; ++at) {
    words.push_back("word" + std::to_string(at));
    every += words.back() + " ";
    others += "other" + std::to_string(at) + " ";
    want.holding[words.back()] = at == 7 ? 3 : 2;
  }
  const std::vector<std::string> sample{every + every, others + "word7", others + every};
  CHECK(documents_of(sample, std::vector<Words>{words, {"word7"}}) == want);
}

TEST_CASE("with no base, the changed files with words are the documents") {
  const std::vector<Words> changed{{"alpha", "beta"}, {}, {"beta"}};
  CHECK(documents_of({}, changed) == Documents{.count = 2, .holding = {{"alpha", 1}, {"beta", 2}}});
}
}
