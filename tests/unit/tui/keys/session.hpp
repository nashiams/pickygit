#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "changes.hpp"
#include "core/edit/edit.hpp"
#include "core/order/order.hpp"
#include "core/plan/plan.hpp"
#include "core/title/title.hpp"
#include "tui/tui.hpp"

namespace pickygit {
constexpr std::size_t files_panel = 1;
constexpr std::size_t plan_panel = 2;
constexpr std::size_t patch_panel = 4;

struct KeySession {
  std::vector<ChangedFile> files{};
  Links links{};
  Style style{};
  EditHistory history{};
  State state{};
  Action action{};
  std::string text{};
};
KeySession session_of(const std::vector<ChangedFile>& files, const Plan& planned,
                      const Style& style = {});
KeySession linked_session(const std::vector<Change>& changes, const Plan& planned);
KeySession four();
void press(KeySession& session, const std::vector<std::string>& keys);
void type(KeySession& session, std::string_view text);
void choose(KeySession& session, std::string_view label);
std::string bar(const KeySession& session);
std::vector<std::string> laid_out(const KeySession& session);
std::vector<std::string> patch_of(const KeySession& session);
}
