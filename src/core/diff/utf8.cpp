#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/diff/utf8.hpp"

namespace pickygit {
namespace {
struct Lead {
  unsigned char last;
  std::size_t size;
  unsigned char low;
  unsigned char high;
};

constexpr std::array leads{
    Lead{.last = 0xDF, .size = 2, .low = 0x80, .high = 0xBF},
    Lead{.last = 0xE0, .size = 3, .low = 0xA0, .high = 0xBF},
    Lead{.last = 0xEC, .size = 3, .low = 0x80, .high = 0xBF},
    Lead{.last = 0xED, .size = 3, .low = 0x80, .high = 0x9F},
    Lead{.last = 0xEF, .size = 3, .low = 0x80, .high = 0xBF},
    Lead{.last = 0xF0, .size = 4, .low = 0x90, .high = 0xBF},
    Lead{.last = 0xF3, .size = 4, .low = 0x80, .high = 0xBF},
    Lead{.last = 0xF4, .size = 4, .low = 0x80, .high = 0x8F},
};

bool continues(std::string_view text, const Lead& lead) {
  if (text.size() < lead.size) {
    return false;
  }
  const auto second = static_cast<unsigned char>(text[1]);
  if (second < lead.low || second > lead.high) {
    return false;
  }
  return std::ranges::all_of(text.substr(2, lead.size - 2), [](char next) {
    const auto byte = static_cast<unsigned char>(next);
    return byte >= 0x80 && byte <= 0xBF;
  });
}

std::size_t valid_size(std::string_view text) {
  const auto first = static_cast<unsigned char>(text.front());
  if (first < 0x80) {
    return 1;
  }
  for (const Lead& lead : leads) {
    if (first <= lead.last) {
      return (first >= 0xC2 && continues(text, lead)) ? lead.size : 0;
    }
  }
  return 0;
}
}

std::string escape_non_utf8(std::string_view text) {
  constexpr std::string_view hex = "0123456789ABCDEF";
  std::string shown;
  std::string_view rest = text;
  std::size_t inside = 0;
  for (const char letter : text) {
    if (inside == 0) {
      inside = valid_size(rest);
    }
    rest.remove_prefix(1);
    if (inside == 0) {
      const std::size_t byte = static_cast<unsigned char>(letter);
      shown += "\\x";
      shown += hex[byte / 16];
      shown += hex[byte % 16];
    } else {
      shown += letter;
      --inside;
    }
  }
  return shown;
}

std::optional<std::string> first_non_utf8(std::span<const std::string> paths) {
  for (const std::string& path : paths) {
    std::string shown = escape_non_utf8(path);
    if (shown != path) {
      return shown;
    }
  }
  return std::nullopt;
}
}
