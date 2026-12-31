#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

#include "core/apply/record.hpp"

namespace pickygit {
std::string applied_line(const Applied& applied) {
  const nlohmann::ordered_json line = {
      {"who", "user"}, {"edit", "apply"}, {"tip", applied.tip}, {"index", applied.index}};
  return line.dump() + "\n";
}

std::optional<Applied> last_applied(std::string_view log) {
  if (!log.ends_with('\n')) {
    return std::nullopt;
  }
  log.remove_suffix(1);
  const std::string_view last = log.substr(log.rfind('\n') + 1);
  const nlohmann::json line = nlohmann::json::parse(last, nullptr, false);
  const auto tip = line.find("tip");
  const auto index = line.find("index");
  if (tip == line.end() || index == line.end() || !tip->is_string() || !index->is_string()) {
    return std::nullopt;
  }
  return Applied{.tip = tip->get<std::string>(), .index = index->get<std::string>()};
}
}
