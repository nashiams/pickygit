#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "fixture.hpp"
namespace pickygit {
const std::string& corpus_folder(const std::vector<std::string>& given = {});
Folder real_change(std::string_view repo, std::string_view range);
}
