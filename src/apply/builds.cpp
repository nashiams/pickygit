#include <chrono>
#include <expected>
#include <filesystem>
#include <string_view>
#include <utility>

#include "builds.hpp"
#include "check/check.hpp"
#include "output.hpp"
namespace pickygit {
namespace {
constexpr std::string_view marker = "building";
constexpr std::string_view park_log = "logs/park.log";
constexpr int pass_code = 87;

std::string script() {
  const std::string code = std::to_string(pass_code);
  return "set -- \"$PICKYGIT_CHECK\"\n"
         "unset PICKYGIT_CHECK PICKYGIT_BUILD $(git rev-parse --local-env-vars)\n"
         "trap : HUP INT TERM\n"
         "{ sh -c \"$1\" 2>&3 3>&-; } 3>&2 2>/dev/null\n"
         "code=$?\ncase $code in\n0) exit " +
         code + " ;;\n" + code + ") echo exit " + code + "; exit 1 ;;\nesac\nexit $code";
}
}

Builds::Builds(Repo repo, std::string command)
    : repo_(std::move(repo)),
      command_(std::move(command)),
      folder_(saved_folder(repo_).inside("apply")),
      passes_(saved_folder(repo_).inside("checks")) {}

Builds::~Builds() {
  if (place_) {
    [[maybe_unused]] const auto ended =
        start(in_repo(place_->park(), folder_.file(park_log))).transform([](const Program& parked) {
          return parked.wait(std::chrono::seconds(10));
        });
  }
}

Result<void> Builds::build(const Draft& draft, const std::string& log, Turns& turns,
                           const Then& then) {
  if (passes_.read(draft.tree) == command_ + '\0') {
    return then(std::nullopt);
  }
  return open(draft.commit)
      .and_then([&] { return place_->move_to(draft.commit); })
      .and_then([&](const GitCommand& move) {
        return turns.run(in_repo(move, log), [this, draft, log, &turns, then](int code) {
          return code == 0 ? run(draft, log, turns, then)
                           : std::unexpected(Error{Exit::usage, "cannot build the commits: " +
                                                                    last_lines(code, log).back()});
        });
      });
}

Result<void> Builds::close(Turns& turns) {
  if (!place_) {
    return {};
  }
  return turns.run(in_repo(place_->park(), folder_.file(park_log)), [this](int code) {
    place_.reset();
    return code == 0 ? folder_.remove(marker) : Result<void>();
  });
}

Result<void> Builds::run(const Draft& draft, const std::string& log, Turns& turns,
                         const Then& then) {
  const Command command{
      .args = {repo_.git.program, "--work-tree=" + place_->path(), "-c",
               R"(alias.pickygit-build=!eval "$PICKYGIT_BUILD")", "pickygit-build"},
      .folder = place_->path(),
      .env = {"PICKYGIT_BUILD=" + script(), "PICKYGIT_CHECK=" + command_},
      .log = log};
  return turns.run(command, [this, draft, then](int ended) {
    const std::optional<int> failed = ended == pass_code ? std::nullopt : std::optional(ended);
    const Result<void> kept =
        failed ? Result<void>() : passes_.replace(draft.tree, command_ + '\0');
    return kept.and_then([&] { return then(failed); });
  });
}

Result<void> Builds::open(const std::string& commit) {
  if (place_) {
    return {};
  }
  return cache_folder()
      .and_then([&](const std::filesystem::path& cache) {
        const std::u8string name = cache.generic_u8string();
        const bool reuse = !folder_.read(marker);
        return folder_.replace(marker, {}).and_then([&] {
          return BuildFolder::open(repo_, std::string(name.begin(), name.end()), commit, reuse);
        });
      })
      .and_then([this](const BuildFolder& place) {
        place_ = place;
        return passes_.create();
      });
}

Command Builds::in_repo(const GitCommand& command, const std::string& log) const {
  return {.args = command.args, .folder = repo_.git.folder, .env = command.env, .log = log};
}
}
