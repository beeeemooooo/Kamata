#include "commands/settings_check_command.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/menu/menu_art.h"
#include "assets/menu/menu_info_tables.h"
#include "command.h"
#include "commands/settings_font_check.h"
#include "commands/settings_mock_page.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "menu_support.h"
#include "render/frame/menu_recorder.h"
#include "render/menu/menu_layer.h"
#include "rhi/error.h"
#include "ui/pc_settings/draw.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool settings-check <disc> [--fonts-out table.md] [--out page.png] [--size WxH] [--expect-hash H] [--adapter name] [--no-debug]\n";

struct CheckArgs {
  ShotOptions shot;
  std::string fontsOut, expectHash;
  bool draw = false;
};

bool parseArgs(std::span<const std::string_view> args, CheckArgs& parsed) {
  std::vector<std::string> rewritten;   // the shot options' own flags; the field is not used
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--fonts-out" && i + 1 < args.size()) {
      parsed.fontsOut = std::string(args[++i]);
    } else if (args[i] == "--expect-hash" && i + 1 < args.size()) {
      parsed.expectHash = std::string(args[++i]);
    } else {
      if (args[i] == "--out") parsed.draw = true;
      rewritten.emplace_back(args[i]);
    }
  }
  rewritten.emplace_back("--field");
  rewritten.emplace_back("0");
  std::vector<std::string_view> views(rewritten.begin(), rewritten.end());
  parsed.shot.width = 1280;
  parsed.shot.height = 720;
  if (!parseShotOptions(views, parsed.shot)) {
    std::fputs(kUsage, stderr);
    return false;
  }
  return true;
}

// The entries the options page has loaded when it draws (the menus' common loads, then its own nine: `0x24C838`, `ui/menu/screens/options_menu`): the pictures of a sprite several files write are the newest's.
std::vector<std::uint32_t> optionsPageEntries() {
  std::vector<std::uint32_t> loaded = {515, 760, 761, 525, 757, 758, 759};
  for (std::uint32_t entry = 799; entry < 808; ++entry) loaded.push_back(entry);
  return loaded;
}

}  // namespace

int runSettingsCheck(std::span<const std::string_view> args) {
  CheckArgs parsed;
  if (!parseArgs(args, parsed)) return kExitError;
  const ShotOptions& options = parsed.shot;
  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  auto exe = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!exe.ok()) { std::fprintf(stderr, "kamatatool: %s\n", exe.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(exe.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }
  const auto art = assets::buildMenuArt(*game.value, image.value);
  if (!art.ok()) { std::fprintf(stderr, "kamatatool: the menu art: %s\n", art.error.c_str()); return kExitError; }

  ui::pc_settings::InfoFont info;
  std::string error;
  if (!readInfoFont(image.value, info, error)) { std::fprintf(stderr, "kamatatool: %s\n", error.c_str()); return kExitError; }
  render::menu::MenuLayerArt layerArt = render_menu_test::layerArtFromMenuArt(art.value, optionsPageEntries());

  const std::vector<FontCheckRow> rows = checkFonts(art.value, layerArt, info);
  const std::string table = fontCheckMarkdown(rows);
  std::printf("%zu fonts with a picture (and the information line's glyph sheet as the last row if present):\n%s", rows.size(), table.c_str());
  if (!parsed.fontsOut.empty()) {
    std::ofstream file(parsed.fontsOut, std::ios::binary);
    file << table;
    if (!file) { std::fprintf(stderr, "kamatatool: cannot write %s\n", parsed.fontsOut.c_str()); return kExitError; }
  }
  if (!parsed.draw) return kExitOk;

  view::MenuCallFrame frame;
  ui::pc_settings::Canvas canvas(frame);
  const auto hintSprites = assets::readHintSprites(image.value);   // row 0: the menus' own strip
  if (!hintSprites.ok()) { std::fprintf(stderr, "kamatatool: %s\n", hintSprites.error.c_str()); return kExitError; }
  const MockPageArt pageArt{info, layerArt, hintSprites.value, art.value.colours.words};
  drawMockSettingsPage(canvas, pageArt);
  const float width = render::menu::menuLayerWidth(options.width, options.height);
  const render::menu::MenuLayerResult built = render::menu::buildMenuLayer(frame, layerArt, render_menu_test::textLookup(image.value), width);
  std::printf("page: %zu calls, %zu quads, %zu triangles on a layer %g wide; left out: %zu text runs without text, %zu sprites without a picture, %zu characters without a glyph\n", frame.calls.size(), built.layer.quads.size(),
              built.layer.triangles.size(), width, built.stats.unresolvedText, built.stats.spritesWithoutPicture, built.stats.glyphsOutOfRange);
  for (const auto& [primitive, n] : built.stats.notDrawn) std::printf("page: primitive %u not drawn x %zu\n", static_cast<unsigned>(primitive), n);
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    const auto gpu = rhi::Device::create(rhi::builtBackend(), device);
    render::MenuRecorder recorder(*gpu, art.value.sheets, 1);
    const auto output = gpu->createTexture(shotOutputDesc(options, "settings-check output"));
    const auto fence = recorder.draw(built.layer, true, *output, rhi::UseCopySrc);
    if (!fence.ok()) { std::fprintf(stderr, "kamatatool: %s\n", fence.error.c_str()); return kExitError; }
    gpu->flush();
    const auto pixels = writeShot(*gpu, *output, options);
    if (!pixels.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str()); return kExitError; }
    const std::string hash = core::toHex16(pixels.value);
    std::printf("%s on %s: %ux%u, pixel hash %s\n", options.out.c_str(), gpu->adapterName().c_str(), options.width, options.height, hash.c_str());
    if (!parsed.expectHash.empty() && parsed.expectHash != hash) {
      std::fprintf(stderr, "kamatatool: the pixel hash is %s, expected %s\n", hash.c_str(), parsed.expectHash.c_str());
      return kExitDiffers;
    }
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool
