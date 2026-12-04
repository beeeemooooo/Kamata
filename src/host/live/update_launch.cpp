#include "host/live/update_launch.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <utility>

#include "host/kamata_version.h"
#include "host/live/launch_dialogs.h"
#include "host/settings_file.h"
#include "host/update_check.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace kamata::host::live {

namespace {

// The page the Yes opens: fixed here, never a URL out of the answer.
constexpr wchar_t kDownloadPage[] = L"https://github.com/danisandoval/Kamata/releases/latest";

// The most the start waits for the answer after `start` (the request's own limit is three seconds; this is the join's margin).
constexpr std::chrono::milliseconds kJoinWait{3200};

Version runningVersion() { return {KAMATA_VERSION_MAJOR, KAMATA_VERSION_MINOR, KAMATA_VERSION_PATCH}; }

void openDownloadPage() {
#ifdef _WIN32
  ShellExecuteW(nullptr, L"open", kDownloadPage, nullptr, nullptr, SW_SHOWNORMAL);
#endif
}

}  // namespace

bool updateCheckWanted(const RaceOptions& options, const LaunchPolicy& policy, const PlayerSettings& settings) {
  if (!policy.showDialogs || !policy.playerFiles || options.headless || options.deterministic || (options.menus && options.shot)) return false;
  if (!settings.checkUpdates) return false;
#ifdef _WIN32
  return GetEnvironmentVariableA("KAMATA_NO_UPDATE_CHECK", nullptr, 0) <= 1;   // 0: not set, 1: set and empty (the size counts the end mark)
#else
  const char* off = std::getenv("KAMATA_NO_UPDATE_CHECK");
  return off == nullptr || *off == '\0';
#endif
}

UpdateCheck::~UpdateCheck() {
  if (thread_.joinable()) thread_.detach();
}

void UpdateCheck::start(const RaceOptions& options, const LaunchPolicy& policy, const PlayerSettings& settings) {
  if (!updateCheckWanted(options, policy, settings) || thread_.joinable()) return;
  std::promise<UpdateAnswer> promise;
  answer_ = promise.get_future();
  started_ = std::chrono::steady_clock::now();
  // Nothing of the check may end the start: a thread that cannot be made, or an exception in it, is one line in the log.
  try {
    thread_ = std::thread([promise = std::move(promise)]() mutable {
      UpdateAnswer answer;
      try {
        answer = fetchLatestRelease(KAMATA_VERSION_STRING);
      } catch (const std::exception& e) {
        answer.ok = false;
        answer.why = e.what();
      }
      promise.set_value(std::move(answer));
    });
  } catch (const std::exception& e) {
    std::printf("update check: not started (%s)\n", e.what());
    answer_ = {};
  }
}

void UpdateCheck::finish(const std::filesystem::path& iniFile, const std::string& alreadyNotified) {
  if (!thread_.joinable()) return;
  if (answer_.wait_until(started_ + kJoinWait) != std::future_status::ready) {
    std::printf("update check: no answer in time, going on\n");
    thread_.detach();   // the request ends on its own timeouts; nothing waits for it
    return;
  }
  thread_.join();
  const UpdateAnswer got = answer_.get();
  if (!got.ok) {
    std::printf("update check: no answer (%s)\n", got.why.c_str());
    return;
  }
  UpdateQuestion question;
  question.current = runningVersion();
  question.latestTag = extractTagName(got.body);
  question.notified = alreadyNotified;
  if (!question.latestTag) {
    std::printf("update check: the answer has no tag_name\n");
    return;
  }
  const std::optional<Version> offer = updateToOffer(question);
  std::printf("update check: latest release %s, this is %s%s\n", question.latestTag->c_str(), KAMATA_VERSION_STRING, offer ? " (newer)" : "");
  if (!offer) return;
  const std::string latest = versionText(*offer);
  const std::string text = "Kamata " + latest + " is out (this is " KAMATA_VERSION_STRING ").\n\nOpen the download page in your browser? The game starts either way, and you are not asked about " + latest +
                           " again.\n\nTo stop these checks, set check_updates = false in kamata.ini.";
  if (askLaunchNotice("Kamata: a new version is out", text)) openDownloadPage();
  if (const core::Status written = writeSetting(iniFile, "kamata", "update_notified", latest); !written.ok()) std::printf("update check: could not record %s in kamata.ini: %s\n", latest.c_str(), written.error.c_str());
}

}  // namespace kamata::host::live
