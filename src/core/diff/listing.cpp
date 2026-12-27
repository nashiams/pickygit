#include <cstddef>
#include <map>
#include <ranges>
#include <string_view>

#include "core/diff/diff.hpp"
namespace pickygit {
namespace {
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
}

std::map<std::string_view, Listed> listed_of(std::string_view out) {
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
}
