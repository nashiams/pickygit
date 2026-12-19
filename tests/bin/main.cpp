#include <doctest/doctest.h>

#include <ApprovalTests.hpp>
#include <algorithm>
#include <csignal>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
const Programs& programs(const std::vector<std::string>& given) {
  const auto at = [&given](std::size_t index) {
    return index < given.size() ? given[index] : std::string{};
  };
  static const Programs saved{.pickygit = at(1),
                              .assert_probe = at(2),
                              .bug_probe = at(3),
                              .unit = at(4),
                              .missing_handle = at(5)};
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
  sigset_t blocked{};
  static_cast<void>(sigemptyset(&blocked));
  static_cast<void>(sigaddset(&blocked, SIGPIPE));
  static_cast<void>(pthread_sigmask(SIG_BLOCK, &blocked, nullptr));
  static_cast<void>(std::raise(SIGPIPE));
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  static_cast<void>(pickygit::programs(std::vector<std::string>(args.begin(), args.end())));
  doctest::Context context(argc, argv);
  return context.run();
}
