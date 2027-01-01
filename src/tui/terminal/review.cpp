#include <cstddef>
#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/screen/terminal.hpp>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "core/base.hpp"
#include "terminal/terminal.hpp"
#include "terminal/waiting.hpp"
#include "tui/tui.hpp"
#include "view/view.hpp"
namespace pickygit {
namespace {
void follow(ftxui::App& app, Turn& now, const Respond& respond) {
  const auto ask = [&now, &respond] { now.state = respond(std::move(now.state), now.action); };
  const bool signs =
      std::holds_alternative<WriteCommits>(now.action) && std::get<WriteCommits>(now.action).signs;
  if (signs || std::holds_alternative<OpenFile>(now.action) ||
      std::holds_alternative<EditMessage>(now.action)) {
    app.WithRestoredIO(ask)();
  } else if (!std::holds_alternative<std::monostate>(now.action)) {
    ask();
  }
  if (std::holds_alternative<Quit>(now.action)) {
    app.Exit();
  }
}

void prepare(ftxui::App& app, Turn& now, const Respond& respond) {
  const ApplyPopup before = std::get<ApplyPopup>(now.state.popup);
  now.action = PrepareApply{};
  follow(app, now, respond);
  const bool ended = !at_work(now.state);
  const ApplyPopup after = ended ? ApplyPopup{} : std::get<ApplyPopup>(now.state.popup);
  if (ended || after.problems.empty() != before.problems.empty()) {
    tui_detail::drop_waiting_keys();
  }
  if (after != before) {
    app.PostEvent(ftxui::Event::Custom);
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
  const auto writes = [&now] { return std::holds_alternative<WriteCommits>(now.action); };
  ftxui::Loop loop(app.get(), ftxui::CatchEvent(screen, [&](const ftxui::Event& event) {
                     const std::string key = tui_detail::key_name(event);
                     if (!std::holds_alternative<Quit>(now.action) && !writes()) {
                       now = pressed(std::move(now.state), key);
                       if (!writes()) {
                         follow(*app, now, respond);
                       }
                     }
                     return true;
                   }));
  while (!loop.HasQuitted()) {
    if (writes()) {
      follow(*app, now, respond);
      tui_detail::drop_waiting_keys();
      app->PostEvent(ftxui::Event::Custom);
      loop.RunOnce();
      now.action = std::monostate{};
    } else if (at_work(now.state)) {
      prepare(*app, now, respond);
      loop.RunOnce();
    } else {
      loop.RunOnceBlocking();
    }
  }
  return static_cast<int>(Exit::ok);
}
}
