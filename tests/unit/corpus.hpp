#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/title/history.hpp"
#include "fixture.hpp"
namespace pickygit {
const std::string& corpus_folder(const std::vector<std::string>& given = {});
std::vector<std::string> change_row(std::string_view repo, std::size_t number);
Folder real_change(std::string_view repo, std::size_t number);
History real_history(std::string_view repo, const std::string& folder);
}
