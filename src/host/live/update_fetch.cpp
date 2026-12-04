#include "host/live/update_fetch.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace kamata::host::live {

#ifdef _WIN32

namespace {

// A WinHTTP handle closed when it goes out of scope (the same shape as the DLSS add-on's, which this file does not share: the two have nothing else in common).
struct Handle {
  HINTERNET h = nullptr;
  Handle() = default;
  explicit Handle(HINTERNET v) : h(v) {}
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  ~Handle() {
    if (h) WinHttpCloseHandle(h);
  }
};

std::wstring widen(const std::string& text) {
  std::wstring out;
  for (const char c : text) out.push_back(static_cast<unsigned char>(c));   // ASCII only: the version text
  return out;
}

}  // namespace

UpdateAnswer fetchLatestRelease(const std::string& userAgentVersion) {
  UpdateAnswer answer;
  const auto start = std::chrono::steady_clock::now();
  const auto fail = [&answer](std::string why) {
    answer.ok = false;
    answer.body.clear();
    answer.why = std::move(why) + " (" + std::to_string(GetLastError()) + ")";
    return answer;
  };
  Handle session(WinHttpOpen((L"Kamata/" + widen(userAgentVersion)).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));   // the agent string is the User-Agent header
  if (!session.h) return fail("WinHTTP did not start");
  const int step = static_cast<int>(kUpdateStepTimeout.count());
  WinHttpSetTimeouts(session.h, step, step, step, step);
  DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
  if (!WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols)) {
    protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;   // a Windows without TLS 1.3 in WinHTTP
    WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols);
  }
  Handle connection(WinHttpConnect(session.h, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
  if (!connection.h) return fail("could not connect to api.github.com");
  Handle request(WinHttpOpenRequest(connection.h, L"GET", L"/repos/danisandoval/Kamata/releases/latest", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
  if (!request.h) return fail("could not open the request");
  DWORD disable = WINHTTP_DISABLE_REDIRECTS;
  WinHttpSetOption(request.h, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof disable);
  static const wchar_t kHeaders[] = L"Accept: application/vnd.github+json\r\n";
  if (!WinHttpSendRequest(request.h, kHeaders, static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.h, nullptr)) return fail("no answer from api.github.com");
  DWORD status = 0, size = sizeof status;
  if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) return fail("no status from api.github.com");
  if (status != 200) {
    answer.why = "api.github.com answered HTTP " + std::to_string(status);
    return answer;
  }
  char buffer[8192];
  for (;;) {
    if (std::chrono::steady_clock::now() - start > kUpdateTotalTimeout) {   // no system error to name here
      answer.body.clear();
      answer.why = "the answer took too long";
      return answer;
    }
    DWORD got = 0;
    if (!WinHttpReadData(request.h, buffer, sizeof buffer, &got)) return fail("the answer stopped");
    if (got == 0) break;
    if (answer.body.size() + got > kUpdateBodyCap) {
      answer.body.clear();
      answer.why = "the answer is longer than " + std::to_string(kUpdateBodyCap) + " bytes";
      return answer;
    }
    answer.body.append(buffer, got);
  }
  answer.ok = true;
  return answer;
}

#else

UpdateAnswer fetchLatestRelease(const std::string&) {
  UpdateAnswer answer;
  answer.why = "no update check on this system";
  return answer;
}

#endif

}  // namespace kamata::host::live
