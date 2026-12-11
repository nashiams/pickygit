#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"
namespace pickygit {
struct Code {
  Language language{};
  std::vector<std::string> imports{};
  bool operator==(const Code&) const = default;
};
std::optional<Code> code_of(std::string_view path, std::string_view text);
}
