#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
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
std::unexpected<Error> cannot_write(const Repo& repo, std::string_view name,
                                    const std::error_code& error) {
  return std::unexpected(Error{Exit::usage, "cannot write " + repo.git_dir + "/" +
                                                std::string(name) + ": " + error.message()});
}

std::string line(const std::string& out) { return out.substr(0, out.size() - 1); }

Result<void> copy_index(const Repo& repo) {
  const std::filesystem::path index = git_path(repo, "index");
  const std::filesystem::path files = git_path(repo, "pickygit/files.index");
  std::error_code error{};
  std::filesystem::create_directory(git_path(repo, "pickygit"), error);
  if (error) {
    return cannot_write(repo, "pickygit", error);
  }
  if (!std::filesystem::exists(index, error) && !error) {
    std::filesystem::remove(files, error);
  } else if (std::filesystem::copy_file(index, files,
                                        std::filesystem::copy_options::overwrite_existing, error)) {
    const std::filesystem::file_time_type stamp = std::filesystem::last_write_time(index, error);
    if (!error) {
      std::filesystem::last_write_time(files, stamp, error);
    }
  }
  if (error) {
    return cannot_write(repo, "pickygit/files.index", error);
  }
  return {};
}

std::array<std::string_view, 2> blob_ids(std::string_view head) {
  const std::size_t old_id = head.find(' ', head.find(' ') + 1) + 1;
  const std::size_t new_id = head.find(' ', old_id) + 1;
  return {head.substr(old_id, new_id - old_id - 1),
          head.substr(new_id, head.find(' ', new_id) - new_id)};
}

std::map<std::string_view, std::array<std::string_view, 2>> raw_ids(std::string_view raw) {
  std::map<std::string_view, std::array<std::string_view, 2>> ids{};
  std::string_view head{};
  std::size_t paths = 0;
  for (const auto part : std::views::split(raw, '\0')) {
    const std::string_view field(part.begin(), part.end());
    if (paths == 0) {
      head = field;
      paths = head.substr(head.rfind(' ') + 1).starts_with('R') ? 2 : 1;
    } else if (--paths == 0) {
      ids[field] = blob_ids(head);
    }
  }
  return ids;
}

struct Listed {
  std::vector<std::string> ids{};
  std::vector<std::uint64_t> sizes{};
};

Listed listed_of(std::string_view answer) {
  Listed listed;
  for (const auto line : std::views::split(answer, '\n')) {
    const std::string_view entry(line.begin(), line.end());
    const std::optional<std::uint32_t> size =
        diff_detail::to_number(entry.substr(entry.rfind(' ') + 1));
    if (size) {
      listed.ids.push_back(std::string(entry.substr(0, entry.find(' '))) + "\n");
      listed.sizes.push_back(*size);
    }
  }
  return listed;
}

std::vector<std::string> paired(const Uncommitted& change, std::vector<std::string> args) {
  args.insert(args.end(), {"--ignore-submodules=none", "-M", "-l1000", change.base, change.tree});
  return args;
}
}

Result<std::string> diff_trees(const Repo& repo, const Uncommitted& change, int context) {
  return repo.git.run(paired(
      change,
      {"-c", "core.quotePath=false", "-c", "diff.suppressBlankEmpty=false", "diff", "--no-color",
       "--no-ext-diff", "--no-textconv", "--binary", "--full-index", "--src-prefix=a/",
       "--dst-prefix=b/", "--submodule=short", "--histogram", "--indent-heuristic",
       "-U" + std::to_string(context), "--inter-hunk-context=0", "-O/dev/null"}));
}

Result<Uncommitted> read_change(const Repo& repo) {
  const std::u8string files = git_path(repo, "pickygit/files.index").u8string();
  const std::string index(files.begin(), files.end());
  Uncommitted change{};
  return copy_index(repo)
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
  const Result<std::string> raw =
      repo.git.run(paired(change, {"diff", "--raw", "-z", "--no-abbrev"}));
  if (!raw) {
    return std::unexpected(raw.error());
  }
  auto ids = raw_ids(*raw);
  std::vector<FileText> texts(files.size());
  std::vector<std::string> blobs{};
  std::vector<std::reference_wrapper<std::string>> wanted{};
  std::vector<std::string> paths{};
  const auto ask = [&](std::string_view mode, std::string_view id, std::string& text) {
    if (mode != "160000" && id.find_first_not_of('0') != std::string_view::npos) {
      blobs.push_back(std::string(id) + "\n");
      wanted.push_back(text);
    }
  };
  for (std::size_t at = 0; at < files.size(); ++at) {
    const auto [old_id, new_id] = ids[files[at].new_path];
    ask(files[at].new_mode, new_id, texts[at].new_text);
    if (!files[at].binary) {
      ask(files[at].old_mode, old_id, texts[at].old_text);
    }
    paths.push_back(files[at].new_path + '\0');
  }
  return repo.git.exchange({"cat-file", "--batch"}, blobs, Answer::object)
      .and_then([&](const std::vector<std::string>& answers) {
        for (std::size_t at = 0; at < answers.size(); ++at) {
          const std::size_t start = answers[at].find('\n') + 1;
          wanted[at].get() = answers[at].substr(start, answers[at].size() - start - 1);
        }
        return repo.git.exchange({"check-attr", "-z", "--stdin", "filter"}, paths,
                                 Answer::attribute);
      })
      .transform([&](const std::vector<std::string>& answers) {
        for (std::size_t at = 0; at < files.size(); ++at) {
          const std::size_t end = answers[at].size() - 1;
          const std::size_t start = answers[at].rfind('\0', end - 1) + 1;
          texts[at].filter = answers[at].substr(start, end - start);
          texts[at].new_bytes = texts[at].new_text.size();
          if (files[at].binary) {
            texts[at].new_text.clear();
          }
        }
        return texts;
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
  const Listed listed = listed_of(*sizes);
  std::vector<std::string> kept;
  for (const std::size_t at : sample_within(listed.sizes)) {
    kept.push_back(listed.ids[at]);
  }
  return repo.git.exchange({"cat-file", "--batch"}, kept, Answer::object)
      .transform([](std::vector<std::string> answers) {
        for (std::string& answer : answers) {
          const std::size_t start = answer.find('\n') + 1;
          answer = answer.substr(start, answer.size() - start - 1);
        }
        return answers;
      });
}
}
