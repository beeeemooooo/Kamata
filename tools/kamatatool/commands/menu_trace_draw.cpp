#include "commands/menu_trace_draw.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/menu/menu_art.h"
#include "assets/menu/menu_lattice_art.h"
#include "assets/menu/menu_mode_picture.h"
#include "assets/menu/menu_letters.h"
#include "assets/menu/menu_text.h"
#include "command.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "menu_support.h"
#include "render/frame/menu_recorder.h"
#include "render/menu/menu_layer.h"
#include "rhi/error.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool menu-draw <disc> --trace <menu.kmtr> --tick N --out <file.png> [--size WxH] [--mode-picture item,frame[,swap]] [--adapter name] [--no-debug]\n";

struct TraceDrawArgs {
  ShotOptions options;
  std::string tracePath, modePicture;
  float dumpBox[4] = {0, 0, 0, 0};
  bool dump = false;
};

// False (with the usage printed) for anything the options do not accept.
bool parseTraceDrawArgs(std::span<const std::string_view> args, TraceDrawArgs& parsed) {
  std::vector<std::string> rewritten;   // the shot options' own flags: the tick is the "field"
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--trace" && i + 1 < args.size()) {
      parsed.tracePath = std::string(args[++i]);
    } else if (args[i] == "--dump" && i + 4 < args.size()) {   // lists the pieces that touch the box: --dump x0 y0 x1 y1
      for (float& v : parsed.dumpBox) v = std::strtof(std::string(args[++i]).c_str(), nullptr);
      parsed.dump = true;
    } else if (args[i] == "--mode-picture" && i + 1 < args.size()) {
      parsed.modePicture = std::string(args[++i]);
    } else if (args[i] == "--tick" && i + 1 < args.size()) {
      rewritten.push_back("--field");
      rewritten.emplace_back(args[++i]);
    } else {
      rewritten.emplace_back(args[i]);
    }
  }
  std::vector<std::string_view> views(rewritten.begin(), rewritten.end());
  if (parsed.tracePath.empty() || !parseShotOptions(views, parsed.options)) {
    std::fputs(kUsage, stderr);
    return false;
  }
  return true;
}

// Opens the trace and reads the one tick's calls. False (with the reason printed) when the trace or the tick is not there.
bool openTraceTick(const std::string& path, std::uint32_t tick, menutest::MenuTrace& trace, std::vector<view::MenuCallFrame>& frames) {
  std::string error;
  if (!trace.open(path, error)) { std::fprintf(stderr, "kamatatool: %s\n", error.c_str()); return false; }
  if (!render_menu_test::framesOfTrace(trace, tick, tick, frames, error)) { std::fprintf(stderr, "kamatatool: %s\n", error.c_str()); return false; }
  if (frames.size() != 1) { std::fprintf(stderr, "kamatatool: the trace holds no tick %u (it holds %u to %u)\n", tick, trace.firstTick(), trace.lastTick()); return false; }
  return true;
}

// What the layer's art is added to: the disc, the trace's tick, the menu art and the sheets that come after the art's own.
struct LayerContext {
  assets::GameFiles& game;
  const assets::ExecutableImage& image;
  const menutest::MenuTrace& trace;
  std::uint32_t tick;
  const assets::MenuArt& art;
  render::menu::MenuLayerArt& layerArt;
  std::vector<assets::RgbaSheet>& extraSheets;
};

// The dot lattice: its words are the trace's blocks (version 4), its oval and constants the disc's. `haveLattice` is false when the trace holds no lattice words.
bool addLattice(const LayerContext& cx, render_menu_test::LatticeInputs& latticeInputs, bool& haveLattice) {
  std::string error;
  const auto latticeArt = assets::readLatticeArt(cx.game, cx.image);
  if (!latticeArt.ok()) { std::fprintf(stderr, "kamatatool: the lattice: %s\n", latticeArt.error.c_str()); return false; }
  haveLattice = render_menu_test::latticeWordsOfTrace(cx.trace, cx.tick, latticeInputs.words, error);
  if (haveLattice) {
    cx.layerArt.lattice.ovalWidth = latticeArt.value.oval.width;
    cx.layerArt.lattice.ovalHeight = latticeArt.value.oval.height;
    cx.layerArt.lattice.constants.textureStep = latticeArt.value.textureStep;
    cx.layerArt.lattice.texture = render::TextureId{static_cast<std::uint32_t>(render::kFirstHudTexture) + static_cast<std::uint32_t>(cx.art.sheets.size())};
    cx.extraSheets.push_back({latticeArt.value.oval.width, latticeArt.value.oval.height, latticeArt.value.oval.rgba});
  }
  return true;
}

// The mode band: the oracle's trace holds no picture request (`0x274428` is not logged), so `--mode-picture item,frame[,swap]` gives the one the screen at this tick shows; the picture is decoded from the disc.
bool addModePicture(const LayerContext& cx, const std::string& modePicture, view::MenuCallFrame& callFrame) {
  unsigned item = 0, frame = 0, swap = 0;
  const char* at = modePicture.c_str();
  char* end = nullptr;
  item = static_cast<unsigned>(std::strtoul(at, &end, 10));
  if (*end != ',') { std::fputs(kUsage, stderr); return false; }
  frame = static_cast<unsigned>(std::strtoul(end + 1, &end, 10));
  if (*end == ',') swap = static_cast<unsigned>(std::strtoul(end + 1, &end, 10));
  const auto pack = assets::readModePicturePack(cx.game);
  if (!pack.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pack.error.c_str()); return false; }
  const auto picture = assets::decodeModePicture(pack.value, item, frame);
  if (!picture.ok()) { std::fprintf(stderr, "kamatatool: %s\n", picture.error.c_str()); return false; }
  const render::TextureId id{static_cast<std::uint32_t>(render::kFirstHudTexture) + static_cast<std::uint32_t>(cx.art.sheets.size() + cx.extraSheets.size())};
  cx.extraSheets.push_back(assets::modePictureSheet(picture.value, swap != 0));
  render::menu::MenuLayerArt& layerArt = cx.layerArt;
  layerArt.modePictures.items = assets::kModePictureItems;
  layerArt.modePictures.frames = assets::kModePictureFrames;
  (swap != 0 ? layerArt.modePictures.swapped : layerArt.modePictures.textures).assign(std::size_t{assets::kModePictureItems} * assets::kModePictureFrames, render::kNoTexture);
  (swap != 0 ? layerArt.modePictures.swapped : layerArt.modePictures.textures)[std::size_t{item} * assets::kModePictureFrames + frame] = id;
  view::MenuSceneRequest request;
  request.kind = 0x20;
  request.words[0] = item;
  request.words[1] = frame;
  callFrame.scenes.push_back(request);
  if (swap != 0) {
    view::MenuSceneRequest swizzle;
    swizzle.kind = 0x21;
    callFrame.scenes.push_back(swizzle);
  }
  return true;
}

// `--dump`: the pieces whose box touches the dump box.
void dumpPieces(const render::menu::MenuLayerResult& built, const view::MenuCallFrame& frame, const float (&dumpBox)[4]) {
  for (const render::menu::MenuPiece& p : built.pieces) {
    if (p.x1 > dumpBox[0] && p.x0 < dumpBox[2] && p.y1 > dumpBox[1] && p.y0 < dumpBox[3]) {
      const view::MenuCall& call = frame.calls[p.call];
      if (p.quadCount > 0) {
        const render::Quad2d& q = built.layer.quads[p.firstQuad];
        std::printf("  quad %g %g %g %g texture %x colour %g %g %g %g blend %u\n", q.x, q.y, q.width, q.height, static_cast<unsigned>(q.texture), q.colour.red, q.colour.green, q.colour.blue, q.colour.alpha, static_cast<unsigned>(q.blend));
      }
      std::printf("piece call %u primitive %u ints %x %x %x %x %x %x depth %x box %g %g %g %g quads %zu\n", p.call, static_cast<unsigned>(call.primitive), call.ints[0], call.ints[1], call.ints[2], call.ints[3], call.ints[4], call.ints[5], p.depth, p.x0, p.y0, p.x1, p.y1, p.quadCount);
    }
  }
}

// `--dump` with a lattice: the first cells and the oval.
void dumpLattice(const render::menu::MenuLayerResult& built, const render::menu::MenuLayerArt& layerArt, const render::menu::LatticeWords& words) {
  const auto cells = render::menu::latticeCells(words, layerArt.lattice.constants, 0);
  for (std::size_t i = 0; i < cells.size() && i < 12; ++i) {
    const auto& v = cells[i].vertex;
    std::printf("cell %zu: (%g, %g) a%u  (%g, %g) a%u  (%g, %g) a%u  (%g, %g) a%u depth %g\n", i, v[0].x, v[0].y, v[0].alpha, v[1].x, v[1].y, v[1].alpha, v[2].x, v[2].y, v[2].alpha, v[3].x, v[3].y, v[3].alpha, v[0].depth);
  }
  std::printf("oval %ux%u, %zu triangles in the layer\n", layerArt.lattice.ovalWidth, layerArt.lattice.ovalHeight, built.layer.triangles.size());
}

}  // namespace

int runMenuTraceDraw(std::span<const std::string_view> args) {
  TraceDrawArgs parsed;
  if (!parseTraceDrawArgs(args, parsed)) return kExitError;
  const ShotOptions& options = parsed.options;
  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  auto exe = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!exe.ok()) { std::fprintf(stderr, "kamatatool: %s\n", exe.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(exe.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }

  menutest::MenuTrace trace;
  std::vector<view::MenuCallFrame> frames;
  if (!openTraceTick(parsed.tracePath, options.field, trace, frames)) return kExitError;

  const auto art = assets::buildMenuArt(*game.value, image.value);
  if (!art.ok()) { std::fprintf(stderr, "kamatatool: the menu art: %s\n", art.error.c_str()); return kExitError; }
  std::vector<std::uint32_t> loaded;
  std::string error;
  if (!render_menu_test::loadedEntriesOfTrace(trace, options.field, loaded, error)) { std::fprintf(stderr, "kamatatool: %s\n", error.c_str()); return kExitError; }
  render::menu::MenuLayerArt layerArt = render_menu_test::layerArtFromMenuArt(art.value, loaded);
  // The 3D letters: the glyphs from the disc, the pose of the one caller read so far (the trace holds none).
  const auto letters = assets::readMenuLetters(*game.value, image.value);
  if (!letters.ok()) { std::fprintf(stderr, "kamatatool: the 3D letters: %s\n", letters.error.c_str()); return kExitError; }
  layerArt.letters = render_menu_test::lettersArtOf(letters.value, art.value.colours);
  const render::menu::MenuTextLookup exeText = assets::menuExeTextLookup(image.value);
  render_menu_test::addTitleLettersPose(frames[0], layerArt.letters, exeText);
  std::vector<assets::RgbaSheet> extraSheets;
  const LayerContext cx{*game.value, image.value, trace, options.field, art.value, layerArt, extraSheets};
  render_menu_test::LatticeInputs latticeInputs;
  bool haveLattice = false;
  if (!addLattice(cx, latticeInputs, haveLattice)) return kExitError;
  layerArt.modePictures.sprite = game.value->release().menu.modePictureSprite;
  if (!parsed.modePicture.empty() && !addModePicture(cx, parsed.modePicture, frames[0])) return kExitError;
  const float width = render::menu::menuLayerWidth(options.width, options.height);
  const render::menu::MenuLayerResult built = render::menu::buildMenuLayer(frames[0], layerArt, render_menu_test::textLookup(image.value), width, haveLattice ? &latticeInputs.words : nullptr);
  std::printf("tick %u: %zu calls, %zu quads, %zu triangles on a layer %g wide; left out: %zu text runs without text, %zu fills without a rectangle, %zu sprites without a picture;", options.field, frames[0].calls.size(), built.layer.quads.size(),
              built.layer.triangles.size(), width, built.stats.unresolvedText, built.stats.fillsWithoutRectangle, built.stats.spritesWithoutPicture);
  for (const auto& [primitive, n] : built.stats.notDrawn) std::printf(" primitive %u x %zu", static_cast<unsigned>(primitive), n);
  std::printf("\n");
  if (parsed.dump) dumpPieces(built, frames[0], parsed.dumpBox);
  if (haveLattice && parsed.dump) dumpLattice(built, layerArt, latticeInputs.words);
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    const auto gpu = rhi::Device::create(rhi::builtBackend(), device);
    std::vector<assets::RgbaSheet> sheets = art.value.sheets;
    for (assets::RgbaSheet& sheet : extraSheets) sheets.push_back(std::move(sheet));   // the oval picture, under the id the lattice's triangles name, then the mode picture
    render::MenuRecorder recorder(*gpu, sheets, 1);
    const auto output = gpu->createTexture(shotOutputDesc(options, "menu-draw trace output"));
    const auto fence = recorder.draw(built.layer, true, *output, rhi::UseCopySrc);
    if (!fence.ok()) { std::fprintf(stderr, "kamatatool: %s\n", fence.error.c_str()); return kExitError; }
    gpu->flush();
    const auto pixels = writeShot(*gpu, *output, options);
    if (!pixels.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str()); return kExitError; }
    std::printf("%s on %s: %ux%u, pixel hash %s\n", options.out.c_str(), gpu->adapterName().c_str(), options.width, options.height, core::toHex16(pixels.value).c_str());
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool
