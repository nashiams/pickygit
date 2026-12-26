#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "fixture.hpp"
namespace pickygit {
const std::string& corpus_folder(const std::vector<std::string>& given = {});
Folder real_change(std::string_view repo, std::size_t number);
std::vector<FileDiff> real_diff(std::string_view repo, std::size_t number,
                                const std::vector<std::string>& paths);
}
