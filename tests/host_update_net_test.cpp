// The real request of the update check (docs/status/update-check.md), by hand: with KAMATA_UPDATE_NET_TEST=1 it asks GitHub for the latest release and prints the tag it reads and whether it is newer than
// this program. Without the variable it exits 77 (skipped), so no test run ever touches the network.
#define _CRT_SECURE_NO_WARNINGS   // std::getenv
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

#include "host/kamata_version.h"
#include "host/live/update_fetch.h"
#include "host/update_check.h"

int main() {
  const char* on = std::getenv("KAMATA_UPDATE_NET_TEST");
  if (on == nullptr || std::string(on) != "1") {
    std::printf("host_update_net: skipped (set KAMATA_UPDATE_NET_TEST=1 to ask GitHub)\n");
    return 77;
  }
  const kamata::host::live::UpdateAnswer answer = kamata::host::live::fetchLatestRelease(KAMATA_VERSION_STRING);
  if (!answer.ok) {
    std::printf("host_update_net: no answer: %s\n", answer.why.c_str());
    return 1;
  }
  const std::optional<std::string> tag = kamata::host::extractTagName(answer.body);
  std::printf("host_update_net: %zu bytes, tag_name = %s\n", answer.body.size(), tag ? tag->c_str() : "(none)");
  if (!tag) return 1;
  const auto latest = kamata::host::parseVersion(*tag);
  std::printf("host_update_net: parsed %s, this is %s, newer: %s\n", latest ? kamata::host::versionText(*latest).c_str() : "(not a release number)", KAMATA_VERSION_STRING,
              latest && kamata::host::isNewer(*latest, {KAMATA_VERSION_MAJOR, KAMATA_VERSION_MINOR, KAMATA_VERSION_PATCH}) ? "yes" : "no");
  return latest ? 0 : 1;
}
