#include <cstddef>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/color.hpp>
#include <ftxui/screen/screen.hpp>
#include <memory>
#include <utility>

#include "terminal/terminal.hpp"
namespace pickygit::tui_detail {
namespace {
ftxui::Color colour_of(Look look) {
  switch (look) {
    case Look::plain:
    case Look::strong:
    case Look::chosen:
      return ftxui::Color::Default;
    case Look::muted:
      return ftxui::Color::GrayDark;
    case Look::hunk:
      return ftxui::Color::Cyan;
    case Look::added:
    case Look::good:
    case Look::new_word:
      return ftxui::Color::Green;
    case Look::removed:
    case Look::bad:
    case Look::old_word:
      return ftxui::Color::Red;
    case Look::warn:
      return ftxui::Color::Yellow;
  }
  return ftxui::Color::Default;
}

class Painted : public ftxui::Node {
 public:
  explicit Painted(Canvas canvas) : canvas_(std::move(canvas)) {}
  void Render(ftxui::Screen& screen) override {
    for (std::size_t at = 0; at < canvas_.cells.size(); ++at) {
      const Look look = canvas_.cells[at].look;
      ftxui::Cell& cell = screen.CellAt(static_cast<int>(at % canvas_.size.width),
                                        static_cast<int>(at / canvas_.size.width));
      cell.character = canvas_.cells[at].text;
      cell.foreground_color = colour_of(look);
      cell.bold = look == Look::strong;
      cell.inverted = look == Look::chosen || look == Look::old_word || look == Look::new_word;
    }
  }

 private:
  Canvas canvas_;
};
}

ftxui::Element painted(Canvas canvas) { return std::make_shared<Painted>(std::move(canvas)); }
}
