#pragma once
#include <ftxui/component/app.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <memory>
#include <string>

#include "frame/frame.hpp"
namespace pickygit::tui_detail {
std::string key_name(const ftxui::Event& event);
ftxui::Element painted(Canvas canvas);
void restore_when_the_program_ends(const std::shared_ptr<ftxui::App>& app);
}
