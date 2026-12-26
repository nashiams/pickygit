#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "fixture.hpp"
namespace pickygit {
const std::string& corpus_folder(const std::vector<std::string>& given = {});
Folder real_repo(std::string_view repo, const std::string& revision,
                 std::string_view autocrlf = "false");
Folder real_change(std::string_view repo, std::size_t number, std::string_view autocrlf = "false");
Folder real_tip(std::string_view repo, std::size_t number);
Folder real_conflict();
}
