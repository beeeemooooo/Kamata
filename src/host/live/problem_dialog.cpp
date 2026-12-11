#include "host/live/problem_dialog.h"

#include <cstdio>

#include "host/live/launch_dialogs.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#endif

namespace kamata::host::live {

std::string systemMemoryText() {
#ifdef _WIN32
  MEMORYSTATUSEX status{};
  status.dwLength = sizeof status;
  if (!GlobalMemoryStatusEx(&status)) return {};
  const auto mib = [](unsigned long long bytes) { return std::to_string(bytes >> 20) + " MiB"; };
  return mib(status.ullAvailPhys) + " of " + mib(status.ullTotalPhys) + " of the memory is free, " + mib(status.ullAvailPageFile) + " of " + mib(status.ullTotalPageFile) + " of the commit limit.";
#elif defined(__APPLE__)
  std::uint64_t total = 0;
  std::size_t size = sizeof total;
  vm_statistics64_data_t vm{};
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  vm_size_t page = 0;
  if (sysctlbyname("hw.memsize", &total, &size, nullptr, 0) != 0 || host_page_size(mach_host_self(), &page) != KERN_SUCCESS ||
      host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) != KERN_SUCCESS) {
    return {};
  }
  const auto mib = [](std::uint64_t bytes) { return std::to_string(bytes >> 20) + " MiB"; };
  const std::uint64_t available = (static_cast<std::uint64_t>(vm.free_count) + vm.inactive_count + vm.purgeable_count) * page;   // what the system can give without paging
  return mib(available) + " of " + mib(total) + " of the memory is free.";
#else
  return {};
#endif
}

FailureEnd concludeFailure(const std::optional<FailureReport>& report, bool showDialogs, const std::string& logPath) {
  if (!report || !showDialogs) return FailureEnd::NotTold;
  const std::optional<FailureDialog> dialog = failureDialog(*report, logPath, systemMemoryText());
  if (!dialog) return FailureEnd::NotTold;
  if (dialog->offersRestart) return askLaunchQuestion(dialog->title, dialog->body) ? FailureEnd::Restart : FailureEnd::Told;
  showLaunchMessage(dialog->title, dialog->body, true);
  return FailureEnd::Told;
}

void DialogProblemSink::tell(const std::string& what, const std::string& detail) {
  ++told_;
  const std::string memory = systemMemoryText();
  std::fprintf(stderr, "kamata: %s %s %s\n", what.c_str(), detail.c_str(), memory.c_str());
  if (!showDialogs_) return;
  showLaunchMessage("Kamata: out of memory", what + "\n\n" + detail + "\n" + (memory.empty() ? "" : memory + "\n") + "\nThe game goes back to its menus. Closing other programs, or lower settings in kamata.ini, may help.", true);
}

}  // namespace kamata::host::live
