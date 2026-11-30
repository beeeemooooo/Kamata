// The car texture path against the stored oracle table (docs/research/k2-oracle-dumps.md, 4): every (context, TEX0) pair of the
// table is decoded from its chains by src/assets/texture and must give the stored size, indexed flag, texel hash and full hash.
// The table and the chain files are game-derived and live outside the repository: KAMATA_K2_ORACLE names the folder that holds
// texture-hashes/merged.tsv and chain-bytes/<chain hash>.bin; it is the one argument (tests/texture_oracle.cmake reads the variable
// and skips the test, as the disc tests do, when it is not set).
//
// Order of the checks: the inputs are what the table says they are (the table's own SHA-256, each chain file's size and SHA-256);
// the decode equals the table; the decode is the same twice and on other thread counts (the table's own determinism control is
// that its file is byte-identical when regenerated; ours is that our digests are).
// One decode (one thread) is compared with the table; the decodes on eight threads, on one again, on two and on three are each compared with that first (the last three were the
// gate-only test assets_texture_oracle_equality until the test review of 2026-11-24); then the disc checks.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "assets/course_pack.h"
#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/geometry/car_draw_parts.h"
#include "assets/geometry/car_lod_tables.h"
#include "assets/geometry/car_model.h"
#include "assets/texture/car_chain_bundle.h"
#include "assets/texture/car_lod_chains.h"
#include "assets/texture/car_lod_rule.h"
#include "assets/texture/car_paint.h"
#include "assets/texture/car_section_stream.h"
#include "assets/texture/car_texture.h"
#include "assets/texture/car_texture_readback.h"
#include "assets/texture/register_texture.h"
#include "assets/texture/texture_digest.h"
#include "check.h"
#include "core/hash.h"
#include "core/sha256.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

namespace fs = std::filesystem;

// The table as the merge script wrote it (tools/study/k2_texture_manifest.py): tab-separated rows of two kinds.
struct ChainRow {
  std::uint64_t bytes = 0;
  std::string sha256;
};
struct PairRow {
  std::string contextHash;
  std::vector<std::string> chains;  // chain hashes, in call order
  std::uint64_t tex0 = 0;
  std::uint32_t width = 0, height = 0;
  bool indexed = false;
  std::string texelHash;
  std::string fullHash;
};
struct Table {
  std::map<std::string, ChainRow> chains;
  std::vector<PairRow> pairs;
};

std::vector<std::string> split(const std::string& text, char separator) {
  std::vector<std::string> parts;
  std::stringstream stream(text);
  std::string part;
  while (std::getline(stream, part, separator)) parts.push_back(part);
  return parts;
}

bool readFile(const fs::path& path, std::vector<std::uint8_t>& out) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return false;
  out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  return true;
}

std::string sha256Of(const std::vector<std::uint8_t>& bytes) {
  core::Sha256 sha;
  sha.update(bytes);
  return core::toHex(sha.finish());
}

bool parseTable(const fs::path& path, Table& table) {
  std::ifstream file(path);
  if (!file) return false;
  std::string line;
  while (std::getline(file, line)) {
    if (line.empty() || line[0] == '#') continue;
    const std::vector<std::string> col = split(line, '\t');
    if (col[0] == "chain" && col.size() == 4) {
      table.chains[col[1]] = {std::stoull(col[2]), col[3]};
    } else if (col[0] == "ctx" && col.size() == 9) {
      PairRow row;
      row.contextHash = col[1];
      row.chains = split(col[2], ',');
      row.tex0 = std::stoull(col[3], nullptr, 16);
      row.width = static_cast<std::uint32_t>(std::stoul(col[4]));
      row.height = static_cast<std::uint32_t>(std::stoul(col[5]));
      row.indexed = col[6] == "1";
      row.texelHash = col[7];
      row.fullHash = col[8];
      table.pairs.push_back(std::move(row));
    } else {
      return false;
    }
  }
  return true;
}

// One decode of the whole table: one digest line per pair in table order, and the first mismatch against the stored row.
struct Decoded {
  std::vector<std::string> lines;
  std::size_t mismatches = 0;
  std::string firstMismatch;
};

using ChainBytes = std::map<std::string, std::vector<std::uint8_t>>;

// Decodes the pairs `wanted` marks (all of them when it is empty).
Decoded decodeAll(const Table& table, const ChainBytes& chainBytes, unsigned threads, const std::vector<bool>& wanted = {}) {
  // The pairs of one context are decoded together, from one composition.
  std::map<std::string, std::vector<std::size_t>> byContext;
  for (std::size_t i = 0; i < table.pairs.size(); ++i) {
    if (wanted.empty() || wanted[i]) byContext[table.pairs[i].contextHash].push_back(i);
  }
  std::vector<CarTextureContext> contexts;
  std::vector<const std::vector<std::size_t>*> members;
  for (const auto& [hash, indices] : byContext) {
    CarTextureContext context;
    for (const std::string& chain : table.pairs[indices.front()].chains) context.chains.emplace_back(chainBytes.at(chain));
    for (std::size_t i : indices) context.tex0s.push_back(table.pairs[i].tex0);
    contexts.push_back(std::move(context));
    members.push_back(&indices);
  }
  const std::vector<CarTextureSet> sets = buildCarTextures(contexts, threads);

  Decoded decoded;
  decoded.lines.resize(table.pairs.size());
  for (std::size_t c = 0; c < sets.size(); ++c) {
    for (std::size_t k = 0; k < members[c]->size(); ++k) {
      const std::size_t i = (*members[c])[k];
      const PairRow& want = table.pairs[i];
      std::string what;
      const core::Outcome<CpuTexture>& result = sets[c].textures[k];
      if (!result.ok()) {
        what = "failed: " + result.error;
      } else {
        const TextureDigest digest = digestTexture(result.value);
        decoded.lines[i] = want.contextHash + " " + core::toHex16(want.tex0) + " " + std::to_string(result.value.width) + "x" + std::to_string(result.value.height) + " " +
                           core::toHex16(digest.texelHash) + " " + digest.fullHash;
        if (result.value.width != want.width || result.value.height != want.height || result.value.indexed != want.indexed) what = "size or kind differs";
        else if (core::toHex16(digest.texelHash) != want.texelHash) what = "texel hash " + core::toHex16(digest.texelHash) + " (stored " + want.texelHash + ")";
        else if (digest.fullHash != want.fullHash) what = "full hash " + digest.fullHash + " (stored " + want.fullHash + ")";
      }
      if (!what.empty()) {
        if (decoded.mismatches++ == 0) decoded.firstMismatch = "context " + want.contextHash + " tex0 " + core::toHex16(want.tex0) + ": " + what;
      }
    }
  }
  return decoded;
}

std::uint64_t digestOfLines(const std::vector<std::string>& lines) {
  std::uint64_t hash = core::kFnvOffset;
  for (const std::string& line : lines) hash = core::fnv1a64(line.data(), line.size(), hash);
  return hash;
}


// Where the chains come from. The game's own load puts the car texture files into memory, and a chain is a run of quadwords
// of such a file or of the heap the loader built: this finds each chain whole, at a 16-byte boundary, in an image and keeps
// the bytes it found there, so a texture decoded from them was decoded from the image and not from the capture's copy.
void locateChains(std::span<const std::uint8_t> image, const ChainBytes& chains, ChainBytes& found) {
  std::multimap<std::string, const std::string*> byStart;  // the first quadword of each chain not found yet
  for (const auto& [hash, bytes] : chains) {
    if (found.count(hash) == 0) byStart.emplace(std::string(bytes.begin(), bytes.begin() + 16), &hash);
  }
  for (std::size_t at = 0; at + 16 <= image.size() && !byStart.empty(); at += 16) {
    const auto range = byStart.equal_range(std::string(image.begin() + at, image.begin() + at + 16));
    for (auto it = range.first; it != range.second;) {
      const std::vector<std::uint8_t>& chain = chains.at(*it->second);
      if (image.size() - at >= chain.size() && std::equal(chain.begin(), chain.end(), image.begin() + at)) {
        found[*it->second].assign(image.begin() + at, image.begin() + at + chain.size());
        it = byStart.erase(it);
      } else {
        ++it;
      }
    }
  }
}

// The car entries of the archive (the 18 models' ten entries each, from 269) and the heaps of the oracle's 30 loads.
void checkProvenance(const Table& table, const ChainBytes& chains, const fs::path& discFolder, const fs::path& loadsFolder) {
  ChainBytes fromDisc, fromHeaps;
  auto game = assets::GameFiles::open(discFolder);
  CHECK(game.ok());
  if (!game.ok()) {
    std::printf("disc: %s\n", game.error.c_str());
    return;
  }
  for (std::size_t entry = 269; entry < 449; ++entry) {
    auto bytes = game.value->archive().readUnpacked(entry);
    CHECK(bytes.ok());
    if (bytes.ok()) locateChains(bytes.value, chains, fromDisc);
  }
  std::vector<fs::path> loads;
  for (const auto& item : fs::directory_iterator(loadsFolder)) {
    if (fs::exists(item.path() / "heapA.bin")) loads.push_back(item.path());
  }
  std::sort(loads.begin(), loads.end());
  for (const fs::path& load : loads) {
    std::vector<std::uint8_t> heap;
    CHECK(readFile(load / "heapA.bin", heap));
    locateChains(heap, chains, fromHeaps);
  }
  ChainBytes located = fromHeaps;
  for (const auto& [hash, bytes] : fromDisc) located.emplace(hash, bytes);

  // The contexts whose chains are all in an image, decoded from the image's bytes alone.
  std::vector<bool> wanted(table.pairs.size(), false);
  std::size_t covered = 0;
  for (std::size_t i = 0; i < table.pairs.size(); ++i) {
    wanted[i] = std::all_of(table.pairs[i].chains.begin(), table.pairs[i].chains.end(), [&](const std::string& c) { return located.count(c) == 1; });
    covered += wanted[i];
  }
  const Decoded decoded = decodeAll(table, located, 4, wanted);
  std::printf("provenance: %zu of %zu chains in car entries of the disc, %zu in the heaps of %zu loads; %zu of %zu pairs have every chain in an image, %zu of them differ from the table",
              fromDisc.size(), chains.size(), fromHeaps.size(), loads.size(), covered, table.pairs.size(), decoded.mismatches);
  if (decoded.mismatches != 0) std::printf("; first: %s", decoded.firstMismatch.c_str());
  std::printf("\n");
  CHECK(decoded.mismatches == 0);
  CHECK(fromDisc.size() == 96);
  CHECK(fromHeaps.size() == 106);
  CHECK(covered == 294);
}

// The cars of the owner's recorded race (course group 2): model, body variant, the entry's colour word (-1: the player's own colours, from the menu), number.
struct RaceCar {
  std::int32_t model, bodyVariant, colour;
  std::uint32_t number;
};
constexpr std::array<RaceCar, 14> kOwnersRace = {{{0, 0, -1, 99}, {4, 0, 0, 80}, {10, 0, 0, 82}, {8, 0, 0, 85}, {4, 0, 2, 91}, {2, 0, 0, 86}, {10, 0, 2, 83},
                                                  {6, 0, 1, 89}, {2, 0, 2, 95}, {8, 0, 2, 94}, {0, 0, 0, 88}, {6, 0, 0, 98}, {0, 0, 2, 97}, {10, 0, 1, 92}}};
constexpr CarColours kPlayersOwnColours = {{{163, 48, 32}, {190, 190, 190}, {20, 20, 20}, {20, 20, 20}}};
constexpr std::uint32_t kOwnersCourseGroup = 2;

// The paint of every car of the owner's race, made from the disc alone (the file, the pack's colour table, the executable), and the six sections of each walked into
// a GIF stream: every stream that equals a chain of the capture is counted; the capture holds 67 distinct chains of these cars, and none of the streams may fail.
void checkPaintedCars(const ChainBytes& chains, const fs::path& discFolder) {
  auto game = assets::GameFiles::open(discFolder);
  CHECK(game.ok());
  if (!game.ok()) return;
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  CHECK(bytes.ok());
  if (!bytes.ok()) return;
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  CHECK(image.ok());
  const auto pack = game.value->archive().readUnpacked(game.value->release().entries.coursePackFirst + kOwnersCourseGroup);
  CHECK(pack.ok());
  if (!image.ok() || !pack.ok()) return;
  const auto sections = splitCoursePack(pack.value);
  CHECK(sections.ok());
  const auto course = sections.ok() ? parseCoursePack(sections.value, kOwnersCourseGroup) : core::Outcome<CoursePack>::failure(sections.error);
  CHECK(course.ok());
  if (!course.ok()) return;
  const assets::GeometryRelease& geometry = game.value->release().geometry;
  std::set<std::string> hit;
  std::size_t streams = 0;
  for (const RaceCar& car : kOwnersRace) {
    auto file = game.value->archive().readUnpacked(geometry.firstCarEntry + std::size_t{geometry.entriesPerCar} * static_cast<std::size_t>(car.model) + 4 + static_cast<std::size_t>(car.bodyVariant));
    CHECK(file.ok());
    if (!file.ok()) return;
    CarPaint paint;
    paint.number = car.number;
    if (car.colour < 0) {
      paint.colours = kPlayersOwnColours;
    } else {
      const auto entry = carColourEntry(car.model, car.bodyVariant, car.colour);
      CHECK(entry.ok());
      if (!entry.ok()) return;
      paint.colours = course.value.colours[entry.value];
    }
    const core::Status painted = paintCarTextureFile(file.value, paint, image.value, game.value->release().paint);
    CHECK(painted.ok());
    if (!painted.ok()) {
      std::printf("paint of model %d: %s\n", car.model, painted.error.c_str());
      return;
    }
    for (std::size_t section = 0; section < 6; ++section) {
      const auto stream = carSectionStream(file.value, section, image.value);
      CHECK(stream.ok());
      if (!stream.ok()) {
        std::printf("model %d section %zu: %s\n", car.model, section, stream.error.c_str());
        continue;
      }
      ++streams;
      for (const auto& [hash, chain] : chains) {
        if (chain == stream.value) hit.insert(hash);
      }
    }
  }
  std::printf("paint: %zu streams of the owner's 14 cars, %zu distinct chains of the capture equal one\n", streams, hit.size());
  CHECK(streams == 84);
  CHECK(hit.size() == 67);
}

// What a chain of the table is: a chain of a model's variant bundle or part-set bundle (the same bytes for every car of the model) or a section of the painted file of
// one car of the owner's race (`car` is its place in the race).
struct ChainSymbol {
  std::int32_t model = 0;
  std::int32_t car = -1;
  CarChainRef ref;
};

// The rule of the levels of detail (car_lod_rule.h) against the table: every context made of named chains is a prefix of the rule's list for some model and level,
// and the texture a pair names, read from the memory of the rule's whole list, equals the stored one (the rule's memory is the context's, plus chains the draw takes
// after the pair's that must not change it).
void checkCarLods(const Table& table, const ChainBytes& chains, const fs::path& discFolder) {
  auto game = assets::GameFiles::open(discFolder);
  CHECK(game.ok());
  if (!game.ok()) return;
  const auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  CHECK(bytes.ok());
  if (!bytes.ok()) return;
  auto image = assets::ExecutableImage::parse(bytes.value);
  const auto pack = game.value->archive().readUnpacked(game.value->release().entries.coursePackFirst + kOwnersCourseGroup);
  CHECK(image.ok() && pack.ok());
  if (!image.ok() || !pack.ok()) return;
  const auto sections = splitCoursePack(pack.value);
  CHECK(sections.ok());
  if (!sections.ok()) return;
  const auto course = parseCoursePack(sections.value, kOwnersCourseGroup);
  const auto tables = geometry::readCarLodTables(game.value->files(), game.value->release());
  CHECK(course.ok() && tables.ok());
  if (!course.ok() || !tables.ok()) return;
  const assets::GeometryRelease& geometry = game.value->release().geometry;

  // The chain sets: each model once for the bundles, each car of the race for its painted file.
  std::map<std::int32_t, CarChainSet> models;
  std::vector<CarChainSet> cars;
  const auto entryOf = [&](std::int32_t model, std::size_t within) { return geometry.firstCarEntry + std::size_t{geometry.entriesPerCar} * static_cast<std::size_t>(model) + within; };
  for (std::int32_t model = 0; model < geometry.carModels; ++model) {
    CarChainSet set;
    const auto variants = game.value->archive().readUnpacked(entryOf(model, kCarVariantBundleEntry));
    const auto parts = game.value->archive().readUnpacked(entryOf(model, kCarPartSetBundleEntry));
    CHECK(variants.ok() && parts.ok());
    if (!variants.ok() || !parts.ok()) return;
    for (std::size_t i = 0; i < kCarVariantChains; ++i) {
      auto chain = carBundleChain(variants.value, kCarVariantChains, i);
      CHECK(chain.ok());
      if (chain.ok()) set.variant.push_back(std::move(chain.value));
    }
    for (std::size_t i = 0; i < kCarPartSetChains; ++i) {
      auto chain = carBundleChain(parts.value, kCarPartSetChains, i);
      CHECK(chain.ok());
      if (chain.ok()) set.partSet.push_back(std::move(chain.value));
    }
    models.emplace(model, std::move(set));
  }
  for (const RaceCar& car : kOwnersRace) {
    CarChainSet set = models.at(car.model);
    auto file = game.value->archive().readUnpacked(entryOf(car.model, kCarTextureFileEntry + static_cast<std::size_t>(car.bodyVariant)));
    CHECK(file.ok());
    if (!file.ok()) return;
    CarPaint paint;
    paint.number = car.number;
    if (car.colour < 0) paint.colours = kPlayersOwnColours;
    else paint.colours = course.value.colours[carColourEntry(car.model, car.bodyVariant, car.colour).value];
    CHECK(paintCarTextureFile(file.value, paint, image.value, game.value->release().paint).ok());
    for (std::size_t section = 0; section < kCarFileSections; ++section) {
      auto stream = carSectionStream(file.value, section, image.value);
      CHECK(stream.ok());
      if (stream.ok()) set.painted[section] = std::move(stream.value);
    }
    cars.push_back(std::move(set));
  }

  // What each table chain is.
  std::map<std::string, std::vector<ChainSymbol>> symbols;
  const auto name = [&](const std::vector<std::uint8_t>& stream, const ChainSymbol& symbol) {
    for (const auto& [hash, bytes] : chains) {
      if (bytes == stream) symbols[hash].push_back(symbol);
    }
  };
  for (const auto& [model, set] : models) {
    for (std::size_t i = 0; i < set.variant.size(); ++i) name(set.variant[i], {model, -1, {CarChainSource::Variant, static_cast<std::uint8_t>(i)}});
    for (std::size_t i = 0; i < set.partSet.size(); ++i) name(set.partSet[i], {model, -1, {CarChainSource::PartSet, static_cast<std::uint8_t>(i)}});
  }
  for (std::size_t c = 0; c < cars.size(); ++c) {
    for (std::size_t i = 0; i < kCarFileSections; ++i) name(cars[c].painted[i], {kOwnersRace[c].model, static_cast<std::int32_t>(c), {CarChainSource::Painted, static_cast<std::uint8_t>(i)}});
  }

  // Which (chains played, texture) a part's draw sees, from the rule: the texture is named as the register names it (texels, width, size, palette).
  const auto keyName = [](std::uint32_t block, std::uint32_t width, std::uint32_t wlog, std::uint32_t hlog, std::uint32_t palette, std::uint32_t offset) {
    return std::to_string(block) + "/" + std::to_string(width) + "/" + std::to_string(wlog) + "x" + std::to_string(hlog) + "/p" + std::to_string(palette) + "+" + std::to_string(offset);
  };
  std::map<std::int32_t, geometry::CarModel> lifted;
  for (std::int32_t model = 0; model < geometry.carModels; ++model) {
    const auto body = game.value->archive().readUnpacked(entryOf(model, 0));
    CHECK(body.ok());
    if (!body.ok()) return;
    auto made = geometry::liftCarModel(geometry::FileView::stored(body.value));
    CHECK(made.ok());
    if (!made.ok()) return;
    lifted.emplace(model, std::move(made.value));
  }
  std::map<std::pair<std::int32_t, unsigned>, std::set<std::pair<unsigned, std::string>>> predicted;  // (model, level) -> (chains played, texture)
  for (std::int32_t model = 0; model < geometry.carModels; ++model) {
    for (unsigned level = 0; level < geometry::kCarLodLevels; ++level) {
      auto& out = predicted[{model, level}];
      // Every listing of the game's draw (a part the game draws twice, the shell's group and the glass, is listed at each of its states).
      for (const CarDrawnPart& drawn : carDrawnParts(tables.value, static_cast<unsigned>(model), level)) {
        const auto& parts = drawn.set == CarPartSet::Body ? lifted.at(model).body : lifted.at(model).wheels;
        for (const geometry::CarRange& range : parts[drawn.part].mesh.ranges) {
          const geometry::TextureKey& t = range.draw.material.texture;
          if (range.draw.material.primitive.textured) out.insert({drawn.chainsPlayed, keyName(t.base, t.bufferWidth, t.widthLog2, t.heightLog2, t.paletteBase, t.paletteOffset)});
        }
      }
    }
  }
  std::size_t explained = 0, transient = 0, unexplained = 0;
  std::string firstUnexplained;

  // Contexts made of named chains: the prefix test, and the pairs' textures from the whole list's memory.
  std::map<std::string, std::vector<std::size_t>> byContext;
  for (std::size_t i = 0; i < table.pairs.size(); ++i) byContext[table.pairs[i].contextHash].push_back(i);
  std::size_t named = 0, prefixes = 0, pairsChecked = 0, pairsDiffer = 0, withoutCar = 0;
  std::string firstProblem, firstUnmatched;
  std::map<std::tuple<std::int32_t, unsigned, std::int32_t, std::size_t>, gs::ImageMemory> memories;  // (model, level, car, chains played)
  for (const auto& [contextHash, indices] : byContext) {
    const std::vector<std::string>& list = table.pairs[indices.front()].chains;
    bool all = true;
    for (const std::string& hash : list) all = all && symbols.count(hash) != 0;
    if (!all) continue;
    ++named;
    bool matched = false;
    for (std::int32_t model = 0; model < geometry.carModels && !matched; ++model) {
      for (unsigned level = 0; level < geometry::kCarLodLevels && !matched; ++level) {
        std::vector<CarChainRef> rule = carLodChains(tables.value, level);
        // The underbody's own call plays its texture on a list of its own first (the lists of a car run one after the other).
        const CarChainRef side = rule.back();
        const bool sideFirst = level < 3 && list.size() == 1 && rule.size() > 1 && side.source == CarChainSource::Variant;
        if (sideFirst) rule.insert(rule.begin(), side);
        if (list.size() > rule.size()) continue;
        std::int32_t car = -1;
        bool fits = true;
        for (std::size_t k = 0; k < list.size() && fits; ++k) {
          bool here = false;
          for (const ChainSymbol& symbol : symbols.at(list[k])) {
            if (symbol.model != model || !(symbol.ref == rule[k])) continue;
            if (symbol.car >= 0 && car >= 0 && symbol.car != car) continue;
            here = true;
            if (symbol.car >= 0) car = symbol.car;
            break;
          }
          fits = here;
        }
        if (!fits) continue;
        matched = true;
        ++prefixes;
        if (car < 0) ++withoutCar;
        const CarChainSet& set = car < 0 ? models.at(model) : cars[static_cast<std::size_t>(car)];
        gs::ImageMemory& memory = memories[{model, level, car, list.size()}];
        CHECK(composeCarLodChains(set, std::span<const CarChainRef>(rule).first(list.size()), memory).ok());
        for (const std::size_t i : indices) {
          const PairRow& want = table.pairs[i];
          const core::Outcome<CpuTexture> texture = readCarTexture(memory, want.tex0);
          ++pairsChecked;
          const RegisterFields f = parseTextureRegister(want.tex0);
          const std::string named = keyName(f.texelBlock, f.widthIn64, f.widthLog2, f.heightLog2, f.paletteBlock, f.paletteOffset);
          const unsigned mainList = level < 3 ? 5 : 3;
          const bool earlyShell = list.size() == (level < 3 ? 4u : 2u), earlyWheels = (level == 1 || level == 2) && list.size() == mainList + 1;
          const bool underbodyAgain = level < 3 && (list.size() == 1 || list.size() == carLodChains(tables.value, level).size());
          if (predicted.at({model, level}).count({static_cast<unsigned>(list.size()), named}) != 0) ++explained;
          else if (earlyShell || earlyWheels || underbodyAgain) ++transient;
          else if (unexplained++ == 0) firstUnexplained = "model " + std::to_string(model) + " level " + std::to_string(level) + " after " + std::to_string(list.size()) + " chains, texture " + named;
          const bool same = texture.ok() && core::toHex16(digestTexture(texture.value).texelHash) == want.texelHash && digestTexture(texture.value).fullHash == want.fullHash;
          if (!same && pairsDiffer++ == 0) firstProblem = "context " + contextHash + " model " + std::to_string(model) + " level " + std::to_string(level) + " tex0 " + core::toHex16(want.tex0);
        }
      }
    }
    if (!matched && firstUnmatched.empty()) firstUnmatched = "context " + contextHash + " of " + std::to_string(list.size()) + " chains";
  }
  std::printf("levels of detail: %zu contexts are made of named chains, %zu are a prefix of the rule's list (%zu of them with no painted section), %zu pairs read from the rule's memory, %zu differ",
              named, prefixes, withoutCar, pairsChecked, pairsDiffer);
  std::printf("; the part draws explain %zu pairs (states of the shell's and wheels' first call, %zu); %zu are not a part's", explained, transient, unexplained);
  if (unexplained != 0) std::printf(" (first: %s)", firstUnexplained.c_str());
  if (pairsDiffer != 0) std::printf("; first: %s", firstProblem.c_str());
  if (prefixes != named) std::printf("; first unmatched: %s", firstUnmatched.c_str());
  std::printf("\n");
  CHECK(prefixes == named);
  CHECK(pairsDiffer == 0);
  CHECK(unexplained == 0);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2 && argc != 3 && argc != 4) {
    std::printf("usage: %s <oracle folder> [<disc folder> [<folder of the oracle's load dumps>]]\n", argv[0]);
    return 2;
  }
  const fs::path root = argv[1];
  Table table;
  CHECK(parseTable(root / "texture-hashes" / "merged.tsv", table));
  std::vector<std::uint8_t> tableBytes;
  CHECK(readFile(root / "texture-hashes" / "merged.tsv", tableBytes));
  std::printf("table: %zu chains, %zu pairs, SHA-256 %s\n", table.chains.size(), table.pairs.size(), sha256Of(tableBytes).c_str());
  CHECK(sha256Of(tableBytes) == "389183e272d0c18943d2f44f0c799ffef0e11c303b763b47736c398baaa0851a");
  CHECK(table.chains.size() == 212);
  CHECK(table.pairs.size() == 2042);

  std::map<std::string, std::vector<std::uint8_t>> chainBytes;
  for (const auto& [hash, row] : table.chains) {
    std::vector<std::uint8_t>& bytes = chainBytes[hash];
    CHECK(readFile(root / "chain-bytes" / (hash + ".bin"), bytes));
    CHECK(bytes.size() == row.bytes);
    CHECK(sha256Of(bytes) == row.sha256);
  }
  for (const PairRow& pair : table.pairs) {
    for (const std::string& chain : pair.chains) CHECK(chainBytes.count(chain) == 1);
  }
  if (g_failures != 0) return 1;

  const Decoded one = decodeAll(table, chainBytes, 1);
  std::printf("decode on 1 thread: %zu of %zu pairs differ from the table", one.mismatches, table.pairs.size());
  if (one.mismatches != 0) std::printf("; first: %s", one.firstMismatch.c_str());
  std::printf("\n");
  CHECK(one.mismatches == 0);
  std::set<std::string> distinct;
  for (const PairRow& pair : table.pairs) distinct.insert(pair.fullHash);
  CHECK(distinct.size() == 521);

  const std::uint64_t reference = digestOfLines(one.lines);
  std::printf("digest of the decode: %s\n", core::toHex16(reference).c_str());
  for (unsigned threads : {8u, 1u, 2u, 3u}) {   // eight (the default split), the same decode again, and two other splits by weight
    const auto start = std::chrono::steady_clock::now();
    const Decoded again = decodeAll(table, chainBytes, threads);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("decode on %u thread(s): digest %s, %.2f s\n", threads, core::toHex16(digestOfLines(again.lines)).c_str(), seconds);
    CHECK(digestOfLines(again.lines) == reference);
  }
  if (argc == 4) checkProvenance(table, chainBytes, argv[2], argv[3]);
  if (argc >= 3) checkPaintedCars(chainBytes, argv[2]);
  if (argc >= 3) checkCarLods(table, chainBytes, argv[2]);
  std::printf("%s\n", g_failures == 0 ? "texture oracle test OK" : "texture oracle test FAILED");
  return g_failures == 0 ? 0 : 1;
}
