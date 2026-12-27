#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <nlohmann/json.hpp>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/diff/utf8.hpp"
#include "fixture.hpp"
#include "screens.hpp"
#include "tui/tui.hpp"

namespace pickygit {
namespace {
constexpr std::array sizes{Size{124, 36}, Size{80, 24}, Size{160, 45}};

std::string shown(const State& state, Size size) {
  const std::string text = render(state, size);
  CHECK(escape_non_utf8(text) == text);
  const nlohmann::ordered_json json{{"text", rows_of(text)},
                                    {"looks", rows_of(looks(state, size))}};
  return json.dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace) + "\n";
}

std::size_t cells_of(std::string_view text) {
  return static_cast<std::size_t>(std::ranges::count_if(
      text, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0U) != 0x80U; }));
}
}

std::vector<std::string> rows_of(std::string_view text) {
  std::vector<std::string> rows{};
  for (const auto row : std::views::split(text, '\n')) {
    rows.emplace_back(row.begin(), row.end());
  }
  rows.pop_back();
  return rows;
}

std::vector<std::string> left_side(const State& state, Size size) {
  std::vector<std::string> out{};
  for (const std::string& row : rows_of(render(state, size))) {
    out.push_back(row.substr(0, row.find("│", 1) + std::string_view("│").size()));
  }
  return out;
}

std::string boxed(std::string_view left, std::string_view right, std::size_t inside) {
  return "│" + std::string(left) + std::string(inside - cells_of(left) - cells_of(right), ' ') +
         std::string(right) + "│";
}

bool approved(std::string_view screen, const State& state) {
  bool same = true;
  for (const Size size : sizes) {
    const std::string name =
        std::format("tests/approved/tui/{}/{}x{}", screen, size.width, size.height);
    const std::string received = shown(state, size);
    const std::string kept = file_text(name + ".approved.json");
    CHECK_MESSAGE(kept == received, name);
    if (kept != received) {
      write_file(name + ".received.json", received);
      same = false;
    }
  }
  return same;
}

FileDiff made_up(const std::string& path, const std::vector<std::string>& lines) {
  Hunk hunk{};
  hunk.old_start = 1;
  hunk.new_start = 1;
  hunk.lines = lines;
  for (const std::string& line : lines) {
    hunk.old_count += line.starts_with(' ') || line.starts_with('-') ? 1U : 0U;
    hunk.new_count += line.starts_with(' ') || line.starts_with('+') ? 1U : 0U;
  }
  FileDiff file{};
  file.old_path = path;
  file.new_path = path;
  file.hunks.push_back(hunk);
  return file;
}

std::string utf8(std::uint32_t code) {
  const auto byte = [](std::uint32_t bits) { return static_cast<char>(bits); };
  if (code < 0x80U) {
    return {byte(code)};
  }
  if (code < 0x800U) {
    return {byte(0xC0U | (code >> 6U)), byte(0x80U | (code & 0x3FU))};
  }
  if (code < 0x10000U) {
    return {byte(0xE0U | (code >> 12U)), byte(0x80U | ((code >> 6U) & 0x3FU)),
            byte(0x80U | (code & 0x3FU))};
  }
  return {byte(0xF0U | (code >> 18U)), byte(0x80U | ((code >> 12U) & 0x3FU)),
          byte(0x80U | ((code >> 6U) & 0x3FU)), byte(0x80U | (code & 0x3FU))};
}
}
