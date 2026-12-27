#include <algorithm>
#include <cstddef>
#include <string>

#include "core/diff/diff.hpp"
#include "frame/frame.hpp"
#include "view/view.hpp"
namespace pickygit::tui_detail {
namespace {
void both(Canvas& canvas, Pen& old_pen, Pen& new_pen, const Item& old_item, const Item& new_item) {
  draw(canvas, old_pen, old_item);
  draw(canvas, new_pen, new_item);
  old_pen.row = std::max(old_pen.row, new_pen.row);
  new_pen.row = old_pen.row;
}
}

void side_by_side(Canvas& canvas, const Area& area, const FileDiff& file, bool focused) {
  const std::size_t half = area.width / 2;
  Pen old_pen{framed(canvas, {area.left, area.top, half, area.height}, "Old", {}, focused)};
  Pen new_pen{framed(canvas, {area.left + half, area.top, area.width - half, area.height}, "New",
                     {}, focused)};
  both(canvas, old_pen, new_pen, {" ", Look::plain, {{file.old_path, Look::strong}}},
       {" ", Look::plain, {{file.new_path, Look::strong}}});
  if (mode_changed(file)) {
    const std::string old_mode = "mode " + file.old_mode;
    const std::string new_mode = "mode " + file.new_mode;
    both(canvas, old_pen, new_pen, {" ", Look::plain, {{old_mode, Look::muted}}},
         {" ", Look::plain, {{new_mode, Look::muted}}});
  }
  if (file.binary) {
    const Item binary{" ", Look::plain, {{"binary file", Look::muted}}};
    both(canvas, old_pen, new_pen, binary, binary);
  }
  for (const Hunk& hunk : file.hunks) {
    const std::string top = header(hunk);
    const Item line{" ", Look::plain, {{top, Look::hunk}}};
    both(canvas, old_pen, new_pen, line, line);
    for (const Pair& pair : pairs(hunk)) {
      both(canvas, old_pen, new_pen, item(hunk, pair.old_line, pair.new_line),
           item(hunk, pair.new_line, pair.old_line));
    }
  }
}
}
