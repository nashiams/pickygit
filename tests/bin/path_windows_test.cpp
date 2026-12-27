#include <doctest/doctest.h>
#include <windows.h>

#include <string>

#include "corpus.hpp"
#include "fixture.hpp"
#include "programs.hpp"

namespace pickygit {
TEST_CASE("a PATH entry that is not valid utf-16 changes nothing in the plan pickygit prints") {
  const Folder plain = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Folder odd = real_change("cobra", "db3ddb5cf4..c8289c1030");
  const Ran planned = run_program({programs().pickygit}, plain.path());
  const Variables kept({{"PATH", environment("PATH")}});
  std::wstring path{};
  path.resize(GetEnvironmentVariableW(L"PATH", path.data(), 0));
  path.resize(GetEnvironmentVariableW(L"PATH", path.data(), static_cast<DWORD>(path.size())));
  CHECK(SetEnvironmentVariableW(L"PATH", (L"C:\\nope\xD800x;" + path).c_str()) != 0);
  CHECK(planned.status == 0);
  CHECK(run_program({programs().pickygit}, odd.path()) == planned);
}
}
