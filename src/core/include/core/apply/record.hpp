#pragma once
#include <optional>
#include <string>
#include <string_view>
namespace pickygit {
struct Applied {
  std::string tip{};
  std::string index{};
  bool operator==(const Applied&) const = default;
};
std::string applied_line(const Applied& applied);
std::optional<Applied> last_applied(std::string_view log);
}
