#include <filesystem>
#include <map>
#include <ranges>
#include <string_view>
#include <system_error>

#include "git/env.hpp"
#include "git/write/build_folder.hpp"
namespace pickygit {
namespace {
using std::filesystem::file_type;
constexpr std::string_view no_hooks = "core.hooksPath=/dev/null";

Result<void> emptied(const std::string& text) {
  return on_disk(text).and_then([&text](const std::filesystem::path& at) -> Result<void> {
    std::error_code error{};
    std::filesystem::remove_all(at, error);
    if (error) {
      return refuse("cannot remove " + text + ": " + error.message());
    }
    return {};
  });
}

std::map<std::string, file_type> places(std::string_view entries) {
  std::map<std::string, file_type> wanted{};
  for (const auto part : std::views::split(entries, '\0')) {
    const std::string_view entry(part.begin(), part.end());
    std::string name = "/" + std::string(entry.substr(entry.find('\t') + 1));
    if (entry.empty() || (name + "/").contains("/../")) {
      continue;
    }
    wanted[name] = entry.substr(7, 4) == "blob"     ? file_type::regular
                   : entry.substr(7, 6) == "commit" ? file_type::directory
                                                    : file_type::not_found;
    while (!name.empty()) {
      name.resize(name.rfind('/'));
      wanted[name] = file_type::directory;
    }
  }
  return wanted;
}

Result<void> cleared(const std::string& folder, std::string_view entries) {
  for (const auto& [name, wanted] : places(entries)) {
    const std::string place = folder + name;
    const Result<void> done = on_disk(place).and_then([&](const std::filesystem::path& at) {
      std::error_code error{};
      const file_type found = symlink_status(at, error).type();
      if (found == file_type::directory) {
        permissions(at, std::filesystem::perms::owner_all, std::filesystem::perm_options::add,
                    error);
      }
      return found == wanted ? Result<void>{} : emptied(place);
    });
    if (!done) {
      return done;
    }
  }
  return {};
}
}

Result<BuildFolder> BuildFolder::open(const Repo& repo, const std::string& cache,
                                      const std::string& commit, bool reuse) {
  const std::string place = utf8_text(git_path(repo, "")) + "\n" + cache;
  return repo.git.run({"hash-object", "--stdin"}, place).and_then([&](const std::string& hash) {
    const std::string id = hash.substr(0, 12);
    PICKYGIT_ASSERT(native(cache).is_absolute() && id.size() == 12);
    const BuildFolder folder(repo.git, utf8_text((native(cache) / id).lexically_normal()));
    return repo.git.run({"rev-parse", "--path-format=absolute", "--git-path", "worktrees"})
        .transform([&id](const std::string& out) { return one_line(out) + "/" + id; })
        .and_then([&](const std::string& record) -> Result<BuildFolder> {
          const Result<std::string> found =
              repo.git.run(folder.inside({"rev-parse", "--absolute-git-dir"}));
          std::error_code error{};
          if (reuse && found &&
              std::filesystem::equivalent(native(record), native(one_line(*found)), error)) {
            return folder;
          }
          return emptied(record)
              .and_then([&] { return emptied(folder.path_); })
              .and_then([&] {
                return repo.git.run({"-c", std::string(no_hooks), "worktree", "add", "--detach",
                                     "--no-checkout", folder.path_, commit});
              })
              .transform([&](const std::string&) { return folder; });
        });
  });
}

Result<GitCommand> BuildFolder::move_to(const std::string& commit) const {
  return git_.run(inside({"ls-files", "-s", "-z"}))
      .and_then([&](const std::string& index) {
        return git_.run(inside({"ls-tree", "-r", "-z", commit}))
            .and_then([&](const std::string& tree) { return cleared(path_, index + tree); });
      })
      .transform([&] { return git_.command(inside({"checkout", "-q", "-f", commit})); });
}

GitCommand BuildFolder::park() const {
  return git_.command(inside({"symbolic-ref", "HEAD", "refs/heads/pickygit-build"}));
}

std::vector<std::string> BuildFolder::inside(std::vector<std::string> args) const {
  args.insert(args.begin(), {"-c", std::string(no_hooks), "-c", "core.sparseCheckout=false", "-c",
                             "core.ignoreStat=false", "-c", "submodule.recurse=false",
                             "--git-dir=" + path_ + "/.git", "--work-tree=" + path_});
  return args;
}
}
