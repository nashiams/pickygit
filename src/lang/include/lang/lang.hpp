#pragma once
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/imports/imports.hpp"

struct TSLanguage;

namespace pickygit {
namespace lang_detail {
struct Reader;
}
struct Row {
  Modules modules{};
  std::vector<std::string_view> extensions{};
  std::vector<TestName> tests{};
  const TSLanguage& grammar;
  std::string_view query{};
  bool defused{};
  std::string_view raw{};
};
struct Code {
  Modules modules{};
  std::vector<std::string> imports{};
  bool operator==(const Code&) const = default;
};
class Languages {
 public:
  explicit Languages(std::span<const Row> rows);
  Languages(const Languages&) = delete;
  Languages& operator=(const Languages&) = delete;
  ~Languages();

  std::optional<Language> language_of(std::string_view path) const;
  std::optional<Code> code_of(std::string_view path, std::string_view text) const;
  std::optional<std::vector<Import>> imports_of(std::string_view path, std::string_view text) const;

 private:
  std::vector<lang_detail::Reader> readers_;
};
std::span<const Row> language_rows();
const Languages& languages();
std::optional<Code> code_of(std::string_view path, std::string_view text);
}
