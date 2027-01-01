#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>

#include "running.hpp"
std::vector<int> pickygit::check_detail::processes() {
  const std::regex ended_with_all_threads("\\) Z( \\S+){16} 1 ");
  std::error_code none;
  std::vector<int> found{};
  for (const auto& entry : std::filesystem::directory_iterator("/proc", none)) {
    std::string about{};
    std::getline(std::ifstream(entry.path() / "stat"), about, '\0');
    if (!std::regex_search(about, ended_with_all_threads)) {
      found.push_back(std::atoi(entry.path().filename().c_str()));
    }
  }
  return found;
}
