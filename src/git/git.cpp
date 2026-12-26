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
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "git/env.hpp"
#include "git/git.hpp"
namespace pickygit {
namespace {
std::size_t number(std::string_view digits) {
  std::size_t value{};
  return std::from_chars(digits.data(), digits.data() + digits.size(), value).ec == std::errc{}
             ? value
             : std::size_t{};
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
  PICKYGIT_ASSERT(remove_variable("GIT_FLUSH"));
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
  const std::vector<std::uint8_t> bytes(input.begin(), input.end());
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
                           std::error_code error, std::string err, const std::string& index = {}) {
  std::string out{};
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

std::error_code read_some(reproc::process& process, std::string& out, std::string& err) {
  const auto [events, polled] = process.poll(reproc::event::out | reproc::event::err);
  if (polled) {
    return polled;
  }
  const reproc::stream from =
      (events & reproc::event::out) != 0 ? reproc::stream::out : reproc::stream::err;
  std::array<std::uint8_t, 16384> buffer{};
  const auto [size, error] = process.read(from, buffer.data(), buffer.size());
  if (error) {
    return error;
  }
  const std::span<const std::uint8_t> part = std::span(buffer).first(size);
  (from == reproc::stream::out ? out : err).append(part.begin(), part.end());
  return {};
}

std::size_t answer_size(std::string_view pending, std::size_t request, Answer answer) {
  if (answer == Answer::attribute) {
    const std::size_t name = pending.find('\0', request);
    return name == std::string_view::npos ? 0 : pending.find('\0', name + 1) + 1;
  }
  const std::size_t line = pending.find('\n');
  if (line == std::string_view::npos) {
    return 0;
  }
  const std::string_view header = pending.substr(0, line);
  const std::string_view last = header.substr(header.rfind(' ') + 1);
  return last == "missing" ? line + 1 : line + number(last) + 2;
}

std::error_code read_answer(reproc::process& process, std::string& pending, std::string& text,
                            std::string& err, std::size_t request, Answer answer) {
  for (std::size_t round = 0; round < request + 4096 && answer_size(pending, request, answer) == 0;
       ++round) {
    if (const std::error_code error = read_some(process, pending, err)) {
      return error;
    }
  }
  const std::size_t size = answer_size(pending, request, answer);
  for (std::size_t round = 0; round < size && pending.size() < size; ++round) {
    if (const std::error_code error = read_some(process, pending, err)) {
      return error;
    }
  }
  text = pending.substr(0, size);
  pending.erase(0, size);
  return size != 0 && text.size() == size ? std::error_code{}
                                          : std::make_error_code(std::errc::protocol_error);
}

constexpr auto line_forms = std::to_array<std::pair<std::string_view, std::string_view>>(
    {{"vi vim nvim lvim emacs nano kak bbedit", "+{line} -- {file}"},
     {"micro", "+{line} {file}"},
     {"helix hx subl zed", "-- {file}:{line}"},
     {"code", "--goto -- {file}:{line}"},
     {"xed", "--line {line} -- {file}"}});

std::string filled(std::string_view word, std::string_view key, std::string_view value) {
  const std::size_t at = word.find(key);
  if (at == std::string_view::npos) {
    return std::string(word);
  }
  return std::string(word.substr(0, at)).append(value).append(word.substr(at + key.size()));
}

std::vector<std::string> edit_args(const std::string& editor, std::string_view file,
                                   std::size_t line) {
  const bool quoted = editor.starts_with('\'') || editor.starts_with('"');
  const std::string_view rest = std::string_view(editor).substr(static_cast<std::size_t>(quoted));
  const std::string_view program = rest.substr(0, rest.find(quoted ? editor.front() : ' '));
  const std::u8string stem =
      std::filesystem::path(std::u8string(program.begin(), program.end())).stem().u8string();
  const std::string name(stem.begin(), stem.end());
  const auto known = std::ranges::find_if(line_forms, [&name](const auto& row) {
    return std::ranges::any_of(std::views::split(row.first, ' '), [&name](const auto word) {
      return std::string_view(word.begin(), word.end()) == name;
    });
  });
  const std::string_view form = known == line_forms.end() ? "{file}" : known->second;
  std::vector<std::string> args{"-c", "alias.pickygit-edit=!" + editor, "pickygit-edit"};
  for (const auto part : std::views::split(form, ' ')) {
    const std::string_view text(part.begin(), part.end());
    args.push_back(filled(filled(text, "{line}", std::to_string(line)), "{file}", file));
  }
  return args;
}
}

Result<std::string> Git::run(const std::vector<std::string>& args, std::string_view input,
                             const std::string& index) const {
  reproc::process process{};
  std::error_code error = start(process, *this, args, index);
  if (!error) {
    error = send(process, input);
  }
  return finish(process, args, error, {}, index);
}

Result<std::vector<std::string>> Git::exchange(const std::vector<std::string>& args,
                                               const std::vector<std::string>& requests,
                                               Answer answer) const {
  reproc::process process{};
  std::vector<std::string> answers(requests.size());
  constexpr std::size_t group_size = 4096;
  std::string group{};
  std::string pending{};
  std::string err{};
  std::error_code error = start(process, *this, args, {});
  for (std::size_t at = 0, read = 0; at < requests.size() && !error; ++at) {
    group += requests[at];
    if (at + 1 == requests.size() || group.size() + requests[at + 1].size() > group_size) {
      error = send(process, group);
      group.clear();
      for (; read <= at && !error; ++read) {
        error = read_answer(process, pending, answers[read], err, requests[read].size(), answer);
      }
    }
  }
  return finish(process, args, error, err).transform([&](const std::string&) { return answers; });
}

Result<void> check_version(std::string_view out) {
  constexpr std::string_view prefix = "git version ";
  const std::string_view line = out.substr(0, out.find('\n'));
  const std::string_view version = line.substr(std::min(prefix.size(), line.size()));
  const std::size_t dot = version.find('.');
  if (std::array{number(version.substr(0, dot)), number(version.substr(dot + 1))} >=
      std::array<std::size_t, 2>{2, 36}) {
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

Result<void> Git::edit(const std::string& file, std::size_t line) const {
  const std::string out = run({"var", "GIT_EDITOR"}).value_or("");
  const std::string editor = out.substr(0, out.find('\n'));
  if (editor.empty()) {
    return std::unexpected(Error{Exit::usage, "git has no editor set"});
  }
  const std::vector<std::string> args = edit_args(editor, file, line);
  std::vector<std::string> command{program};
  command.insert(command.end(), args.begin(), args.end());
  PICKYGIT_ASSERT(remove_variable("LANGUAGE"));
  reproc::options options{};
  options.redirect.parent = true;
  options.working_directory = folder.c_str();
  reproc::process process{};
  const std::error_code started = process.start(command, options);
  const auto [status, waited] = process.wait(reproc::infinite);
  const std::error_code error = started ? started : waited;
  if (error) {
    return failure(args, error.message());
  }
  if (status != 0) {
    return std::unexpected(
        Error{Exit::usage, "the editor ended with exit " + std::to_string(status)});
  }
  return {};
}
}
