#include <array>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "core/base.hpp"
#include "core/diff/diff.hpp"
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
  std::error_code error;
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
  std::map<std::string_view, std::array<std::string_view, 2>> ids;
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

std::string content(std::string_view answer) {
  const std::size_t header = answer.find('\n');
  return std::string(answer.substr(header + 1, answer.size() - header - 2));
}
}

Result<Uncommitted> read_change(const Repo& repo) {
  const std::string index = repo.git_dir + "/pickygit/files.index";
  Uncommitted change;
  return copy_index(repo)
      .and_then([&] { return repo.git.run({"add", "-A"}, {}, index); })
      .and_then([&](const std::string&) { return repo.git.run({"write-tree"}, {}, index); })
      .and_then([&](const std::string& tree) {
        change.tree = line(tree);
        return repo.git.run({"rev-parse", "--verify", "HEAD"}).or_else([&](const Error&) {
          return repo.git.run({"hash-object", "-t", "tree", "--stdin"});
        });
      })
      .and_then([&](const std::string& base) {
        change.base = line(base);
        return repo.git.run({"-c",
                             "core.quotePath=false",
                             "-c",
                             "diff.suppressBlankEmpty=false",
                             "diff",
                             "--no-color",
                             "--no-ext-diff",
                             "--no-textconv",
                             "--binary",
                             "--full-index",
                             "--src-prefix=a/",
                             "--dst-prefix=b/",
                             "--submodule=short",
                             "--ignore-submodules=none",
                             "--histogram",
                             "--indent-heuristic",
                             "-U3",
                             "--inter-hunk-context=0",
                             "-M",
                             "-l1000",
                             "-O/dev/null",
                             change.base,
                             change.tree});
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
      repo.git.run({"diff", "--raw", "-z", "--no-abbrev", "--ignore-submodules=none", "-M",
                    "-l1000", change.base, change.tree});
  if (!raw) {
    return std::unexpected(raw.error());
  }
  const auto ids = raw_ids(*raw);
  std::vector<std::string> blobs;
  std::vector<std::string> paths;
  for (const FileDiff& file : files) {
    const auto found = ids.find(file.new_path);
    const std::array<std::string_view, 2> pair =
        found == ids.end() ? std::array<std::string_view, 2>{} : found->second;
    blobs.push_back(std::string(file.new_mode == "160000" ? std::string_view() : pair[1]) + "\n");
    if (!file.binary) {
      blobs.push_back(std::string(file.old_mode == "160000" ? std::string_view() : pair[0]) + "\n");
    }
    paths.push_back(file.new_path + '\0');
  }
  std::vector<FileText> texts(files.size());
  return repo.git.exchange({"cat-file", "--batch"}, blobs, Answer::object)
      .and_then([&](const std::vector<std::string>& answers) {
        auto answer = answers.begin();
        for (std::size_t at = 0; at < files.size(); ++at) {
          texts[at].new_text = content(*answer++);
          texts[at].new_bytes = texts[at].new_text.size();
          if (files[at].binary) {
            texts[at].new_text.clear();
          } else {
            texts[at].old_text = content(*answer++);
          }
        }
        return repo.git.exchange({"check-attr", "-z", "--stdin", "filter"}, paths,
                                 Answer::attribute);
      })
      .transform([&](const std::vector<std::string>& answers) {
        for (std::size_t at = 0; at < files.size(); ++at) {
          const std::size_t end = answers[at].size() - 1;
          const std::size_t start = answers[at].rfind('\0', end - 1) + 1;
          texts[at].filter = answers[at].substr(start, end - start);
        }
        return texts;
      });
}
}
