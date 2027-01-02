#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/cut/marked.hpp"
#include "core/names/written.hpp"

namespace pickygit {
namespace {
std::string functions(int count) {
  std::string text;
  for (int at = 0; at < count; ++at) {
    const std::string name = std::to_string(at);
    text += " def load" + name + "(path" + name + "):\n";
    text += "-    opened" + name + " = 1" + name + "\n+    opened" + name + " = 2" + name + "\n";
  }
  return text;
}

std::string places(int count) {
  std::string text = total + " def load(path):\n";
  for (int at = 1; at < count; ++at) {
    text += "+    opened" + std::to_string(at) + " = 1\n     kept\n";
  }
  return text;
}

std::string long_rest(int saying) {
  std::string text = R"( def total(self, items):
-    self.amount = 1
+    self.amount = 2
)";
  for (int at = 0; at < 85; ++at) {
    text += at < saying ? " self\n" : " kept\n";
  }
  return text;
}
}

TEST_CASE("two functions changed for different reasons become two commits") {
  CHECK(cuts_in({marked("tools.py", load + total)}) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
  CHECK(cuts_in({marked("tools.py", load + "@\n" + total)}) == Shown{"tools.py:1", "tools.py:4"});
}

TEST_CASE("a file with a large change stays whole") {
  Written tools = marked("tools.py", load + total);
  tools.file.large(true);
  CHECK(cuts_in({marked("load.py", load), tools}, {0, 1}) == Shown{"load.py:1", "tools.py:1"});
}

TEST_CASE("a file with braces and an unknown ending is cut the same way") {
  const Written file = marked("tools.zz", R"( fn load(path) {
-    opened = path;
+    opened = path.strip();
 }

 fn total(items)
 {
-    amount = 1;
+    amount = 2;
 }
)");
  CHECK(cuts_in({file}) == Shown{"tools.zz:1/1-2", "tools.zz:1/3-4"});
}

TEST_CASE("a file falls into at most seven commits, else it stays whole") {
  CHECK(cuts_in({marked("tools.py", functions(5))}) == Shown{"tools.py:1/1-2", "tools.py:1/3-4",
                                                             "tools.py:1/5-6", "tools.py:1/7-8",
                                                             "tools.py:1/9-10"});
  CHECK(cuts_in({marked("tools.py", functions(7))}).size() == 7);
  CHECK(cuts_in({marked("tools.py", functions(8))}) == Shown{"tools.py:1"});
}

TEST_CASE("a file changed in more than 64 places stays whole") {
  CHECK(cuts_in({marked("tools.py", places(64))}) == Shown{"tools.py:1/1-2", "tools.py:1/3-65"});
  CHECK(cuts_in({marked("tools.py", places(65))}) == Shown{"tools.py:1"});
}

TEST_CASE("functions whose changed lines share a word stay together") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = cached
+    opened = path

 def total(items):
-    amount = cached
+    amount = 2
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
}

TEST_CASE("a function that says a changed word of another stays with it") {
  const Written file = marked("tools.py", load + R"( def total(items):
     kept = items
     spare = opened
-    amount = 1
+    amount = 2
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
  const Written other = marked("tools.py", R"( def total(items):
     spare = opened
-    amount = 1
+    amount = 2
)" + load);
  CHECK(cuts_in({other}) == Shown{"tools.py:1"});
  const Written last = marked("tools.py", total + "     spare = opened\n" + load);
  CHECK(cuts_in({last}) == Shown{"tools.py:1"});
}

TEST_CASE("the same edit in two functions stays together") {
  const Written file = marked("tools.py", R"( def load(path):
-    x = 30
+    x = 60

 def total(items):
-    x = 30
+    x = 60
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
}

TEST_CASE("a word on more than three lines and a tenth of the old file ties nothing") {
  const std::string stored = R"( def load(self, path):
-    self.opened = path
+    self.opened = path.strip()

)";
  const Written file = marked("tools.py", stored + R"( def total(self, items):
-    self.amount = 1
+    self.amount = 2
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
  const Written other = marked("tools.py", stored + R"( def total(items):
-    self.amount = 1
+    self.amount = 2
)");
  CHECK(cuts_in({other}) == Shown{"tools.py:1"});
  CHECK(cuts_in({marked("tools.py", stored + long_rest(5))}) == Shown{"tools.py:1"});
  CHECK(cuts_in({marked("tools.py", stored + long_rest(6))}) ==
        Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
}

TEST_CASE("a word that the change itself adds on many lines still ties") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = 1
+    opened = limit
+    closed = limit

 def total(items):
-    amount = 1
+    amount = limit
+    change = limit
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
}

TEST_CASE("a word in more than half of the sampled files ties nothing") {
  const std::vector<Written> change{marked("tools.py", R"( def load(path):
-    return path
+    return path.strip()

 def total(items):
-    return 1
+    return 2
)")};
  CHECK(cuts_in(change, {}, sampled(4, 3, "return")) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
  CHECK(cuts_in(change, {}, sampled(4, 2, "return")) == Shown{"tools.py:1"});
  const Written moved_line = marked("tools.py", R"( def load(path):
     kept = 1
-    return

 def total(items):
     spare = 1
+    return
)");
  CHECK(cuts_in({moved_line}, {}, sampled(4, 3, "return")) ==
        Shown{"tools.py:1/1", "tools.py:1/2"});
}

TEST_CASE("functions tied through a third one stay together") {
  const Written file = marked("tools.py", R"( def load(path):
+    amber
 def total(items):
+    birch(cedar)
 def show(page):
+    cedar
 def close(door):
+    amber(birch)
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
}

TEST_CASE("changes of one function stay together, methods of one class come apart") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = path
+    opened = path.strip()
     kept = 1
-    amount = 1
+    amount = 2
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
  const Written other = marked("tools.py", R"( class Store:
     def load(path):
-        opened = path
+        opened = path.strip()

     def total(items):
-        amount = 1
+        amount = 2
)");
  CHECK(cuts_in({other}) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
}

TEST_CASE("a change in a class stays with a change in a method below it") {
  const Written file = marked("tools.py", R"( class Store:
-    limit = 1
+    limit = 2
     def load(path):
-        opened = path
+        opened = path.strip()

 def total(items):
-    amount = 3
+    amount = 4
)");
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-4", "tools.py:1/5-6"});
}

TEST_CASE("a line removed below a closing bracket belongs to the function around it") {
  const Written file = marked("tools.zz", R"( fn load(path) {
-    opened = path;
+    opened = path.strip();
     if (path) {
         kept = 1;
     }
-    closed = 1;
 }

 fn total(items) {
-    amount = 1;
+    amount = 2;
 }
)");
  CHECK(cuts_in({file}) == Shown{"tools.zz:1/1-3", "tools.zz:1/4-5"});
}

TEST_CASE("a new function is a section of its own") {
  const std::vector<Written> change{
      marked("tools.py", load + "+def total(items):\n+    amount = 1\n")};
  CHECK(cuts_in(change, {}, sampled(4, 3, "def")) == Shown{"tools.py:1/1-2", "tools.py:1/3-4"});
  CHECK(cuts_in(change, {}, sampled(4, 2, "def")) == Shown{"tools.py:1"});
}

TEST_CASE("a line outside every section goes with the function that says its word") {
  const Written file = marked("tools.py", R"(+import zledger

 def load(path):
-    opened = path
+    opened = zledger.strip(path)

)" + total);
  CHECK(cuts_in({file}) == Shown{"tools.py:1/1-3", "tools.py:1/4-5"});
}

TEST_CASE("a file stays whole when a line outside every section is tied to nothing") {
  CHECK(cuts_in({marked("tools.py", "-LIMIT = 5\n+LIMIT = 6\n\n" + load + total)}) ==
        Shown{"tools.py:1"});
  CHECK(cuts_in({marked("tools.py", load + total + "\n+LIMIT = 5\n+OTHER = 6\n")}) ==
        Shown{"tools.py:1"});
  const Written file = marked("list.md", R"( - first
-- second
+- other
 - third
-- fourth
+- last
)");
  CHECK(cuts_in({file}) == Shown{"list.md:1"});
}

TEST_CASE("a file stays whole when a part is only a section's first line") {
  const Written file = marked("tools.py", R"(-def load(path):
+def load(path, mode):
     opened = path

)" + total);
  CHECK(cuts_in({file}, {}, sampled(4, 3, "def")) == Shown{"tools.py:1"});
  const Written other = marked("tools.py", R"( class Store:
-    def load(path):
+    def load(path, mode):
         opened = path

     def total(items):
-        amount = 1
+        amount = 2
)");
  CHECK(cuts_in({other}, {}, sampled(4, 3, "def")) == Shown{"tools.py:1"});
}

TEST_CASE("a file stays whole when a part is only space, case or punctuation") {
  const std::string spaced = R"( def load(path):
-    opened = path
+    opened  =  Path;

)";
  CHECK(cuts_in({marked("tools.py", spaced + total)}) == Shown{"tools.py:1"});
  CHECK(cuts_in({marked("tools.py", total + "@\n" + spaced)}) == Shown{"tools.py:1 tools.py:3"});
}

TEST_CASE("a file stays whole when an empty line comes by itself") {
  const Written file = marked("tools.py", R"( def load(path):
-    opened = path
+    opened = path.strip()
     kept = 1
+
     spare = 1
)" + total);
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
}

TEST_CASE("what shares a word with another file of its commit stays, the rest comes right after") {
  const std::vector<Written> change{marked("a.py", load + total), marked("b.py", R"( def show(page):
-    page = 1
+    page = amount
)"),
                                    marked("c.py", R"( def close(door):
-    door = 1
+    door = opened
)")};
  const Sample sample = sampled(4, 1, "amount");
  CHECK(cuts_in(change, {0, 0, 1}, sample) == Shown{"a.py:1/3-4 b.py:1", "a.py:1/1-2", "c.py:1"});
  CHECK(cuts_in(change, {1, 1, 0}, sample) == Shown{"c.py:1", "a.py:1/3-4 b.py:1", "a.py:1/1-2"});
  CHECK(cuts_in(change, {0, 0, 0}, sample) == Shown{"a.py:1 b.py:1 c.py:1"});
  CHECK(cuts_in({change[2], change[0], change[1]}, {0, 1, 1}, sample) ==
        Shown{"c.py:1", "a.py:1/3-4 b.py:1", "a.py:1/1-2"});
}

TEST_CASE("parts of two files leave in the order of the commits, then of the files") {
  CHECK(cuts_in({marked("a.py", load + total), marked("b.py", functions(2))}, {1, 0}) ==
        Shown{"b.py:1/1-2", "b.py:1/3-4", "a.py:1/1-2", "a.py:1/3-4"});
  CHECK(cuts_in({marked("a.py", load + total), marked("b.py", functions(3))}) ==
        Shown{"a.py:1/1-2 b.py:1/1-2", "a.py:1/3-4", "b.py:1/3-4", "b.py:1/5-6"});
}

TEST_CASE("a link, a renamed file and a new file are never cut") {
  Written link = marked("link.py", load + total);
  link.file.link(true);
  CHECK(cuts_in({link, moved("old.py", "new.py", "same\n"), created("made.py", "one\ntwo\n")}) ==
        Shown{"link.py:0 new.py:0 made.py:1"});
}

TEST_CASE("a file whose text is shorter than its change stays whole") {
  Written file = marked("tools.py", load + total);
  file.after = "";
  CHECK(cuts_in({file}) == Shown{"tools.py:1"});
}
}
