#include <doctest/doctest.h>

#include "core/cut/marked.hpp"
#include "core/names/written.hpp"

namespace pickygit {
TEST_CASE("places that share only a word of two letters stay together") {
  const Written file = marked("tools.py", R"( import os

 def load(path):
-    opened = path
+    opened = os.stat(path)

 def total(items):
-    amount = 1
+    amount = os.getpid()
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
  CHECK(cuts_in({file}, {}, sampled(4, 2, "os")) == Shown{"tools.py:1"});
  CHECK(cuts_in({file}, {}, sampled(4, 3, "os")) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
}

TEST_CASE("a word that is new to a file ties its places, however common it is elsewhere") {
  const std::string brings = R"( def load(path):
-    opened = 1
+    opened = Config

 def total(items):
-    amount = 3
+    Config = 4
)";
  const Sample common = sampled(4, 4, "config");
  CHECK(cuts_in({marked("tools.py", brings)}, {}, common) == Shown{"tools.py:1"});
  CHECK(cuts_in({marked("tools.py", " from settings import Config\n\n" + brings)}, {}, common) ==
        Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
}

TEST_CASE("an import stays with its first use, in a commit that compiles") {
  const Written file = marked("cmd/init.go", R"( import (
 	"os"
+	"strings"
 )

 func open(path string) {
-	stored = path
+	stored = strings.TrimSpace(path)
 }
)");
  CHECK(cuts_in({file}, {}, sampled(4, 3, "strings")) == Shown{"cmd/init.go:1"});
}

TEST_CASE("a usual word ties two files only when it is new to both") {
  const std::string shows = R"( def show(page):
-    page = 1
+    page = Config
)";
  std::vector<Written> change{marked("tools.py", R"( def load(path):
-    opened = 1
+    opened = 2

 def total(items):
-    amount = 3
+    amount = Config
)"),
                              marked("view.py", shows)};
  const Sample common = sampled(4, 4, "config");
  CHECK(cuts_in(change, {}, common) == Shown{"tools.py:1/3-4 view.py:1", "tools.py:1/1-2"});
  change[1] = marked("view.py", " from settings import Config\n\n" + shows);
  CHECK(cuts_in(change, {}, common) == Shown{"tools.py:1/1-2 view.py:1", "tools.py:1/3-4"});
}

TEST_CASE("one letter ties nothing") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = path
+    opened = x + path

 def total(items):
-    amount = 1
+    amount = x
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
}

TEST_CASE("places stay together when the same words went and came, whatever stands beside them") {
  const Written file = marked("results.zz", R"( public struct Results {
     public struct Invalid {
-        let reason: String
+        public let reason: String
     }

     public struct Mismatch {
-        let type: Any.Type
+        public let type: Any.Type
     }
 }
)");
  CHECK(cuts_in({file}, {}, sampled(4, 3, "public let")) == Shown{"results.zz:1"});
}

TEST_CASE("lines that only change their spaces tie nothing") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = path
+    opened = path.strip()
     kept = 1
-    first=kept
+    first = kept

 def total(items):
-    amount = 1
+    amount = 2
     spare = 1
-    second=spare
+    second = spare
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-4", "tools.py:1/5-8"});
}

TEST_CASE("words that change places are a change of their own") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened(path, mode)
+    opened(mode, path)

)" + total);
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
}
}
