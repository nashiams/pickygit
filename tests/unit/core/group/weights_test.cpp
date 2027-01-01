#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/group/group.hpp"

namespace pickygit {
namespace {
using Words = std::set<std::string>;

struct Pair {
  std::string_view a;
  std::string_view b;
  std::uint64_t documents;
  std::string_view words;
  std::uint64_t dot;
};

std::uint64_t dot_in(const Pair& pair) {
  Documents documents{.count = pair.documents, .holding = {}};
  Words a_words;
  Words b_words;
  for (const auto part : std::views::split(pair.words, ' ')) {
    const std::string_view entry(part.begin(), part.end());
    const std::size_t first = entry.find(':');
    const std::size_t second = entry.find(':', first + 1);
    const std::string word(entry.substr(0, first));
    documents.holding[word] = std::stoull(std::string(entry.substr(first + 1, second - first - 1)));
    if (entry.substr(second + 1).contains('a')) {
      a_words.insert(word);
    }
    if (entry.substr(second + 1).contains('b')) {
      b_words.insert(word);
    }
  }
  const Interned found =
      interned(std::vector{weights_of(pair.a, Said{.words = a_words, .edits = {}}, documents),
                           weights_of(pair.b, Said{.words = b_words, .edits = {}}, documents)});
  return dot_of(found.files.at(0), found.files.at(1));
}

Weights weighed(std::string_view path, const Words& words, const Documents& documents) {
  return weights_of(path, Said{.words = words, .edits = {}}, documents);
}

constexpr std::array<Pair, 21> real_pairs{{
    {".github/ISSUE_TEMPLATE/1_bug_report.md", ".github/ISSUE_TEMPLATE/2_feature_request.md", 251,
     "about:22:ab are:70:a bug:64:a bugs:20:a check:37:a checklist:1:a description:11:a "
     "detailed:9:a errors:31:a feature:13:b features:11:b having:7:a here:49:a ideas:0:b "
     "improvements:15:b list:49:a name:63:ab problem:10:a problems:8:a provide:17:a quick:8:a "
     "report:31:a reporting:25:a request:38:b suggestion:0:a the:167:a what:15:a you:64:a",
     816798637},
    {".github/ISSUE_TEMPLATE/1_bug_report.md", ".github/ISSUE_TEMPLATE/config.yml", 251,
     "about:22:ab are:70:a blank_issues_enabled:0:b bug:64:a bugs:20:a check:37:a checklist:1:a "
     "com:45:b contact_links:0:b description:11:a detailed:9:a dev:35:b discussions:1:b "
     "errors:31:a feature:13:b github:41:b having:7:a here:49:a https:83:b list:49:a name:63:ab "
     "problem:10:a problems:8:a provide:17:a pytest:188:b question:0:b questions:4:b quick:8:a "
     "report:31:a reporting:25:a suggestion:0:a support:21:b the:167:a url:9:b use:68:b "
     "what:15:a you:64:a",
     674742114},
    {".github/ISSUE_TEMPLATE/1_bug_report.md", "doc/en/fixture.rst", 251,
     "about:22:a all:118:b app:5:b appearing:2:b are:70:a available:59:b because:38:b "
     "behavior:13:b block:27:b bug:64:a bugs:20:a but:42:b can:81:b change:21:b check:37:a "
     "checklist:1:a classes:24:b code:54:b conftest:31:b consequences:1:b define:8:b "
     "defined:32:b description:11:a detailed:9:a directory:21:b does:32:b effectively:3:b "
     "entry:15:b environment:19:b errors:31:a file:45:b fixtures:38:b future:12:b globalvar:4:b "
     "has:77:b have:45:b having:7:a help:38:b here:49:a hooks:17:b however:11:b importing:13:b "
     "installing:2:b into:34:b its:30:b just:64:b list:49:a make:38:b making:9:b might:20:b "
     "minor:6:b module:54:b modules:35:b multiple:17:b mylibrary:0:b name:63:a need:27:b "
     "note:33:b other:49:b plugin:35:b pointing:1:b points:4:b problem:10:a problems:8:a "
     "project:16:b projects:8:b provide:17:ab pytest:188:b pytest_plugins:11:b python:82:b "
     "quick:8:a recommended:10:b ref:23:b registers:2:b report:31:a reporting:25:a reuse:3:b "
     "setuptools:18:b some:47:b sometimes:8:b stop:12:b such:16:b suggestion:0:a support:21:b "
     "suppose:1:b tests:75:b that:74:b the:167:a them:81:b those:14:b times:8:b top:10:b "
     "use:68:b usefixtures:9:b users:19:b usually:11:b versions:14:b want:25:b what:15:a "
     "will:51:b working:10:b you:64:ab your:24:b",
     136145000},
    {".appveyor.yml", "NOTES.md", 89,
     "after:11:b arguments:6:b black:23:a build:6:a comma:9:b complex:1:b exe:2:a "
     "expressions:3:b fix:3:b fixed:2:b install:6:a invalid:6:b mypy:5:a off:5:a parsing:8:b "
     "pip:7:a project:5:a python:42:a python36:1:a splitting:2:b star:7:b stars:2:b "
     "test_black:4:a test_script:0:a tests:6:a",
     429484176},
    {".appveyor.yml", "black.py", 89,
     "_for_loop_variable:1:b _lambda_arguments:0:b above:7:b are:20:b argument:11:b avoid:2:b "
     "between:7:b black:23:a bracket_tracker:1:b build:6:a colon:5:b comma:9:b comprehension:1:b "
     "depth:3:b exe:2:a explanation:1:b expression:5:b has_for:1:b increase:2:b install:6:a "
     "leaf:7:b loop:4:b maybe_decrement_after_for_loop_variable:1:b "
     "maybe_decrement_after_lambda_arguments:0:b maybe_increment_for_loop_variable:1:b "
     "maybe_increment_lambda_arguments:0:b might:2:b more:12:b mypy:5:a name:30:b off:5:a "
     "often:1:b one:14:b pip:7:a project:5:a python:42:a python36:1:a see:12:b self:26:b "
     "situation:2:b splitting:2:b test_black:4:a test_script:0:a tests:6:a than:3:b the:41:b "
     "there:7:b token:19:b tokens:12:b unpacks:1:b value:20:b variables:5:b",
     429484176},
    {"NOTES.md", "black.py", 89,
     "_for_loop_variable:1:b _lambda_arguments:0:b above:7:b after:11:a are:20:b argument:11:b "
     "arguments:6:a avoid:2:b between:7:b bracket_tracker:1:b colon:5:b comma:9:ab complex:1:a "
     "comprehension:1:b depth:3:b explanation:1:b expression:5:b expressions:3:a fix:3:a "
     "fixed:2:a has_for:1:b increase:2:b invalid:6:a leaf:7:b loop:4:b "
     "maybe_decrement_after_for_loop_variable:1:b maybe_decrement_after_lambda_arguments:0:b "
     "maybe_increment_for_loop_variable:1:b maybe_increment_lambda_arguments:0:b might:2:b "
     "more:12:b name:30:b often:1:b one:14:b parsing:8:a see:12:b self:26:b situation:2:b "
     "splitting:2:ab star:7:a stars:2:a than:3:b the:41:b there:7:b token:19:b tokens:12:b "
     "unpacks:1:b value:20:b variables:5:b",
     812119807},
    {"docs/en/docs/tutorial/security/oauth2-jwt.md", "docs_src/security/tutorial004_an_py310.py",
     239,
     "against:0:a amount:2:a attacks:1:a authenticate_user:1:a called:2:a could:10:a "
     "database:6:a docs_src:97:a doesn:5:a dummy:0:a dummy_hash:0:b dummypassword:0:b "
     "endpoint:2:a ensures:0:a enumerate:0:a exist:3:a existing:2:a hash:6:ab password:14:b "
     "password_hash:1:b preventing:0:a respond:0:a roughly:0:a run:19:a same:16:a security:23:a "
     "still:6:a takes:2:a that:18:a the:92:a time:10:a timing:1:a tutorial004_an_py310:4:a "
     "used:9:a username:22:a usernames:0:a valid:3:a verify_password:1:ab when:14:a whether:1:a",
     556490311},
    {"docs/en/docs/tutorial/security/oauth2-jwt.md", "docs_src/security/tutorial004_py310.py", 239,
     "against:0:a amount:2:a attacks:1:a authenticate_user:1:a called:2:a could:10:a "
     "database:6:a docs_src:97:a doesn:5:a dummy:0:a dummy_hash:0:b dummypassword:0:b "
     "endpoint:2:a ensures:0:a enumerate:0:a exist:3:a existing:2:a hash:6:ab password:14:b "
     "password_hash:1:b preventing:0:a respond:0:a roughly:0:a run:19:a same:16:a security:23:a "
     "still:6:a takes:2:a that:18:a the:92:a time:10:a timing:1:a tutorial004_an_py310:4:a "
     "used:9:a username:22:a usernames:0:a valid:3:a verify_password:1:ab when:14:a whether:1:a",
     556490311},
    {"docs/en/docs/tutorial/security/oauth2-jwt.md", "docs_src/security/tutorial005_an_py310.py",
     239,
     "against:0:a amount:2:a attacks:1:a authenticate_user:1:a called:2:a could:10:a "
     "database:6:a docs_src:97:a doesn:5:a dummy:0:a dummy_hash:0:b dummypassword:0:b "
     "endpoint:2:a ensures:0:a enumerate:0:a exist:3:a existing:2:a hash:6:ab password:14:b "
     "password_hash:1:b preventing:0:a respond:0:a roughly:0:a run:19:a same:16:a security:23:a "
     "still:6:a takes:2:a that:18:a the:92:a time:10:a timing:1:a tutorial004_an_py310:4:a "
     "used:9:a username:22:a usernames:0:a valid:3:a verify_password:1:ab when:14:a whether:1:a",
     556490311},
    {"src/_pytest/fixtures.py", "src/_pytest/logging.py", 250,
     "_initial_log_levels:1:b attr:14:a dict:24:b fixturedef:3:a list:61:a name2fixturedefs:3:a "
     "names_closure:2:a self:68:b str:61:ab",
     748714320},
    {"src/_pytest/fixtures.py", "src/_pytest/mark/structures.py", 250,
     "args:52:b attr:14:ab dict:24:b fixturedef:3:a kwargs:26:b list:61:ab name2fixturedefs:3:a "
     "names_closure:2:a object:79:b str:61:ab",
     1418441762},
    {"src/_pytest/fixtures.py", "src/_pytest/runner.py", 250,
     "attr:14:a exceptioninfo:12:b fixturedef:3:a list:61:a name2fixturedefs:3:a "
     "names_closure:2:a optional:12:b str:61:a",
     429484176},
    {"AUTHORS", "HISTORY.rst", 248,
     "com:42:b dev:35:b fixed:14:b gdyuldin:1:b github:33:b https:52:b issues:34:b leak:6:b "
     "matclab:1:b memory:2:b michael:5:a mseifert04:0:b okulynyak:1:b pytest:194:b raises:47:b "
     "raisescontext:1:b report:54:b seifert:0:a thanks:41:b the:169:b",
     429484176},
    {"HISTORY.rst", "testing/python/raises.py", 248,
     "__call__:10:b com:42:a dev:35:a fixed:14:a function:81:b gdyuldin:1:a github:33:a "
     "https:52:a issues:34:a leak:6:a mark:69:b matclab:1:a memory:2:a method:42:b "
     "mseifert04:0:a okulynyak:1:a parametrize:48:b pytest:194:ab raises:47:ab raisescontext:1:a "
     "ref:29:b report:54:a self:81:b test_raises_memoryleak:0:b thanks:41:a the:169:a "
     "valueerror:40:b weakref:1:b",
     166318053},
    {"_pytest/_code/code.py", "testing/python/raises.py", 248,
     "__call__:10:b _code:35:a _excinfo:3:a _pytest:80:a excinfo:32:a function:81:b mark:69:b "
     "method:42:b parametrize:48:b pytest:194:b raises:47:b ref:29:ab self:81:ab tbh:1:a "
     "test_raises_memoryleak:0:b traceback:37:a valueerror:40:b weakref:1:ab",
     1449282852},
    {"changelog/3396.improvement.rst", "src/_pytest/doctest.py", 251,
     "config:48:b doctests:11:a flag:13:a getoption:17:b import_path:5:b importmode:4:b "
     "mode:21:ab module:65:b now:38:a path:60:b respect:2:a root:21:b rootpath:9:b self:64:b "
     "the:166:a",
     493341840},
    {"changelog/3396.improvement.rst", "testing/test_doctest.py", 251,
     "__init__:46:b assertoutcome:9:b doctest:15:b doctests:11:a flag:13:a importlib:11:b "
     "inline_run:12:b innerpkg:0:b makepyfile:24:b mode:21:ab modules:34:b my_func:0:b "
     "namespacepkg:0:b now:38:a passed:49:b pytester:30:b reprec:12:b respect:2:a self:64:b "
     "some_func:0:b test_importmode:0:b the:166:a",
     291400416},
    {"src/_pytest/doctest.py", "testing/test_doctest.py", 251,
     "__init__:46:b assertoutcome:9:b config:48:a doctest:15:b getoption:17:a import_path:5:a "
     "importlib:11:b importmode:4:a inline_run:12:b innerpkg:0:b makepyfile:24:b mode:21:ab "
     "module:65:a modules:34:b my_func:0:b namespacepkg:0:b passed:49:b path:60:a pytester:30:b "
     "reprec:12:b root:21:a rootpath:9:a self:64:ab some_func:0:b test_importmode:0:b",
     351160766},
    {"changelog/3975.trivial.rst", "src/_pytest/python.py", 249,
     "__func__:2:b around:14:a code:72:a fin_class:1:b getattr:28:b getimfunc:2:b im_func:3:ab "
     "legacy:5:a obj:26:b only:76:a python2:17:a remove:25:a self:77:b setup_class:5:b "
     "that:107:a was:45:a",
     858540845},
    {"changelog/3975.trivial.rst", "src/_pytest/unittest.py", 249,
     "_pytest:77:b around:14:a code:72:a compat:21:b funcobj:2:b getattr:28:b getimfunc:2:b "
     "im_func:3:ab legacy:5:a only:76:a python2:17:a remove:25:a that:107:a was:45:a",
     1050728030},
    {"changelog/3975.trivial.rst", "testing/python/metafunc.py", 249,
     "actually:16:b around:14:a code:72:a function:77:b get_unbound_function:0:b have:59:b "
     "here:55:b im_func:3:ab legacy:5:a only:76:a pytest:198:b python2:17:a remove:25:a six:34:b "
     "sys:71:b test:123:b test_method:19:b testclass:15:b that:107:a unbound:7:b "
     "version_info:25:b was:45:a xxx:25:b",
     813857570},
}};
}

TEST_CASE("idf is a 16.16 fixed-point log of documents over documents holding the word") {
  const std::vector<std::array<std::uint64_t, 3>> cases{
      {0, 0, 65536},    {1, 0, 110962},    {1, 1, 65536},      {2, 1, 88249},
      {5, 0, 179101},   {5, 2, 110962},    {17, 3, 162066},    {100, 0, 364353},
      {100, 9, 213738}, {166, 12, 229331}, {255, 1, 383518},   {256, 0, 429121},
      {256, 1, 383695}, {256, 10, 268145}, {256, 100, 123329}, {256, 256, 65536}};
  for (const auto& [count, holding, want] : cases) {
    CAPTURE(count);
    CAPTURE(holding);
    CHECK(idf(count, holding) == want);
  }
}

TEST_CASE("a word two files share is one key") {
  const Interned found =
      interned(std::vector<Weights>{{{"alpha", 1}, {"beta", 2}}, {{"beta", 3}, {"gamma", 4}}});
  CHECK(found.keys == 3);
  CHECK(found.files == std::vector<Entries>{{{0, 1}, {1, 2}}, {{1, 3}, {2, 4}}});
}

TEST_CASE("isqrt is the floor of the square root for every 64-bit value") {
  CHECK(isqrt(0) == 0);
  CHECK(isqrt(1) == 1);
  CHECK(isqrt(3) == 1);
  CHECK(isqrt(4) == 2);
  CHECK(isqrt(99) == 9);
  CHECK(isqrt(100) == 10);
  constexpr std::uint64_t top = 4294967295;
  CHECK(isqrt(top * top - 1) == top - 1);
  CHECK(isqrt(top * top) == top);
  CHECK(isqrt(std::numeric_limits<std::uint64_t>::max()) == top);
}

TEST_CASE("a file weighs its folder at 10 percent and its words by idf at unit length") {
  const Documents documents{
      .count = 100,
      .holding = {
          {"alpha", 40}, {"beta", 3}, {"gamma", 1}, {"epsilon", 5}, {"eta", 2}, {"theta", 9}}};
  CHECK(weighed("NOTES.md", {}, documents) == Weights{{"/", 20724}});
  CHECK(weighed("a/x.cpp", Words{"alpha", "beta", "gamma"}, documents) ==
        Weights{{"/a/", 20724}, {"alpha", 18204}, {"beta", 40983}, {"gamma", 47790}});
  CHECK(weighed("a/y.cpp", Words{"alpha", "beta", "delta"}, documents) ==
        Weights{{"/a/", 20724}, {"alpha", 16885}, {"beta", 38015}, {"delta", 50642}});
  CHECK(weighed("b/w.cpp", Words{"eta", "theta", "zeta"}, documents) ==
        Weights{{"/b/", 20724}, {"eta", 37525}, {"theta", 27186}, {"zeta", 46343}});
  CHECK(weighed("b/z.cpp", Words{"alpha", "epsilon"}, documents) ==
        Weights{{"/b/", 20724}, {"alpha", 28680}, {"epsilon", 58927}});
  CHECK(weighed("c/d/w.md", Words{"eta", "zeta"}, documents) ==
        Weights{{"/c/d/", 20724}, {"eta", 41241}, {"zeta", 50932}});
  const Documents edge{.count = 182, .holding = {{"alpha", 163}, {"beta", 140}}};
  CHECK(weighed("p/f.x", Words{"alpha", "beta"}, edge) ==
        Weights{{"/p/", 20724}, {"alpha", 43718}, {"beta", 48823}});
}

TEST_CASE("the edits of a file weigh 50 percent together, each the same") {
  const auto weighed_edits = [](const Words& edits) {
    return weights_of("a/x.cpp", Said{.words = {}, .edits = edits}, Documents{});
  };
  CHECK(weighed_edits({"~ a~ b"}) == Weights{{"/a/", 20724}, {"~ a~ b", 46340}});
  CHECK(weighed_edits({"~ a~ b", "~~ c"}) ==
        Weights{{"/a/", 20724}, {"~ a~ b", 32768}, {"~~ c", 32768}});
}

TEST_CASE("two files score the dot of their weights, as in 21 pairs from real changes") {
  for (const Pair& pair : real_pairs) {
    CAPTURE(pair.a);
    CAPTURE(pair.b);
    CHECK(dot_in(pair) == pair.dot);
  }
}
}
