#include <cstddef>
#include <string>
#include <vector>

#include "core/diff/diff.hpp"
#include "frame/frame.hpp"
#include "view/view.hpp"
namespace pickygit::tui_detail {
namespace {
void hunk_lines(Canvas& canvas, Pen& pen, const Hunk& hunk) {
  std::vector<Pair> changed{};
  const auto flush = [&] {
    for (const Pair& pair : changed) {
      draw(canvas, pen, item(hunk, pair.old_line, pair.new_line));
    }
    for (const Pair& pair : changed) {
      draw(canvas, pen, item(hunk, pair.new_line, pair.old_line));
    }
    changed.clear();
  };
  for (const Pair& pair : pairs(hunk)) {
    if (pair.old_line != pair.new_line) {
      changed.push_back(pair);
      continue;
    }
    flush();
    draw(canvas, pen, item(hunk, pair.old_line, pair.new_line));
  }
  flush();
}
}

void draw(Canvas& canvas, Pen& pen, const Item& shown) {
  if (pen.row == pen.area.height || shown.sign.empty()) {
    return;
  }
  put(canvas, pen.area.left, pen.area.top + pen.row, {{std::string(shown.sign), shown.look}});
  for (const Line& line : wrapped(shown.spans, pen.area.width - 1, pen.area.height - pen.row)) {
    put(canvas, pen.area.left + 1, pen.area.top + pen.row, line);
    ++pen.row;
  }
}

void unified(Canvas& canvas, const Area& area, const FileDiff& file, bool focused) {
  Pen pen{framed(canvas, area, "Patch", {}, focused)};
  const std::string path =
      file.old_path == file.new_path ? file.new_path : file.old_path + " → " + file.new_path;
  draw(canvas, pen, {" ", Look::plain, {{path, Look::strong}}});
  if (mode_changed(file)) {
    const std::string modes = "mode " + file.old_mode + " → " + file.new_mode;
    draw(canvas, pen, {" ", Look::plain, {{modes, Look::muted}}});
  }
  if (file.binary) {
    draw(canvas, pen, {" ", Look::plain, {{"binary file", Look::muted}}});
  }
  for (const Hunk& hunk : file.hunks) {
    const std::string top = header(hunk);
    draw(canvas, pen, {" ", Look::plain, {{top, Look::hunk}}});
    hunk_lines(canvas, pen, hunk);
  }
}
}
