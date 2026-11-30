#include "commands/cinematic_character_command.h"

#include <cstdio>
#include <map>
#include <string>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_shots.h"
#include "assets/game_files.h"
#include "command.h"
#include "core/hash.h"
#include "survey_options.h"

namespace kamata::tool {

namespace {

using Figures = std::map<std::string, std::string>;

void putFigure(Figures& figures, const std::string& key, long long value) { figures[key] = std::to_string(value); }

// Totals over the character's mesh parts.
struct PartTotals {
  long long skinned = 0, rigid = 0, groups = 0, skinnedVertices = 0, rigidVertices = 0, usedBones = 0, strips = 0, stripRecords = 0, batches = 0, texcoords = 0, weighted = 0;
  std::uint64_t digest = core::kFnvOffset;
};

// Totals over the animation tracks and vertex-animation sets.
struct TrackTotals {
  long long rotationFrames = 0, translationFrames = 0, carFrames = 0, keyFrames = 0, morphParts = 0;
};

PartTotals tallyParts(const assets::CinematicCharacter& c) {
  PartTotals t;
  for (const assets::CharacterPart& p : c.parts) {
    (p.skinned ? t.skinned : t.rigid)++;
    (p.skinned ? t.skinnedVertices : t.rigidVertices) += static_cast<long long>(p.positions.size());
    t.groups += static_cast<long long>(p.groups.size());
    t.strips += static_cast<long long>(p.strips.size());
    for (const auto& strip : p.strips) {
      t.stripRecords += static_cast<long long>(strip.records.size());
      t.batches += strip.endsBatch ? 1 : 0;
    }
    t.texcoords += static_cast<long long>(p.texcoords.size());
    t.weighted += static_cast<long long>(p.weights.size());
    for (const auto& g : p.groups) {
      for (const std::uint16_t b : g.bones) t.usedBones = b != 0xFFFF && b + 1 > t.usedBones ? b + 1 : t.usedBones;
    }
    t.digest = core::fnv1a64(p.positions.data(), p.positions.size() * sizeof p.positions[0], t.digest);
  }
  return t;
}

TrackTotals tallyTracks(const assets::CinematicCharacter& c) {
  TrackTotals t;
  for (const auto& track : c.rotations) t.rotationFrames += track.frames;
  for (const auto& track : c.translations) t.translationFrames += track.frames;
  for (const auto& track : c.carRotations) t.carFrames += track.frames;
  for (const auto& set : c.vertexAnimations) {
    t.morphParts += static_cast<long long>(set.parts.size());
    for (const auto& part : set.parts) t.keyFrames += part.frames;
  }
  return t;
}

void putCharacterFigures(Figures& figures, const assets::CinematicCharacter& c, const PartTotals& p, const TrackTotals& t) {
  putFigure(figures, "parts", static_cast<long long>(c.parts.size()));
  putFigure(figures, "skinned_parts", p.skinned);
  putFigure(figures, "rigid_parts", p.rigid);
  putFigure(figures, "skin_groups", p.groups);
  putFigure(figures, "skinned_vertices", p.skinnedVertices);
  putFigure(figures, "rigid_vertices", p.rigidVertices);
  putFigure(figures, "bones_used", p.usedBones);
  putFigure(figures, "strips", p.strips);
  putFigure(figures, "strip_records", p.stripRecords);
  putFigure(figures, "batches", p.batches);
  putFigure(figures, "texcoords", p.texcoords);
  putFigure(figures, "weighted_vertices", p.weighted);
  putFigure(figures, "vertex_sets", static_cast<long long>(c.vertexAnimations.size()));
  putFigure(figures, "vertex_set_parts", t.morphParts);
  putFigure(figures, "vertex_set_frames", t.keyFrames);
  putFigure(figures, "extra_parts", static_cast<long long>(c.extraParts.size()));
  putFigure(figures, "extra_vertices", c.extraParts.empty() ? 0 : static_cast<long long>(c.extraParts[0].positions.size()));
  putFigure(figures, "rotation_tracks", static_cast<long long>(c.rotations.size()));
  putFigure(figures, "translation_tracks", static_cast<long long>(c.translations.size()));
  putFigure(figures, "rotation_frames", t.rotationFrames);
  putFigure(figures, "translation_frames", t.translationFrames);
  putFigure(figures, "car_tracks", static_cast<long long>(c.carRotations.size()));
  putFigure(figures, "car_frames", t.carFrames);
  figures["digest"] = core::toHex16(p.digest);
}

void printCharacterReport(Figures& figures, const assets::CinematicCharacter& c, const PartTotals& p, const TrackTotals& t) {
  std::printf("parts              %zu (%lld skinned, %lld rigid), %lld skin groups, %lld skinned and %lld rigid vertices, bones used %lld of 64\n", c.parts.size(), p.skinned, p.rigid, p.groups, p.skinnedVertices, p.rigidVertices, p.usedBones);
  std::printf("strips             %lld strips of %lld records in %lld batches, %lld texture coordinates, %lld weighted vertices\n", p.strips, p.stripRecords, p.batches, p.texcoords, p.weighted);
  std::printf("vertex animations  %zu sets, %lld part entries, %lld frames\n", c.vertexAnimations.size(), t.morphParts, t.keyFrames);
  std::printf("second part set    %zu part, %lld vertices\n", c.extraParts.size(), figures["extra_vertices"].empty() ? 0LL : std::atoll(figures["extra_vertices"].c_str()));
  std::printf("tracks             %zu rotation + %zu translation (%lld and %lld frames); car rigs %zu + %zu (%lld frames)\n", c.rotations.size(), c.translations.size(), t.rotationFrames, t.translationFrames, c.carRotations.size(),
              c.carTranslations.size(), t.carFrames);
  std::printf("digest             %s\n", core::toHex16(p.digest).c_str());
}

// Totals over the per-shot tables of the executable.
struct ShotTotals {
  long long characterShots = 0, shadowShots = 0, hiddenWords = 0, laterMasks = 0, lights = 0, phaseTables = 0, carShots = 0;
  std::uint64_t digest = core::kFnvOffset;
};

ShotTotals tallyShots(const assets::CinematicCharacterShots& shotTables) {
  ShotTotals s;
  for (std::uint32_t n = 0; n < assets::kCinematicShotSlots; ++n) {
    const assets::CharacterShotRule& rule = assets::characterShotRule(n);
    const assets::CharacterShotTables& t = shotTables.at(n);
    s.carShots += rule.carA >= 0 ? 1 : 0;
    if (!t.present) continue;
    ++s.characterShots;
    s.shadowShots += rule.shadow ? 1 : 0;
    s.laterMasks += rule.hideLaterAt != 0 ? 1 : 0;
    s.lights += t.hasLight ? 1 : 0;
    s.phaseTables += t.hasPhases ? 1 : 0;
    for (const std::uint16_t h : t.hide) s.hiddenWords += h;
    s.digest = core::fnv1a64(t.hide.data(), sizeof t.hide, s.digest);
    s.digest = core::fnv1a64(t.hideLater.data(), sizeof t.hideLater, s.digest);
    s.digest = core::fnv1a64(t.placement.data(), sizeof t.placement, s.digest);
    s.digest = core::fnv1a64(t.light.data(), sizeof t.light, s.digest);
    s.digest = core::fnv1a64(t.phases.data(), sizeof t.phases, s.digest);
  }
  return s;
}

void reportShotTables(Figures& figures, const ShotTotals& s) {
  putFigure(figures, "character_shots", s.characterShots);
  putFigure(figures, "shadow_shots", s.shadowShots);
  putFigure(figures, "later_masks", s.laterMasks);
  putFigure(figures, "light_tables", s.lights);
  putFigure(figures, "phase_tables", s.phaseTables);
  putFigure(figures, "car_shots", s.carShots);
  putFigure(figures, "hidden_words", s.hiddenWords);
  figures["shot_digest"] = core::toHex16(s.digest);
  std::printf("shot tables        %lld character shots (%lld cast the shadow, %lld switch their mask, %lld lights, %lld phase tables), %lld shots of the first car, %lld hidden words, digest %s\n", s.characterShots, s.shadowShots,
              s.laterMasks, s.lights, s.phaseTables, s.carShots, s.hiddenWords, core::toHex16(s.digest).c_str());
}

}  // namespace

int runCinematicCharacter(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool cinematic-character <disc: CHD or folder> [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;
  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const auto pack = game.value->archive().readUnpacked(game.value->release().cinematic.characterEntry);
  if (!pack.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pack.error.c_str()); return kExitError; }
  const auto character = assets::readCinematicCharacter(pack.value);
  if (!character.ok()) {
    std::printf("character          REFUSED: %s\n", character.error.c_str());
    return kExitDiffers;
  }
  const assets::CinematicCharacter& c = character.value;
  Figures figures;
  const PartTotals partTotals = tallyParts(c);
  const TrackTotals trackTotals = tallyTracks(c);
  putCharacterFigures(figures, c, partTotals, trackTotals);
  printCharacterReport(figures, c, partTotals, trackTotals);
  // The per-shot tables of the executable (docs/formats/CINEMATIC.md 5.3).
  auto exe = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!exe.ok()) { std::fprintf(stderr, "kamatatool: %s\n", exe.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(exe.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }
  const auto shotTables = assets::readCinematicCharacterShots(image.value, game.value->release());
  if (!shotTables.ok()) {
    std::printf("shot tables        REFUSED: %s\n", shotTables.error.c_str());
    return kExitDiffers;
  }
  reportShotTables(figures, tallyShots(shotTables.value));
  return options.expectations.check([&](const std::string& key) {
    const auto it = figures.find(key);
    return it == figures.end() ? std::string() : it->second;
  }, kExitOk);
}

}  // namespace kamata::tool
