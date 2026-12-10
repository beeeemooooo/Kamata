#include <string_view>

#include "host/live/console.h"

namespace kamata::host::live {

// Both platforms' (console.cpp is Windows', console_mac.cpp the Mac's): where the last run's log is kept.
std::string previousLogPath(const std::string& logPath) {
  constexpr std::string_view kLog = ".log";
  if (logPath.size() >= kLog.size() && logPath.compare(logPath.size() - kLog.size(), kLog.size(), kLog) == 0) return logPath.substr(0, logPath.size() - kLog.size()) + ".prev.log";
  return logPath + ".prev";
}

}  // namespace kamata::host::live
