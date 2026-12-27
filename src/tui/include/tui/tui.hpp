#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/note/facts.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
namespace pickygit {
enum class View { normal, half, full };
enum class Panel { status, files, plan, commits, patch };
struct Size {
  std::size_t width{};
  std::size_t height{};
};
struct PlanRow {
  std::string title{};
  bool draft{};
  std::uint64_t lines{};
  Facts facts{};
  std::string problem{};
  std::string note{};
  std::vector<std::string> comments{};
  bool reviewed{};
};
struct FileRow {
  std::string name{};
  std::size_t depth{};
  bool folder{};
  char change{};
  std::vector<std::uint32_t> commits{};
  bool unplaced{};
  bool left_out{};
  bool operator==(const FileRow&) const = default;
};
struct LogRow {
  std::string id{};
  std::string subject{};
};
struct Choice {
  std::string key{};
  std::string label{};
};
struct Menu {
  std::string title{};
  std::vector<Choice> choices{};
  std::size_t at{};
};
struct Prompt {
  std::string title{};
  std::string text{};
};
using Popup = std::variant<std::monostate, Menu, Prompt>;
struct State {
  std::vector<FileDiff> files{};
  std::size_t open{};
  View view{};
  std::string message{};
  std::string repo{};
  std::string branch{};
  std::vector<PlanRow> plan{};
  std::size_t reviewed{};
  std::size_t changing{};
  std::size_t problems{};
  std::vector<FileRow> tree{};
  std::vector<LogRow> log{};
  Panel focus{Panel::plan};
  std::array<std::size_t, 5> at{};
  Popup popup{};
};
State opened(std::span<const ChangedFile> files, const Plan& planned, const Style& style);
Menu key_list(Panel focus);
std::string render(const State& state, Size size);
std::string looks(const State& state, Size size);
}
