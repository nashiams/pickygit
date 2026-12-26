#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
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
#include "core/plan/plan.hpp"
#include "git/change.hpp"
#include "git/git.hpp"
#include "git/repo.hpp"
namespace pickygit {
namespace {
struct Listed {
  std::array<std::string_view, 4> raw{};
  bool binary{};
};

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

std::string_view inline_path(std::string_view header) {
  return header.starts_with(':') ? std::string_view()
                                 : header.substr(header.find('\t', header.find('\t') + 1) + 1);
}

void note(Listed& file, std::string_view header) {
  if (!header.starts_with(':')) {
    file.binary = header.starts_with('-');
    return;
  }
  for (auto&& [slot, field] : std::views::zip(file.raw, std::views::split(header.substr(1), ' '))) {
    slot = std::string_view(field.begin(), field.end());
  }
}

std::map<std::string_view, Listed> listed(std::string_view out) {
  std::map<std::string_view, Listed> files{};
  std::string_view header{};
  std::size_t paths = 0;
  for (const auto part : std::views::split(out, '\0')) {
    const std::string_view field(part.begin(), part.end());
    if (paths > 0) {
      paths -= 1;
      if (paths == 0) {
        note(files[field], header);
      }
    } else if (!inline_path(field).empty()) {
      note(files[inline_path(field)], field);
    } else if (!field.empty()) {
      header = field;
      paths =
          !field.starts_with(':') || field.substr(field.rfind(' ') + 1).starts_with('R') ? 2 : 1;
    }
  }
  return files;
}

std::vector<std::string> paired(const Uncommitted& change, std::vector<std::string> args) {
  args.insert(args.end(), {"--ignore-submodules=none", "-M", "-l1000", change.base, change.tree});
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
    texts[at].link = plan_detail::is_link(new_mode == "000000" ? old_mode : new_mode);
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

std::string_view header_of(std::string_view answer) { return answer.substr(0, answer.find('\n')); }
}

Result<Uncommitted> read_change(const Repo& repo) {
  const std::u8string files = git_path(repo, "pickygit/files.index").u8string();
  const Index index{.file = std::string(files.begin(), files.end()),
                    .log = std::string(files.begin(), files.end()) + ".log"};
  Uncommitted change{};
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
        return repo.git.run(paired(
            change, {"-c", "core.quotePath=false", "-c", "diff.suppressBlankEmpty=false", "diff",
                     "--no-color", "--no-ext-diff", "--no-textconv", "--full-index",
                     "--src-prefix=a/", "--dst-prefix=b/", "--submodule=short", "--histogram",
                     "--indent-heuristic", "-U3", "--inter-hunk-context=0", "-O/dev/null"}));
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
  const Asked asked = ask(files, listed(*out), texts);
  return repo.git.exchange({"cat-file", "--batch"}, asked.blobs, Answer::object)
      .and_then([&](const std::vector<std::string>& answers) {
        for (std::size_t at = 0; at < answers.size(); ++at) {
          const auto [file, side] = asked.texts[at];
          const std::size_t start = header_of(answers[at]).size() + 1;
          (side ? texts[file].new_text : texts[file].old_text) =
              answers[at].substr(start, answers[at].size() - start - 1);
        }
        return repo.git.exchange({"cat-file", "--batch-check"}, asked.sizes, Answer::line);
      })
      .and_then([&](const std::vector<std::string>& answers) -> Result<std::vector<std::string>> {
        for (std::size_t at = 0; at < answers.size(); ++at) {
          const std::string_view header = header_of(answers[at]);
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
        return texts;
      });
}
}
