#pragma once
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/plan/plan.hpp"
namespace pickygit {
std::vector<std::string> name_words(std::string_view name);
std::set<std::string> test_marks(std::span<const std::string> paths);
bool names_test(std::string_view path, const std::set<std::string>& marks);
std::vector<std::string> name_without(std::string_view path, const std::set<std::string>& marks);
std::vector<ChangedFile> with_tests(std::vector<ChangedFile> files,
                                    std::span<const std::string> paths);
}
