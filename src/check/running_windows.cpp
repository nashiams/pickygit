#include <windows.h>

#include <array>
#include <cstdlib>
#include <ranges>
#include <utility>

#include "running.hpp"
namespace pickygit {
namespace {
using Handle =
    std::unique_ptr<void, decltype([](auto handle) { static_cast<void>(CloseHandle(handle)); })>;

struct Listed {
  DWORD assigned{};
  DWORD listed{};
  std::array<ULONG_PTR, 1'000> ids{};
};

std::error_code last_error() { return {static_cast<int>(GetLastError()), std::system_category()}; }
}

struct Running {
  Handle job{};
  Handle process{};
  ~Running() {
    Listed all{};
    static_cast<void>(QueryInformationJobObject(job.get(), JobObjectBasicProcessIdList, &all,
                                                sizeof(all), nullptr));
    std::vector<Handle> left{};
    for (const ULONG_PTR id : all.ids | std::views::take(all.listed)) {
      left.emplace_back(OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(id)));
    }
    static_cast<void>(TerminateJobObject(job.get(), EXIT_FAILURE));
    for (const Handle& one : left) {
      static_cast<void>(WaitForSingleObject(one.get(), 5'000));
    }
  }
};

check_detail::Launched check_detail::launch(const std::vector<std::string>& args,
                                            reproc::options& options) {
  Handle job(CreateJobObjectW(nullptr, nullptr));
  if (!job) {
    return std::unexpected(last_error());
  }
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits,
                               sizeof(limits))) {
    return std::unexpected(last_error());
  }
  options.redirect.in.type = reproc::redirect::discard;
  options.redirect.err.type = reproc::redirect::stdout_;
  options.stop.first.action = reproc::stop::wait;
  reproc::process started{};
  const std::error_code error = started.start(args, options);
  if (error) {
    return std::unexpected(error);
  }
  Handle process(OpenProcess(PROCESS_ALL_ACCESS, FALSE, static_cast<DWORD>(started.pid().first)));
  const bool joined = process && AssignProcessToJobObject(job.get(), process.get());
  const std::error_code refused = last_error();
  if (!joined && !started.kill()) {
    return std::unexpected(refused);
  }
  return std::make_shared<Running>(std::move(job), std::move(process));
}

std::optional<int> Program::wait(std::chrono::milliseconds longest) const {
  const DWORD waited =
      WaitForSingleObject(running->process.get(), static_cast<DWORD>(longest.count()));
  DWORD code = STILL_ACTIVE;
  static_cast<void>(GetExitCodeProcess(running->process.get(), &code));
  return waited == WAIT_TIMEOUT ? std::nullopt : std::optional<int>(static_cast<int>(code));
}
}
