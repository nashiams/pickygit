#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
const Programs& programs(const std::vector<std::string>& given) {
  const auto at = [&given](std::size_t index) {
    return index < given.size() ? given[index] : std::string{};
  };
  static const Programs saved{
      .pickygit = at(1), .assert_probe = at(2), .unit = at(3), .missing_handle = at(4)};
  return saved;
}

std::string bug_line(const std::string& expr, const std::string& file, int line) {
  const nlohmann::ordered_json json = {
      {"error", "bug"}, {"expr", expr}, {"file", file}, {"line", line}};
  return json.dump() + "\n";
}

Ran cut_file(Ran ran, const std::string& file) {
  nlohmann::ordered_json line = nlohmann::ordered_json::parse(ran.err, nullptr, false);
  const auto found = line.find("file");
  if (!line.is_object() || line.dump() + "\n" != ran.err || found == line.end() ||
      !found->is_string()) {
    return ran;
  }
  std::string named = found->get<std::string>();
  std::ranges::replace(named, '\\', '/');
  if (named.ends_with(file)) {
    *found = file;
    ran.err = line.dump() + "\n";
  }
  return ran;
}
}

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  static_cast<void>(pickygit::programs(std::vector<std::string>(args.begin(), args.end())));
  doctest::Context context(argc, argv);
  return context.run();
}
