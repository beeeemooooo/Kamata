#pragma once
// The one request of the launch's update check (docs/status/update-check.md): GitHub's "latest release" answer for this project, over HTTPS. Windows only (WinHTTP); elsewhere it never answers. No window and
// no file: the test that asks for the real answer (KAMATA_UPDATE_NET_TEST=1) links this alone.
#include <chrono>
#include <string>

namespace kamata::host::live {

struct UpdateAnswer {
  bool ok = false;      // HTTP 200 and a body within the cap
  std::string body;     // the answer's text (JSON), at most kUpdateBodyCap bytes
  std::string why;      // when not ok: one line for the log
};

inline constexpr std::size_t kUpdateBodyCap = 256 * 1024;                 // a longer answer is not read: it is no release record
inline constexpr std::chrono::milliseconds kUpdateStepTimeout{2500};      // each of WinHTTP's resolve, connect, send and receive waits
inline constexpr std::chrono::milliseconds kUpdateTotalTimeout{3000};     // the reading of the answer, checked between reads
// These do not bound the request as a whole (each WinHTTP step has its own wait): the start waits for the answer at most 3.2 s (host/live/update_launch.cpp) and the thread may outlive that.

// GET https://api.github.com/repos/danisandoval/Kamata/releases/latest with `User-Agent: Kamata/<userAgentVersion>` and `Accept: application/vnd.github+json`. Redirects are not followed (a host that is
// not GitHub's API is never reached), the proxy is the system's, and every failure comes back as ok = false with its reason.
UpdateAnswer fetchLatestRelease(const std::string& userAgentVersion);

}  // namespace kamata::host::live
