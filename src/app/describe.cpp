#include <string>
#include <string_view>
#include <utility>

#include "app/changeset.hpp"
#include "core/diff/diff.hpp"
#include "core/group/group.hpp"
#include "core/plan/plan.hpp"
#include "git/change.hpp"
namespace pickygit {
namespace {
constexpr std::string_view lfs_pointer = "version https://git-lfs.github.com/spec/v1\n";
constexpr auto largest_change = 1U << 20;

std::string existing(const std::string& listed) {
  return listed.find_first_not_of('0') == std::string::npos ? std::string() : listed;
}
}

ChangedFile describe(FileDiff diff, const FileText& text) {
  const auto& [old_mode, new_mode, old_id, new_id] = text.raw;
  diff.old_mode = existing(old_mode);
  diff.new_mode = existing(new_mode);
  diff.old_id = existing(old_id);
  diff.new_id = existing(new_id);
  const bool gone = plan_detail::deleted(diff);
  const std::string_view shown = gone ? text.old_text : text.new_text;
  const bool binary = text.binary || text.filter == "lfs" || shown.starts_with(lfs_pointer);
  const bool link = is_link(gone ? diff.old_mode : diff.new_mode);
  const bool large = lines_of(diff, '-').size() + lines_of(diff, '+').size() > largest_change;
  return ChangedFile{.diff = std::move(diff),
                     .binary = binary,
                     .link = link,
                     .whole = text.old_text.starts_with(lfs_pointer),
                     .large = large,
                     .new_bytes = text.new_bytes};
}
}
