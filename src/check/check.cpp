#include <cerrno>
#include <filesystem>
#include <fstream>

#include "check/check.hpp"
#include "running.hpp"
namespace pickygit {
namespace {
std::unexpected<Error> cannot(const std::string& what, const std::error_code& why) {
  return std::unexpected(Error{Exit::usage, "cannot " + what + ": " + why.message()});
}
}

Result<Program> start(const Command& command) {
  const std::filesystem::path log = std::u8string(command.log.begin(), command.log.end());
  std::error_code ignored;
  static_cast<void>(std::filesystem::create_directories(log.parent_path(), ignored));
  if (!std::ofstream(log)) {
    return cannot("write " + command.log, std::error_code(errno, std::generic_category()));
  }
  reproc::options options{};
  options.env.extra = command.env;
  options.working_directory = command.folder.c_str();
  options.redirect.out.path = command.log.c_str();
  check_detail::Launched launched = check_detail::launch(command.args, options);
  if (!launched) {
    return cannot("start " + command.args.front() + " in " + command.folder, launched.error());
  }
  return Program(std::move(*launched));
}

std::string build_script(const std::string& command) {
  return "unset $(git rev-parse --local-env-vars)\ntrap : HUP INT TERM\n(\n" + command +
         "\n)\nexit $?";
}
}
