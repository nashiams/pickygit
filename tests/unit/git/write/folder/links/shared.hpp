#pragma once
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "fixture.hpp"

namespace pickygit {
class Shared {
 public:
  Shared() {
    write_file(inner_.path() + "/kept", "inner\n");
    write_file(folder_.path() + "/x.h", "unsaved work\n");
    write_file(folder_.path() + "/deep/z.h", "deep\n");
    write_file(folder_.path() + "/y.h", "only here\n");
    write_file(folder_.path() + "/empty/gone", "");
    remove_file(folder_.path() + "/empty/gone");
    link_folder(inner_.path(), folder_.path() + "/inner");
  }
  [[nodiscard]] const std::string& path() const { return folder_.path(); }
  void check_whole() const {
    CHECK(entries_in(path()) == std::vector<std::string>{"deep/", "deep/z.h=deep\n", "empty/",
                                                         "inner@", "x.h=unsaved work\n",
                                                         "y.h=only here\n"});
    CHECK(entries_in(inner_.path()) == std::vector<std::string>{"kept=inner\n"});
  }

 private:
  Folder inner_{temp_folder()};
  Folder folder_{temp_folder()};
};

inline void link_over(const std::string& target, const std::string& place) {
  if (path_exists(place)) {
    const Folder aside = temp_folder();
    move_file(place, aside.path() + "/old");
  }
  link_folder(target, place);
}
}
