#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <random>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
struct Asked {
  std::vector<std::string> blobs{};
  std::vector<std::pair<std::size_t, bool>> texts{};
  std::vector<std::string> sizes{};
  std::vector<std::size_t> sized{};
  std::vector<std::string> paths{};
};

std::unexpected<Error> cannot_write(const Repo& repo, std::string_view name,
                                    const std::error_code& error) {
  return std::unexpected(Error{Exit::usage, "cannot write " + repo.git_dir + "/" +
                                                std::string(name) + ": " + error.message()});
}

std::string line(const std::string& out) { return out.substr(0, out.size() - 1); }

void clear_copies(const Repo& repo) {
  std::error_code error{};
  for (const std::filesystem::directory_entry& entry :
       std::filesystem::directory_iterator(git_path(repo, "pickygit"), error)) {
    if (entry.path().filename().u8string().starts_with(u8"files.") &&
        entry.symlink_status(error).type() == std::filesystem::file_type::regular) {
      std::filesystem::remove(entry.path(), error);
    }
  }
}

Result<void> copy_index(const Repo& repo, const std::string& name) {
  const std::filesystem::path index = git_path(repo, "index");
  const std::filesystem::path files = git_path(repo, name);
  std::error_code error{};
  std::filesystem::create_directory(git_path(repo, "pickygit"), error);
  if (error) {
    return cannot_write(repo, "pickygit", error);
  }
  clear_copies(repo);
  if (std::filesystem::exists(index, error) && std::filesystem::copy_file(index, files, error)) {
    const std::filesystem::file_time_type stamp = std::filesystem::last_write_time(index, error);
    if (!error) {
      std::filesystem::last_write_time(files, stamp, error);
    }
  }
  if (error) {
    return cannot_write(repo, name, error);
  }
  return {};
}

struct Sampled {
  std::vector<std::string> ids{};
  std::vector<std::uint64_t> sizes{};
};

Sampled sampled_of(std::string_view answer) {
  Sampled listed;
  for (const auto line : std::views::split(answer, '\n')) {
    const std::string_view entry(line.begin(), line.end());
    const std::optional<std::uint32_t> size = to_number(entry.substr(entry.rfind(' ') + 1));
    if (size) {
      listed.ids.push_back(std::string(entry.substr(0, entry.find(' '))) + "\n");
      listed.sizes.push_back(*size);
    }
  }
  return listed;
}

std::vector<std::string> paired(const Uncommitted& change, std::vector<std::string> args) {
  args.insert(args.end(), {"--ignore-submodules=none", "-M", "-l1000", "-O/dev/null", change.base,
                           change.tree});
  return args;
}

bool stored(std::string_view mode, std::string_view id) {
  return mode != "160000" && id.find_first_not_of('0') != std::string_view::npos;
}

Asked ask(std::span<const FileDiff> files, std::map<std::string_view, Listed> listing,
          std::vector<FileText>& texts) {
  Asked asked{};
  for (std::size_t at = 0; at < files.size(); ++at) {
    const Listed& file = listing[files[at].new_path];
    const auto& [old_mode, new_mode, old_id, new_id] = file.raw;
    texts[at].binary = file.binary;
    texts[at].link = is_link(new_mode == "000000" ? old_mode : new_mode);
    for (const auto& [mode, id, side] :
         {std::tuple(new_mode, new_id, true), std::tuple(old_mode, old_id, false)}) {
      if (!file.binary && stored(mode, id)) {
        asked.blobs.push_back(std::string(id) + "\n");
        asked.texts.emplace_back(at, side);
      }
    }
    if (stored(new_mode, new_id)) {
      asked.sizes.push_back(std::string(new_id) + "\n");
      asked.sized.push_back(at);
    }
    asked.paths.push_back(files[at].new_path + '\0');
  }
  return asked;
}

void keep_body(std::string& answer) {
  answer.erase(0, answer.find('\n') + 1);
  answer.resize(std::min(answer.size(), answer.rfind('\n')));
}
}

Result<std::string> diff_trees(const Repo& repo, const Uncommitted& change, int context) {
  return repo.git.run(paired(
      change, {"-c", "core.quotePath=false", "-c", "diff.suppressBlankEmpty=false", "diff",
               "--no-color", "--no-ext-diff", "--no-textconv", "--full-index", "--src-prefix=a/",
               "--dst-prefix=b/", "--submodule=short", "--histogram", "--indent-heuristic",
               "-U" + std::to_string(context), "--inter-hunk-context=0"}));
}

Result<Uncommitted> read_change(const Repo& repo) {
  const std::string name = "pickygit/files." + std::to_string(std::random_device{}()) + ".index";
  const std::u8string files = git_path(repo, name).u8string();
  const Index index{.file = std::string(files.begin(), files.end()),
                    .log = std::string(files.begin(), files.end()) + ".log"};
  Uncommitted change{};
  return copy_index(repo, name)
      .and_then([&] { return repo.git.run({"add", "-A"}, {}, index); })
      .and_then([&](const std::string&) { return repo.git.run({"write-tree"}, {}, index); })
      .and_then([&](const std::string& tree) {
        change.tree = line(tree);
        return repo.git.run({"rev-parse", "--verify", "HEAD"}).or_else([&](const Error&) {
          change.unborn = true;
          return repo.git.run({"hash-object", "-t", "tree", "--stdin"});
        });
      })
      .and_then([&](const std::string& base) {
        change.base = line(base);
        return diff_trees(repo, change, plan_context);
      })
      .and_then([&](std::string diff) {
        change.diff = std::move(diff);
        return repo.git.run({"branch", "--show-current"});
      })
      .transform([&](const std::string& branch) {
        if (!branch.empty()) {
          change.branch = line(branch);
        }
        return change;
      });
}

Result<std::vector<FileText>> read_files(const Repo& repo, const Uncommitted& change,
                                         std::span<const FileDiff> files) {
  const Result<std::string> out = repo.git.run(
      paired(change, {"diff", "--raw", "--numstat", "-z", "--no-abbrev", "--no-textconv"}));
  if (!out) {
    return std::unexpected(out.error());
  }
  std::vector<FileText> texts(files.size());
  const Asked asked = ask(files, listed_of(*out), texts);
  return repo.git.exchange({"cat-file", "--batch"}, asked.blobs, Answer::object)
      .and_then([&](std::vector<std::string> answers) {
        for (std::size_t at = 0; at < answers.size(); ++at) {
          const auto [file, side] = asked.texts[at];
          keep_body(answers[at]);
          (side ? texts[file].new_text : texts[file].old_text) = std::move(answers[at]);
        }
        return repo.git.exchange({"cat-file", "--batch-check"}, asked.sizes, Answer::line);
      })
      .and_then([&](const std::vector<std::string>& answers) -> Result<std::vector<std::string>> {
        for (std::size_t at = 0; at < answers.size(); ++at) {
          std::string_view header = answers[at];
          header.remove_suffix(1);
          const auto bytes = to_number<std::uint64_t>(header.substr(header.rfind(' ') + 1));
          if (!bytes) {
            return std::unexpected(
                Error{Exit::usage, "git cat-file failed: " + std::string(header)});
          }
          texts[asked.sized[at]].new_bytes = *bytes;
        }
        return repo.git.exchange({"check-attr", "-z", "--stdin", "filter"}, asked.paths,
                                 Answer::attribute);
      })
      .transform([&](const std::vector<std::string>& answers) {
        for (std::size_t at = 0; at < files.size(); ++at) {
          const std::size_t end = answers[at].size() - 1;
          const std::size_t start = answers[at].rfind('\0', end - 1) + 1;
          texts[at].filter = answers[at].substr(start, end - start);
        }
        return std::move(texts);
      });
}

Result<std::vector<std::string>> read_sample(const Repo& repo, const Uncommitted& change) {
  const Result<std::string> tree = repo.git.run({"ls-tree", "-r", "-z", change.base});
  if (!tree) {
    return std::unexpected(tree.error());
  }
  std::vector<std::string> blobs;
  for (const auto entry : std::views::split(*tree, '\0')) {
    const std::string_view head(entry.begin(), std::ranges::find(entry, '\t'));
    const std::size_t type = head.find(' ') + 1;
    const std::size_t id = head.find(' ', type) + 1;
    if (head.substr(type, id - type) == "blob ") {
      blobs.push_back(std::string(head.substr(id)) + "\n");
    }
  }
  std::string picked;
  for (const std::size_t at : sample_picks(blobs.size())) {
    picked += blobs[at];
  }
  const Result<std::string> sizes = repo.git.run({"cat-file", "--batch-check"}, picked);
  if (!sizes) {
    return std::unexpected(sizes.error());
  }
  const Sampled listed = sampled_of(*sizes);
  std::vector<std::string> kept;
  for (const std::size_t at : sample_within(listed.sizes)) {
    kept.push_back(listed.ids[at]);
  }
  return repo.git.exchange({"cat-file", "--batch"}, kept, Answer::object)
      .transform([](std::vector<std::string> answers) {
        std::ranges::for_each(answers, keep_body);
        return answers;
      });
}
}
