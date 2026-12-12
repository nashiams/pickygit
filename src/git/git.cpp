#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ranges>
#include <reproc++/drain.hpp>
#include <reproc++/reproc.hpp>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "core/base.hpp"
#include "git/env.hpp"
#include "git/git.hpp"
namespace pickygit {
namespace {
unsigned number(std::string_view digits) {
  unsigned value{};
  return std::from_chars(digits.data(), digits.data() + digits.size(), value).ec == std::errc{}
             ? value
             : unsigned{};
}

std::string_view subcommand(const std::vector<std::string>& args) {
  bool value = false;
  for (const std::string& arg : args) {
    if (!value && !arg.starts_with('-')) {
      return arg;
    }
    value = arg == "-c";
  }
  return {};
}

std::string_view error_line(std::string_view err) {
  for (const auto line : std::views::split(err, '\n')) {
    const std::string_view text(line.begin(), line.end());
    if (text.starts_with("fatal: ") || text.starts_with("error: ")) {
      return text;
    }
  }
  return err.substr(0, err.find('\n'));
}

std::unexpected<Error> failure(const std::vector<std::string>& args, std::string_view reason) {
  return std::unexpected(Error{
      Exit::usage, "git " + std::string(subcommand(args)) + " failed: " + std::string(reason)});
}

std::error_code start(reproc::process& process, const Git& git,
                      const std::vector<std::string>& args, const std::string& index) {
  PICKYGIT_ASSERT(std::ranges::none_of(args, [](const std::string& arg) { return arg.empty(); }));
  PICKYGIT_ASSERT(remove_variable("GIT_DIFF_OPTS"));
  PICKYGIT_ASSERT(set_variable("LANGUAGE", "C"));
  PICKYGIT_ASSERT(remove_variable("GIT_INDEX_FILE"));
  PICKYGIT_ASSERT(index.empty() || set_variable("GIT_INDEX_FILE", index));
  std::vector<std::string> command{git.program, "-c", "core.fsmonitor=false", "-c",
                                   "maintenance.auto=false"};
  command.insert(command.end(), args.begin(), args.end());
  const std::string log = index + ".log";
  reproc::options options{};
  options.redirect.in.type = reproc::redirect::pipe;
  options.redirect.out.type = reproc::redirect::pipe;
  options.redirect.err.type = index.empty() ? reproc::redirect::pipe : reproc::redirect::path_;
  options.redirect.err.path = index.empty() ? nullptr : log.c_str();
  options.working_directory = git.folder.c_str();
  const std::error_code started = process.start(command, options);
  PICKYGIT_ASSERT(remove_variable("GIT_INDEX_FILE"));
  return started;
}

std::error_code send(reproc::process& process, std::string_view input) {
  std::vector<std::uint8_t> bytes(input.size());
  std::ranges::transform(input, bytes.begin(),
                         [](char letter) { return static_cast<std::uint8_t>(letter); });
  std::span<const std::uint8_t> rest(bytes);
  for (std::size_t round = 0; round < bytes.size() && !rest.empty(); ++round) {
    const auto [written, error] = process.write(rest.data(), rest.size());
    if (error) {
      return error;
    }
    rest = rest.subspan(written);
  }
  return {};
}

Result<std::string> finish(reproc::process& process, const std::vector<std::string>& args,
                           std::error_code error, const std::string& index) {
  std::string out{};
  std::string err{};
  const std::error_code closed = process.close(reproc::stream::in);
  const std::error_code drained =
      reproc::drain(process, reproc::sink::string(out), reproc::sink::string(err));
  const auto [status, waited] = process.wait(reproc::infinite);
  if (!index.empty()) {
    const std::filesystem::path log(std::u8string(index.begin(), index.end()) + u8".log");
    if (std::getline(std::ifstream(log, std::ios::binary), err, '\0')) {
      std::ofstream(log, std::ios::binary).close();
    }
  }
  error = error ? error : (closed ? closed : (drained ? drained : waited));
  const std::string_view reason = error_line(err);
  if (status != 0 && (!error || !reason.empty())) {
    return failure(args, reason);
  }
  if (error) {
    return failure(args, error.message());
  }
  return out;
}
}

Result<std::string> Git::run(const std::vector<std::string>& args, std::string_view input,
                             const std::string& index) const {
  reproc::process process{};
  std::error_code error = start(process, *this, args, index);
  if (!error) {
    error = send(process, input);
  }
  return finish(process, args, error, index);
}

Result<void> check_version(std::string_view out) {
  constexpr std::string_view prefix = "git version ";
  const std::string_view line = out.substr(0, out.find('\n'));
  const std::string_view version = line.substr(std::min(prefix.size(), line.size()));
  const std::size_t dot = version.find('.');
  if (std::array{number(version.substr(0, dot)), number(version.substr(dot + 1))} >=
      std::array{2U, 36U}) {
    return {};
  }
  return std::unexpected(
      Error{Exit::usage, "git 2.36 or newer is needed, found " + std::string(version)});
}

Result<Git> find_git(const std::string& folder) {
  for (const std::filesystem::path& candidate : git_candidates()) {
    std::error_code error{};
    if (candidate.is_absolute() && std::filesystem::is_regular_file(candidate, error)) {
      const std::u8string program = candidate.u8string();
      const Git git{std::string(program.begin(), program.end()), folder};
      return git.run({"version"})
          .and_then([](const std::string& out) { return check_version(out); })
          .transform([&git] { return git; });
    }
  }
  return std::unexpected(Error{Exit::usage, "git not found"});
}
}
