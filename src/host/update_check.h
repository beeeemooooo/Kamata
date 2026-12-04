#pragma once
// The launch's check for a newer release (ours, docs/status/update-check.md): the decisions of it with no network, no window and no file, so that a test can run them all. Where the answer comes from is
// host/live/update_fetch.h; what is asked and written is host/live/update_launch.h.
#include <optional>
#include <string>
#include <string_view>

namespace kamata::host {

// A release number as the program and the release tags write it: major.minor.patch.
struct Version {
  unsigned major = 0, minor = 0, patch = 0;
  friend bool operator==(const Version&, const Version&) = default;
};

// "1.2.0" or "v1.2.0" (a capital V too); nothing else. A pre-release ("1.2.0-rc1"), a build suffix, a missing or extra part, a sign or a space is refused (nullopt), so that such a tag is never offered.
std::optional<Version> parseVersion(std::string_view text);

// "1.2.0": the text a version is shown and recorded as (`update_notified`).
std::string versionText(const Version& version);

// True when `latest` is a later release than `current` (numbers compared part by part: 1.10.0 is later than 1.9.0).
bool isNewer(const Version& latest, const Version& current);

// The `tag_name` of the top-level object of GitHub's "latest release" answer, or nullopt when the text is not an object with that key as a plain string. The scan reads strings with their escapes
// and counts the nesting, so a "tag_name" inside the release's author or assets is not taken; a value that holds an escape is refused (a real tag has none).
std::optional<std::string> extractTagName(std::string_view json);

// What the launch knows when it decides.
struct UpdateQuestion {
  bool enabled = true;                  // kamata.ini's `check_updates` (and no KAMATA_NO_UPDATE_CHECK)
  Version current;                      // the running program
  std::optional<std::string> latestTag; // the answer's tag_name; nullopt when there was no answer (offline, a timeout, an error)
  std::string notified;                 // kamata.ini's `update_notified`: the version the player was already asked about, or empty
};

// The release to tell the player about, or nullopt: the check is on, there was an answer, its tag is a release number later than the running program's, and the player was not asked about it (or a later
// one) before.
std::optional<Version> updateToOffer(const UpdateQuestion& question);

}  // namespace kamata::host
