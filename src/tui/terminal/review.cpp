#include <cstddef>
#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/terminal.hpp>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "core/base.hpp"
#include "terminal/terminal.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit {
namespace {
void follow(ftxui::App& app, Turn& now, const Respond& respond) {
  const auto ask = [&now, &respond] { now.state = respond(std::move(now.state), now.action); };
  if (std::holds_alternative<OpenFile>(now.action) ||
      std::holds_alternative<EditMessage>(now.action)) {
    app.WithRestoredIO(ask)();
  } else if (!std::holds_alternative<std::monostate>(now.action)) {
    ask();
  }
  if (std::holds_alternative<Quit>(now.action)) {
    app.Exit();
  }
}
}

int review(State state, const Respond& respond) {
  const auto app = std::make_shared<ftxui::App>(ftxui::App::FullscreenAlternateScreen());
  tui_detail::restore_when_the_program_ends(app);
  app->TrackMouse(false);
  app->ForceHandleCtrlC(false);
  Turn now{.state = std::move(state)};
  const ftxui::Component screen = ftxui::Renderer([&now] {
    const ftxui::Dimensions size = ftxui::Terminal::Size();
    return tui_detail::painted(
        tui_detail::drawn(now.state, {.width = static_cast<std::size_t>(size.dimx),
                                      .height = static_cast<std::size_t>(size.dimy)}));
  });
  app->Loop(ftxui::CatchEvent(screen, [&app, &now, &respond](const ftxui::Event& event) {
    const std::string key = tui_detail::key_name(event);
    if (!std::holds_alternative<Quit>(now.action)) {
      now = pressed(std::move(now.state), key);
      follow(*app, now, respond);
    }
    return true;
  }));
  return static_cast<int>(Exit::ok);
}
}
