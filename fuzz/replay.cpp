#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

int main(int argc, char* argv[]) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  const auto paths = args | std::views::drop(1);
  for (const std::string_view path : paths) {
    std::error_code error{};
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    std::ifstream file(std::string(path), std::ios::binary);
    std::vector<char> chars(error ? 0 : size);
    if (error || !file.read(chars.data(), std::ssize(chars))) {
      std::cerr << "replay: cannot read " << path << '\n';
      return 1;
    }
    const std::vector<std::uint8_t> bytes(chars.begin(), chars.end());
    static_cast<void>(LLVMFuzzerTestOneInput(bytes.data(), bytes.size()));
  }
  return 0;
}
