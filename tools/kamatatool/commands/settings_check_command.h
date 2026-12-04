#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// `settings-check <disc> [--fonts-out table.md] [--out page.png] [--size WxH] [--expect-hash H] [--adapter name] [--no-debug]` (settings menu piece S0, docs/status/settings/s0.md): reads the menus' art from the
// disc, prints which of the settings menu's characters each font and the information line's glyph sheet draw (and writes the table as markdown to --fonts-out), and, with --out, draws a mock settings page of our own
// labels (src/ui/pc_settings) through the menus' layer builder and picture path on the GPU, writes it as a PNG and prints its pixel hash; --expect-hash fails (exit 1) when the hash differs. Exit 0, 1 a difference, 2 usage or file error.
int runSettingsCheck(std::span<const std::string_view> args);

}  // namespace kamata::tool
