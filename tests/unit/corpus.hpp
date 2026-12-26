#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/diff/diff.hpp"
#include "core/title/title.hpp"
#include "fixture.hpp"
namespace pickygit {
const std::string& corpus_folder(const std::vector<std::string>& given = {});
Folder real_repo(std::string_view repo, const std::string& revision,
                 std::string_view autocrlf = "false");
Folder real_change(std::string_view repo, std::string_view range,
                   std::string_view autocrlf = "false");
Folder real_tip(std::string_view repo, std::string_view range);
Folder real_conflict();
std::vector<FileDiff> real_diff(std::string_view repo, std::string_view range,
                                const std::vector<std::string>& paths);
std::vector<FileDiff> real_commit(std::string_view repo, std::string_view commit,
                                  const std::vector<std::string>& paths);
History real_history(std::string_view repo, std::string_view range, const std::string& folder);
}
