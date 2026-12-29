#include <cstdio>
#include <cstdlib>
#include <ftxui/component/app.hpp>
#include <memory>

#include "core/base.hpp"
#include "terminal/terminal.hpp"
namespace pickygit::tui_detail {
namespace {
struct Restore {
  std::weak_ptr<ftxui::App> open{};
  ~Restore() {
    if (const std::shared_ptr<ftxui::App> app = open.lock()) {
      app->WithRestoredIO([] {
        static_cast<void>(std::fflush(stderr));
        std::_Exit(static_cast<int>(Exit::bug));
      })();
    }
  }
};
}

void restore_when_the_program_ends(const std::shared_ptr<ftxui::App>& app) {
  static const Restore restore{.open = app};
  const int held_back = std::setvbuf(stderr, nullptr, _IOFBF, BUFSIZ);
  PICKYGIT_ASSERT(held_back == 0);
}
}
