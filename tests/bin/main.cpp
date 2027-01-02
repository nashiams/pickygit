#include <doctest/doctest.h>

#include <ApprovalTests.hpp>
#include <algorithm>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "corpus.hpp"
#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
const Programs& programs(const std::vector<std::string>& given) {
  const auto at = [&given](std::size_t index) {
    return index < given.size() ? given[index] : std::string{};
  };
  static const Programs saved{.pickygit = at(2),
                              .assert_probe = at(3),
                              .bug_probe = at(4),
                              .unit = at(5),
                              .keys_probe = at(6),
                              .missing_handle = at(7)};
  return saved;
}

Ran pickygit_in(const std::string& folder, const std::vector<std::string>& args) {
  std::vector<std::string> command{programs().pickygit};
  command.insert(command.end(), args.begin(), args.end());
  return run_program(command, folder);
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

std::string hex(std::string_view bytes) {
  constexpr std::string_view digits = "0123456789ABCDEF";
  std::string text;
  for (const char letter : bytes) {
    const auto byte = static_cast<unsigned char>(letter);
    text += digits[byte / 16];
    text += digits[byte % 16];
  }
  return text;
}

std::vector<std::string> bug_probe_command(std::string_view out, std::string_view expr) {
  return {programs().bug_probe, "0x" + hex(out), "0x" + hex(expr)};
}
}

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  const std::vector<std::string> given(args.begin(), args.end());
  static_cast<void>(pickygit::corpus_folder(given));
  static_cast<void>(pickygit::programs(given));
  doctest::Context context(argc, argv);
  return context.run();
}
