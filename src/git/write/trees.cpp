#include <sstream>
#include <string_view>
#include <utility>

#include "git/write/trees.hpp"
namespace pickygit {
namespace {
std::string in_quotes(std::string_view path) {
  std::string text = "\"";
  for (const char letter : path) {
    if (letter == '"' || letter == '\\' || letter == '\n') {
      text += '\\';
    }
    text += letter == '\n' ? 'n' : letter;
  }
  return text + '"';
}

std::string stream_of(const std::optional<std::string>& base, std::span<const TreeStep> steps) {
  std::string from = base ? "from " + *base + "\n" : "";
  std::string stream{};
  for (const TreeStep& step : steps) {
    stream += "commit refs/pickygit/trees\nmark :1\ncommitter pickygit <pickygit> now\ndata 0\n";
    stream += std::exchange(from, {});
    for (const std::string& path : step.removed) {
      stream += "D " + in_quotes(path) + "\n";
    }
    for (const Entry& entry : step.entries) {
      const bool built = entry.id.empty();
      stream +=
          "M " + entry.mode + " " + (built ? "inline" : entry.id) + " " + in_quotes(entry.path);
      stream += built ? "\ndata " + std::to_string(entry.text.size()) + '\n' + entry.text : "";
      stream += "\n";
    }
    stream += "ls \"\"\nget-mark :1\n";
  }
  return stream + "reset refs/pickygit/trees\n\ndone\n";
}
}

Result<std::vector<Draft>> write_trees(const Repo& repo, const std::optional<std::string>& base,
                                       std::span<const TreeStep> steps) {
  return repo.git
      .run({"-c", "core.ignorecase=false", "fast-import", "--done", "--date-format=now"},
           stream_of(base, steps), logged(repo))
      .transform([&](const std::string& out) {
        std::istringstream words(out);
        std::vector<Draft> drafts(steps.size());
        for (Draft& draft : drafts) {
          std::string skipped{};
          words >> skipped >> skipped >> draft.tree >> draft.commit;
        }
        return drafts;
      });
}
}
