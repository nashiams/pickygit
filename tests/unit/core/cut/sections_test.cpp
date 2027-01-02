#include <doctest/doctest.h>

#include <string>

#include "core/cut/marked.hpp"
#include "core/names/written.hpp"

namespace pickygit {
TEST_CASE("a section can begin with any letter") {
  const std::string file = total + " xor(path):\n-    opened = path\n+    opened = path.strip()\n";
  CHECK(cuts_in({marked("tools.zz", file)}) == Shown{"tools.zz:1/1-2", "tools.zz:1/3-4"});
}

TEST_CASE("lines of one function stay together whatever blocks stand between them") {
  const Written file = marked("tools.py", R"( def load(path):
     if path:
         kept = path
-    opened = 1
+    opened = 2
     if kept:
         spare = path
-    closed = 3
+    closed = 4
     if spare:
         kept = path
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
}

TEST_CASE("a block's change goes with a later change of the function around it") {
  const Written file = marked("tools.py", total + R"(
 def load(path):
     if path:
-        opened = path
+        opened = path.strip()
         kept = 1
     spare = 1
-    closed = 3
+    closed = 4
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-2", "tools.py:1/3-6"});
}

TEST_CASE("a first line and the empty line below it belong to the function they begin") {
  const Written file = marked("tools.py", load + R"(-def total(items):
+def total(items, more):
+
     amount = 1
)");
  CHECK(cuts_in({file}, {}, sampled(4, 3, "def")) == Shown{"tools.py:1/1-2", "tools.py:1/3-5"});
}

TEST_CASE("lines that begin two functions belong to the last one") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = path
+    opened = cached

+def first(items):
+    amount = items
+def second(items):
     kept = cached
)");
  CHECK(cuts_in({file}, {}, sampled(4, 3, "def")) == Shown{"tools.py:1"});
}

TEST_CASE("a function left with no lines ends where the next one begins") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = path
 def total(amount):
-    amount = 1
+    amount = 2
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1", "tools.py:1/2-3"});
}

TEST_CASE("a line after every section goes only with the function that says its word") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = path
+    opened = zledger.strip(path)

)" + total + "\n+zledger.close()\n");
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-2,5", "tools.py:1/3-4"});
}
}
