// The restart's command line (K10 H1): each argument is quoted so that CommandLineToArgvW reads the same arguments back, whatever it holds (a space, a quote, a trailing backslash, nothing).
#include <string>
#include <vector>

#include "check.h"
#include "host/live/relaunch.h"

int g_failures = 0;

int main() {
  using kamata::host::live::relaunchCommandLine;
  CHECK(relaunchCommandLine("C:\\k\\kamata.exe", {}) == "C:\\k\\kamata.exe");
  CHECK(relaunchCommandLine("C:\\Program Files\\k\\kamata.exe", {"--race", "a b"}) == "\"C:\\Program Files\\k\\kamata.exe\" --race \"a b\"");
  CHECK(relaunchCommandLine("k.exe", {""}) == "k.exe \"\"");                                  // an empty argument stays one
  CHECK(relaunchCommandLine("k.exe", {"say \"hi\""}) == "k.exe \"say \\\"hi\\\"\"");          // a quote is escaped
  CHECK(relaunchCommandLine("k.exe", {"C:\\dir with space\\"}) == "k.exe \"C:\\dir with space\\\\\"");   // a trailing backslash is doubled before the closing quote
  CHECK(relaunchCommandLine("k.exe", {"a\\\"b"}) == "k.exe \"a\\\\\\\"b\"");                  // backslashes before a quote are doubled, the quote escaped
  CHECK(relaunchCommandLine("k.exe", {"C:\\plain\\path"}) == "k.exe C:\\plain\\path");        // no space: not quoted, backslashes kept
  return g_failures == 0 ? 0 : 1;
}
