#include <algorithm>
#include <fstream>
#include <ios>
#include <ranges>
#include <string_view>
#include <vector>

#include "core/diff/utf8.hpp"
#include "git/repo.hpp"
#include "output.hpp"
namespace pickygit {
namespace {
constexpr std::streamoff most_bytes = 65536;
constexpr std::size_t most_lines = 5;
constexpr std::size_t longest_line = 200;

std::string without_codes(std::string_view text) {
  std::string plain{};
  for (std::size_t at = 0; at < text.size(); ++at) {
    const char letter = text[at];
    if (letter == '\x1b') {
      at = std::min(text.find_first_not_of("[(0123456789:;?", at + 1), text.size());
    } else if (letter == '\r' || letter == '\n') {
      plain += '\n';
    } else if (letter == '\t') {
      plain += ' ';
    } else if (static_cast<unsigned char>(letter) >= ' ') {
      plain += letter;
    }
  }
  return plain;
}

std::string end_of(const std::string& log) {
  std::ifstream in(native(log), std::ios::binary | std::ios::ate);
  in.seekg(std::max<std::streamoff>(in.tellg() - most_bytes, 0));
  std::string text(static_cast<std::size_t>(most_bytes), '\0');
  in.read(text.data(), most_bytes);
  return text.substr(0, static_cast<std::size_t>(in.gcount()));
}

std::string_view cut(std::string_view line) {
  const auto inside = [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0U) == 0x80U; };
  const std::string_view start = line.substr(0, longest_line + 1);
  const auto last = std::ranges::find_last_if_not(start, inside);
  return start.size() > longest_line ? start.substr(0, start.size() - last.size()) : start;
}
}

std::vector<std::string> last_lines(int code, const std::string& log) {
  const std::string text = without_codes(end_of(log));
  std::vector<std::string> lines{};
  for (const auto part : std::views::split(text, '\n')) {
    const std::string_view line(part.begin(), part.end());
    if (line.find_first_not_of(' ') != std::string_view::npos) {
      lines.push_back(escape_non_utf8(cut(line)));
    }
  }
  if (lines.empty()) {
    lines.push_back(code == 0 ? "killed" : "exit " + std::to_string(code));
  }
  const std::size_t kept = std::min(most_lines, lines.size());
  lines.erase(lines.begin(), lines.end() - static_cast<std::ptrdiff_t>(kept));
  return lines;
}
}
