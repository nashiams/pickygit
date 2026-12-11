#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <random>
#include <string>
#include <string_view>

#include "fixture.hpp"

namespace pickygit {
std::string through_file(std::string_view text) {
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("pickygit-" + std::to_string(std::random_device{}()) + ".json");
  {
    std::ofstream out(path);
    out << text;
  }
  std::string bytes;
  {
    std::ifstream in(path, std::ios::binary);
    bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  static_cast<void>(std::filesystem::remove(path));
  return bytes;
}
}
