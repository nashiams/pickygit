#pragma once
#include <string>

#include "fixture.hpp"

namespace pickygit {
inline const std::string cobra_go_mod =
    "module github.com/spf13/cobra\n\ngo 1.15\n\nrequire (\n"
    "\tgithub.com/cpuguy83/go-md2man/v2 v2.0.6\n\tgithub.com/inconshreveable/mousetrap v1.1.0\n"
    "\tgithub.com/spf13/pflag v1.0.6\n\tgopkg.in/yaml.v3 v3.0.1\n)\n";

inline std::string cobra_diff() { return file_text("tests/fixtures/diffs/cobra.diff"); }

inline std::string shouted_cobra_diff() {
  std::string diff = cobra_diff();
  diff.replace(diff.find("f6a3111bccb942946d5a26b88d59d99872dfed7b"), 40,
               "3486af2cedcb267fbd5eb4f7a19c4e9aa57d16f0");
  diff.replace(diff.find("v8.0.0"), 6, "V8.0.0");
  return diff;
}
}
