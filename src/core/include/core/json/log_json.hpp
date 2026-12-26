#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/edit/edit.hpp"
#include "core/plan/plan.hpp"
namespace pickygit {
struct Log {
  History history{};
  std::size_t good{};
};
std::string log_line(std::span<const ChangedFile> files, std::uint64_t version, const Step& step);
std::optional<Log> read_log(std::string_view text, std::span<const ChangedFile> files);
std::optional<std::array<std::string, 2>> log_start(std::string_view text);
}
