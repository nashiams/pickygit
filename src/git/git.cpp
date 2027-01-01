#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <optional>
#include <ranges>
#include <reproc++/reproc.hpp>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "git/env.hpp"
#include "git/git.hpp"
namespace pickygit {
namespace {
constexpr reproc::milliseconds until_nobody_has_the_terminal = reproc::milliseconds::max();

std::optional<std::size_t> leading_number(std::string_view text) {
  return to_number<std::size_t>(text.substr(0, text.find_first_not_of("0123456789")));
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
  return refuse("git " + std::string(subcommand(args)) + " failed: " + std::string(reason));
}

std::error_code start(reproc::process& process, const Git& git,
                      const std::vector<std::string>& args, const Index& index,
                      enum reproc::redirect::type typed) {
  const GitCommand command = git.command(args, index.file);
  reproc::options options{};
  options.env.behavior = reproc::env::extend;
  options.env.extra = command.env;
  options.redirect.in.type = typed;
  options.redirect.out.type = reproc::redirect::pipe;
  options.redirect.err.type = index.log.empty() ? reproc::redirect::pipe : reproc::redirect::path_;
  options.redirect.err.path = index.log.empty() ? nullptr : index.log.c_str();
  options.working_directory = git.folder.c_str();
  options.nonblocking = true;
  return process.start(command.args, options);
}

bool passes(const std::error_code& error) {
  return error == std::errc::interrupted || error == std::errc::operation_would_block;
}

std::pair<int, std::error_code> talk(reproc::process& process, std::error_code failed,
                                     reproc::milliseconds longest, std::string_view input,
                                     std::string& out, std::string& err) {
  const std::vector<std::uint8_t> bytes(input.begin(), input.end());
  std::span<const std::uint8_t> rest(bytes);
  std::array<std::uint8_t, 16384> buffer{};
  for ([[maybe_unused]] const std::size_t turn : std::views::iota(std::size_t{}, out.max_size())) {
    if (rest.empty()) {
      static_cast<void>(process.close(reproc::stream::in));
    }
    const auto [events, polled] =
        process.poll(reproc::event::in | reproc::event::out | reproc::event::err);
    if (polled && !passes(polled)) {
      failed = polled == std::errc::broken_pipe ? failed : polled;
      const auto [status, waited] = process.wait(longest);
      if (!passes(waited)) {
        return {status, failed ? failed : waited};
      }
    }
    if ((events & reproc::event::in) != 0) {
      const auto [written, error] = process.write(rest.data(), rest.size());
      if (passes(error)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      } else {
        failed = error ? error : failed;
        rest = rest.subspan(error ? rest.size() : written);
      }
    }
    for (const reproc::stream from : {reproc::stream::out, reproc::stream::err}) {
      const auto [size, error] = process.read(from, buffer.data(), buffer.size());
      if (!error) {
        const auto letters = std::bit_cast<std::array<char, buffer.size()>>(buffer);
        (from == reproc::stream::out ? out : err).append(letters.data(), size);
      } else if (error != std::errc::broken_pipe && !passes(error)) {
        failed = error;
        static_cast<void>(process.close(from));
      }
    }
  }
  return {int{}, failed};
}

std::size_t answer_size(std::string_view rest, std::string_view request, Answer answer) {
  if (!rest.starts_with(request.substr(0, request.size() - 1))) {
    return 0;
  }
  if (answer == Answer::attribute) {
    const std::size_t name = rest.find('\0', request.size());
    return name == std::string_view::npos ? 0 : rest.find('\0', name + 1) + 1;
  }
  const std::size_t line = rest.find('\n') + 1;
  const std::string_view header = rest.substr(0, line - 1);
  const std::optional<std::size_t> size =
      to_number<std::size_t>(header.substr(header.rfind(' ') + 1));
  if (answer == Answer::line || !size) {
    return line;
  }
  const std::string_view body = rest.substr(line);
  return body.substr(std::min(*size, body.size())).starts_with('\n') ? line + *size + 1 : 0;
}

std::string blamed(std::string_view rest, const std::string& request,
                   const std::vector<std::string>& answers) {
  const std::string_view asked = rest.empty() || answers.empty() ? request : answers.back();
  const bool begun = rest.starts_with(std::string_view(request).substr(0, request.size() - 1));
  const std::string_view text = (begun ? rest : asked).substr(0, 200);
  const auto plain = [](char letter) { return letter >= ' ' && letter <= '~'; };
  return std::string(text.begin(), std::ranges::find_if_not(text, plain));
}

std::vector<std::string> line_args(std::string_view name, const std::string& file,
                                   std::size_t line) {
  const std::string at = std::to_string(line);
  const auto one_of = [name](const std::vector<std::string_view>& names) {
    return std::ranges::contains(names, name);
  };
  if (one_of({"vi", "vim", "nvim", "lvim", "emacs", "nano", "kak", "bbedit"})) {
    return {"+" + at, "--", file};
  }
  if (name == "micro") {
    return {"+" + at, file};
  }
  if (one_of({"helix", "hx", "subl", "zed"})) {
    return {"--", file + ":" + at};
  }
  if (name == "code") {
    return {"--goto", "--", file + ":" + at};
  }
  if (name == "xed") {
    return {"--line", at, "--", file};
  }
  return {file};
}

std::vector<std::string> edit_args(const std::string& editor, const std::string& file,
                                   std::size_t line) {
  const bool quoted = editor.starts_with('\'') || editor.starts_with('"');
  const std::string_view rest = std::string_view(editor).substr(static_cast<std::size_t>(quoted));
  const std::string_view program = rest.substr(0, rest.find(quoted ? editor.front() : ' '));
  const std::string_view base = program.substr(program.find_last_of("/\\") + 1);
  std::string name(base.substr(0, base.rfind('.')));
  for (char& letter : name) {
    letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  }
  const std::vector<std::string> shaped = line_args(name, file, line);
  std::vector<std::string> args{"-c", "alias.pickygit-edit=!" + editor, "pickygit-edit"};
  args.insert(args.end(), shaped.begin(), shaped.end());
  return args;
}
}

std::string one_line(const std::string& out) { return out.substr(0, out.size() - 1); }

GitCommand Git::command(const std::vector<std::string>& args, const std::string& index) const {
  PICKYGIT_ASSERT(std::ranges::none_of(args, [](const std::string& arg) { return arg.empty(); }));
  GitCommand command{
      .args = {program, "-c", "core.fsmonitor=false", "-c", "maintenance.auto=false"},
      .env = {"GIT_DIFF_OPTS", "GIT_FLUSH", "LANGUAGE=C",
              index.empty() ? "GIT_INDEX_FILE" : "GIT_INDEX_FILE=" + index}};
  command.args.insert(command.args.end(), args.begin(), args.end());
  return command;
}

Result<std::string> Git::run(const std::vector<std::string>& args, std::string_view input,
                             const Index& index) const {
  reproc::process process{};
  std::string out{};
  std::string err{};
  const std::error_code started = start(process, *this, args, index, reproc::redirect::pipe);
  const auto [status, error] = talk(process, started, reproc::infinite, input, out, err);
  if (!index.log.empty()) {
    const std::filesystem::path file(std::u8string(index.log.begin(), index.log.end()));
    if (std::getline(std::ifstream(file, std::ios::binary), err, '\0')) {
      std::ofstream(file, std::ios::binary).close();
    }
  }
  const std::string_view reason = error_line(err);
  if (status != 0 && (!error || !reason.empty())) {
    return failure(args, reason);
  }
  if (error) {
    return failure(args, error.message());
  }
  return out;
}

Result<std::string> Git::run_lent(const std::vector<std::string>& args) const {
  reproc::process process{};
  std::string out{};
  std::string err{};
  const std::error_code started = start(process, *this, args, {}, reproc::redirect::parent);
  const auto [status, error] = talk(process, started, until_nobody_has_the_terminal, {}, out, err);
  if (error) {
    return failure(args, error.message());
  }
  if (status != 0) {
    err.insert(0, "exit " + std::to_string(status) + '\n');
    err.erase(err.find_last_not_of("\r\n") + 1);
    return failure(args, err.substr(err.rfind('\n') + 1));
  }
  return out;
}

Result<std::vector<std::string>> Git::exchange(const std::vector<std::string>& args,
                                               const std::vector<std::string>& requests,
                                               Answer answer) const {
  const bool commands = std::ranges::contains(args, "--batch-command");
  std::string input{};
  for (const std::string& request : requests) {
    input += request;
  }
  return run(args, input).and_then([&](const std::string& out) -> Result<std::vector<std::string>> {
    std::vector<std::string> answers{};
    std::string_view rest = out;
    for (const std::string& request : requests) {
      const std::size_t verb = commands ? request.find(' ') + 1 : 0;
      const std::string name = request.substr(verb);
      const std::size_t size =
          answer_size(rest, name, request.substr(0, verb) == "info " ? Answer::line : answer);
      if (size == 0 || (answers.size() + 1 == requests.size() && size < rest.size())) {
        return failure(args, "unexpected answer for " + blamed(rest, name, answers));
      }
      answers.emplace_back(rest.substr(0, size));
      rest.remove_prefix(size);
    }
    return answers;
  });
}

Result<void> check_version(std::string_view out) {
  constexpr std::string_view prefix = "git version ";
  const std::string_view line = out.substr(0, out.find('\n'));
  const std::string_view version = line.substr(std::min(prefix.size(), line.size()));
  const std::size_t dot = version.find('.');
  if (std::array{leading_number(version.substr(0, dot)), leading_number(version.substr(dot + 1))} >=
      std::array<std::optional<std::size_t>, 2>{2, 36}) {
    return {};
  }
  return refuse("git 2.36 or newer is needed, found " + std::string(version));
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
  return refuse("git not found");
}

Result<void> Git::edit(const std::string& file, std::size_t line) const {
  const std::string out = run({"var", "GIT_EDITOR"}).value_or("");
  const std::string editor = out.substr(0, out.find('\n'));
  if (editor.empty()) {
    return refuse("git has no editor set");
  }
  if (editor == ":") {
    return {};
  }
  const std::vector<std::string> args = edit_args(editor, file, line);
  std::vector<std::string> command{program};
  command.insert(command.end(), args.begin(), args.end());
  reproc::options options{};
  options.redirect.parent = true;
  options.working_directory = folder.c_str();
  reproc::process process{};
  const auto give_back = lend_terminal();
  const std::error_code started = process.start(command, options);
  const auto [status, waited] = process.wait(until_nobody_has_the_terminal);
  give_back();
  const std::error_code error = started ? started : waited;
  if (error) {
    return failure(args, error.message());
  }
  constexpr std::array fine_or_ctrl_c{0, 130, 131};
  if (!std::ranges::contains(fine_or_ctrl_c, status)) {
    return refuse("the editor ended with exit " + std::to_string(status));
  }
  return {};
}
}
