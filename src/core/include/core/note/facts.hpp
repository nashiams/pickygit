#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/order/order.hpp"
#include "core/plan/pieces.hpp"
#include "core/plan/plan.hpp"
#include "core/plan/problems.hpp"
namespace pickygit {
enum class ReadingLevel : std::uint8_t { skim, read, closely };
struct Facts {
  std::vector<std::string> lines{};
  std::string size{};
  bool flag{};
  ReadingLevel reading{};
  std::vector<std::uint32_t> needs{};
  bool operator==(const Facts&) const = default;
};
std::string many(std::uint64_t count, std::string_view noun);
std::vector<Facts> facts(std::span<const ChangedFile> files,
                         std::span<const std::vector<Holding>> held, const Links& links,
                         std::span<const OutOfOrder> warnings);
}
