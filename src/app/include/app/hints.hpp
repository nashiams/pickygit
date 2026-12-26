#pragma once
#include <cstddef>
#include <map>
#include <string>
namespace pickygit {
using HintCounts = std::map<std::string, std::size_t>;
HintCounts read_hint_counts();
void write_hint_counts(const HintCounts& counts);
}
