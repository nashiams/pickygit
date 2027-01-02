#pragma once
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/edit/edit.hpp"
#include "core/note/facts.hpp"
#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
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
  std::vector<std::uint32_t> files{};
};
struct FileRow {
  std::string name{};
  std::size_t depth{};
  bool folder{};
  char change{};
  std::vector<std::uint32_t> commits{};
  bool unplaced{};
  bool left_out{};
  std::uint32_t file{};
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
  std::string key{};
};
struct Prompt {
  std::string title{};
  std::string text{};
  std::string key{};
};
enum class ApplyStage { titles, trees, builds, ready };
struct ApplyProblem {
  std::string what{};
  std::vector<std::string> lines{};
  bool operator==(const ApplyProblem&) const = default;
};
struct ApplyPopup {
  ApplyStage stage{};
  std::size_t done{};
  std::size_t all{};
  std::string command{};
  bool signs{};
  std::vector<ApplyProblem> problems{};
  std::vector<std::string> warnings{};
  std::optional<std::size_t> row{};
  bool operator==(const ApplyPopup&) const = default;
};
using Popup = std::variant<std::monostate, Menu, Prompt, ApplyPopup>;
struct Mark {
  std::uint32_t slot{};
  std::uint32_t line{};
  auto operator<=>(const Mark&) const = default;
};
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
  std::size_t warnings{};
  std::vector<FileRow> tree{};
  std::vector<LogRow> log{};
  Panel focus{Panel::plan};
  std::array<std::size_t, 5> at{};
  Popup popup{};
  Plan planned{};
  std::vector<Slot> slots{};
  Links links{};
  std::vector<std::string> drafts{};
  std::vector<bool> unplaced{};
  std::vector<std::vector<Spot>> filled{};
  Panel from{Panel::plan};
  std::size_t hunk{};
  std::vector<Mark> selected{};
  bool by_line{};
  bool leaving{};
  bool flipped{};
  bool loose{};
  std::size_t context{3};
  std::string text{};
  std::size_t filter{};
  std::vector<std::uint32_t> listed{};
  std::string search{};
  std::map<std::string, std::size_t> uses{};
};
struct Quit {};
struct OpenFile {
  std::string path{};
  std::uint64_t line{};
};
struct EditMessage {
  std::uint32_t commit{};
};
struct ReadText {
  std::size_t file{};
};
struct PrepareApply {};
struct CancelApply {};
struct WriteCommits {
  bool signs{};
};
using Action = std::variant<std::monostate, Quit, Step, OpenFile, EditMessage, ReadText,
                            PrepareApply, CancelApply, WriteCommits>;
struct Turn {
  State state{};
  Action action{};
};
State opened(std::span<const ChangedFile> files, const Links& links, const Plan& planned,
             const Style& style);
Turn pressed(State state, std::string_view key);
bool at_work(const State& state);
std::string written_words(std::size_t commits, std::string_view backup);
State reopened(State shown, std::span<const ChangedFile> files, const Links& links,
               std::span<const Slot> slots, const Plan& planned, const Style& style);
using Respond = std::function<State(State, const Action&)>;
int review(State state, const Respond& respond);
Menu key_list(Panel focus);
std::string render(const State& state, Size size);
std::string looks(const State& state, Size size);
}
