// The launch's update check with no network (docs/status/update-check.md): a release number read, a tag found in GitHub's answer, two numbers compared, and the decision whether to ask the player.
#include <optional>
#include <string>

#include "check.h"
#include "host/update_check.h"

int g_failures = 0;

namespace {

using namespace kamata::host;

void parsing() {
  CHECK(parseVersion("1.2.3") == std::optional<Version>(Version{1, 2, 3}));
  CHECK(parseVersion("v1.2.3") == std::optional<Version>(Version{1, 2, 3}));
  CHECK(parseVersion("V10.0.25") == std::optional<Version>(Version{10, 0, 25}));
  CHECK(!parseVersion(""));
  CHECK(!parseVersion("v"));
  CHECK(!parseVersion("1.2"));
  CHECK(!parseVersion("1.2.3.4"));
  CHECK(!parseVersion("1.2.3-rc1"));   // a pre-release is never offered
  CHECK(!parseVersion("v1.2.3+build5"));
  CHECK(!parseVersion("1..3"));
  CHECK(!parseVersion("1.2.x"));
  CHECK(!parseVersion("-1.2.3"));
  CHECK(!parseVersion(" 1.2.3"));
  CHECK(!parseVersion("1.2.3 "));
  CHECK(!parseVersion("1.2.99999999999"));   // too long for a part
  CHECK(versionText(Version{1, 10, 0}) == "1.10.0");
}

void tags() {
  CHECK(extractTagName(R"({"tag_name":"v1.2.0"})") == std::optional<std::string>("v1.2.0"));
  CHECK(extractTagName("  {\n  \"url\": \"https://x\",\n  \"tag_name\" :  \"1.2.0\" ,\n  \"name\": \"Kamata\"\n}") == std::optional<std::string>("1.2.0"));
  CHECK(!extractTagName(R"({"name":"Kamata"})"));   // no tag_name
  CHECK(!extractTagName(R"({"tag_name":null})"));
  CHECK(!extractTagName(R"({"tag_name":12})"));
  const std::string slash(1, '\\');   // the escapes are built from it: a backslash and a letter written in the source are read by some compilers inside a raw string
  CHECK(!extractTagName("{\"tag_name\":\"v1." + slash + "u0032.0\"}"));   // an escape in the value: refused
  CHECK(!extractTagName(R"({"tag_name":"v1.2.0)"));          // never ends
  CHECK(!extractTagName("[\"tag_name\"]"));                   // not an object
  CHECK(!extractTagName(""));
  // Escaped content elsewhere does not confuse the scan: a quote and braces inside strings, and a tag_name in a value, in a nested object and in an array are not the key.
  const std::string quoted = "{\"body\":\"a " + slash + "\"tag_name" + slash + "\": " + slash + "\"v9.9.9" + slash + "\" } {\",\"tag_name\":\"v1.3.0\"}";   // an escaped quote inside a string value
  CHECK(extractTagName(quoted) == std::optional<std::string>("v1.3.0"));
  CHECK(extractTagName(R"({"note":"tag_name","tag_name":"v2.0.0"})") == std::optional<std::string>("v2.0.0"));
  CHECK(!extractTagName(R"({"author":{"tag_name":"v9.9.9"},"assets":[{"tag_name":"v8.8.8"}]})"));
  CHECK(extractTagName(R"({"assets":[{"tag_name":"v8.8.8"}],"tag_name":"v1.0.1"})") == std::optional<std::string>("v1.0.1"));
  CHECK(!extractTagName("{\"tag" + slash + "u005fname\":\"v1.0.1\"}"));   // a key with an escape is not the key
}

void comparing() {
  const Version base{1, 0, 0};
  CHECK(isNewer({1, 0, 1}, base) && isNewer({1, 1, 0}, base) && isNewer({2, 0, 0}, base));
  CHECK(!isNewer({1, 0, 0}, base));   // equal
  CHECK(!isNewer({0, 9, 9}, base) && !isNewer({1, 0, 0}, {1, 0, 1}));
  CHECK(isNewer({1, 10, 0}, {1, 9, 0}) && !isNewer({1, 9, 0}, {1, 10, 0}));   // numbers, not text
  CHECK(isNewer({2, 0, 0}, {1, 99, 99}));
}

void deciding() {
  UpdateQuestion q;
  q.current = {1, 0, 0};
  q.latestTag = "v1.1.0";
  CHECK(updateToOffer(q) == std::optional<Version>(Version{1, 1, 0}));
  q.enabled = false;
  CHECK(!updateToOffer(q));   // switched off
  q.enabled = true;
  q.notified = "1.1.0";
  CHECK(!updateToOffer(q));   // asked about this one already
  q.notified = "1.0.5";
  CHECK(updateToOffer(q) == std::optional<Version>(Version{1, 1, 0}));   // asked about an older one only
  q.notified = "1.2.0";
  CHECK(!updateToOffer(q));   // asked about a later one (the release was withdrawn)
  q.notified = "soon";
  CHECK(updateToOffer(q));    // a note that does not read is no note
  q.notified.clear();
  q.latestTag = std::nullopt;
  CHECK(!updateToOffer(q));   // offline: no answer
  q.latestTag = "v1.0.0";
  CHECK(!updateToOffer(q));   // the same release
  q.latestTag = "v0.9.0";
  CHECK(!updateToOffer(q));   // an older one
  q.latestTag = "v1.1.0-rc1";
  CHECK(!updateToOffer(q));   // a pre-release
  q.latestTag = "nightly";
  CHECK(!updateToOffer(q));
}

}  // namespace

int main() {
  parsing();
  tags();
  comparing();
  deciding();
  std::printf(g_failures == 0 ? "host_update_check: ok\n" : "host_update_check: FAILED\n");
  return g_failures == 0 ? 0 : 1;
}
