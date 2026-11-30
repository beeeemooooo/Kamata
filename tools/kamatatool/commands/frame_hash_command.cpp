#include "commands/frame_hash_command.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/texture/course_texture_variants.h"
#include "command.h"
#include "commands/frame_facts.h"
#include "commands/frame_source.h"
#include "core/hash.h"
#include "core/value_hash.h"
#include "render/frontend/build_frame.h"
#include "render/frontend/prepare_scene.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

using Figures = std::map<std::string, std::string>;

struct HashOptions {
  SurveyOptions survey;
  std::size_t course = 0;
  std::size_t frames = 4;
};

// `--course N` and `--frames N` are this command's; the rest is the survey commands' (disc, threads, expectations).
bool parseOptions(std::span<const std::string_view> args, const char* usage, HashOptions& options) {
  std::vector<std::string_view> rest;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if ((args[i] == "--course" || args[i] == "--frames") && i + 1 < args.size()) {
      (args[i] == "--course" ? options.course : options.frames) = static_cast<std::size_t>(std::atoi(std::string(args[i + 1]).c_str()));
      ++i;
    } else {
      rest.push_back(args[i]);
    }
  }
  return parseSurveyOptions(rest, usage, options.survey);
}

// The scene's figures, printed and kept for --expect.
void describeScene(const render::Scene& scene, Figures& figures) {
  std::size_t vertices = 0, indices = 0;
  for (const render::SceneMesh& mesh : scene.meshes) {
    vertices += mesh.vertices.size();
    indices += mesh.indices.size();
  }
  figures["scene_hash"] = core::toHex16(render::hashScene(scene));
  figures["meshes"] = std::to_string(scene.meshes.size());
  figures["vertices"] = std::to_string(vertices);
  figures["triangles"] = std::to_string(indices / 3);
  figures["materials"] = std::to_string(scene.materials.size());
  figures["textures"] = std::to_string(scene.textures.size());
  std::printf("scene: %s meshes, %s vertices, %s triangles, %s materials, %s textures, hash %s\n", figures["meshes"].c_str(), figures["vertices"].c_str(), figures["triangles"].c_str(),
              figures["materials"].c_str(), figures["textures"].c_str(), figures["scene_hash"].c_str());
  std::size_t small = 0, big = 0, variantRows = 0;
  std::set<std::uint32_t> variantTextures;   // the textures a variant material names that its base does not
  for (const render::SceneAnimatedMaterial& m : scene.animation.materials) {
    (m.patch == render::AnimatedPatch::Small ? small : big) += 1;
    const auto baseTexture = scene.materials[static_cast<std::size_t>(m.base)].texture;
    for (std::uint32_t c = 0; c < render::variantCount(m.patch); ++c) {
      const auto texture = scene.materials[static_cast<std::size_t>(scene.animation.variants[m.first + c])].texture;
      ++variantRows;
      if (texture != baseTexture) variantTextures.insert(static_cast<std::uint32_t>(texture));
    }
  }
  std::uint64_t variantBytes = 0;
  for (const std::uint32_t id : variantTextures) {
    for (const render::SceneTextureLevel& level : scene.textures[id].levels) variantBytes += std::uint64_t{level.width} * level.height * 4;
  }
  figures["animated_small_materials"] = std::to_string(small);
  figures["animated_big_materials"] = std::to_string(big);
  figures["animated_variant_textures"] = std::to_string(variantTextures.size());
  figures["animated_variant_bytes"] = std::to_string(variantBytes);
  std::printf("animated props: %zu materials follow the small patch, %zu the big (%zu variants); %zu variant textures, %.3f MB of texels\n", small, big, variantRows, variantTextures.size(),
              static_cast<double>(variantBytes) / 1048576.0);
}

// The draws of each pass that has any, by the pass table's names ("course0 137 car-bodies 91 ...").
std::string drawCounts(const render::CommandStream& stream) {
  std::string out;
  for (std::size_t p = 0; p < render::kPassCount; ++p) {
    if (stream.draws[p].empty()) continue;
    out += std::string(out.empty() ? "" : " ") + render::kPassInfo[p].name + " " + std::to_string(stream.draws[p].size());
  }
  return out;
}

// Builds `frames` frames over facts made by hand: each tick the camera and cars move along z and the frame's alpha steps through the tick. Returns the
// digest of the frames' hashes, or false after printing why a frame could not be built.
bool buildFrames(const FrameSource& source, const render::Scene& scene, std::size_t frames, Figures& figures, std::uint64_t& digest) {
  render::Settings settings;
  render::Layer2d layer;
  render::FrameHistory history;
  digest = core::kFnvOffset;
  for (std::size_t frame = 0; frame < frames; ++frame) {
    const std::size_t tick = frame / 4;
    FrameFactsOptions before, after;
    before.step = static_cast<float>(tick) * 1.5f;
    after.step = static_cast<float>(tick + 1) * 1.5f;
    const view::ViewFacts previous = makeFrameFacts(source, before);
    const view::ViewFacts current = makeFrameFacts(source, after);
    const float alpha = static_cast<float>(frame % 4) * 0.25f;
    auto built = render::buildFrame({previous, current, alpha, static_cast<std::uint32_t>(frame), layer}, history, settings, scene);
    if (!built.ok()) {
      std::fprintf(stderr, "kamatatool: frame %zu: %s\n", frame, built.error.c_str());
      return false;
    }
    const render::CommandStream& stream = built.value.stream;
    const std::uint64_t hash = render::hashCommandStream(stream);
    digest = core::mixValue(digest, hash);
    history = std::move(built.value.history);
    std::printf("frame %zu: hash %s, draws %s, transforms %zu\n", frame, core::toHex16(hash).c_str(), drawCounts(stream).c_str(), stream.transforms.size());
    if (frame == 0) {
      figures["frame0_hash"] = core::toHex16(hash);
      std::size_t all = 0;
      for (const auto& pass : stream.draws) all += pass.size();
      figures["frame0_draws"] = std::to_string(all);
    }
  }
  return true;
}

}  // namespace

int runFrameHash(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool frame-hash <disc: CHD or folder> [--course N] [--threads N] [--frames N] [--expect key=value]...\n";
  HashOptions options;
  if (!parseOptions(args, usage, options)) return kExitError;

  const auto loadStart = std::chrono::steady_clock::now();
  auto source = loadFrameSource(options.survey.disc, options.course, options.survey.threads);
  if (!source.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", source.error.c_str());
    return kExitError;
  }
  const auto prepareStart = std::chrono::steady_clock::now();
  auto scene = render::prepareScene(source.value.assets);
  const auto prepareEnd = std::chrono::steady_clock::now();
  if (!scene.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", scene.error.c_str());
    return kExitError;
  }
  Figures figures;
  describeScene(scene.value, figures);

  std::uint64_t digest = 0;
  const auto buildStart = std::chrono::steady_clock::now();
  if (!buildFrames(source.value, scene.value, options.frames, figures, digest)) return kExitError;
  const auto buildEnd = std::chrono::steady_clock::now();
  figures["stream_digest"] = core::toHex16(digest);
  std::printf("stream digest %s over %zu frames\n", figures["stream_digest"].c_str(), options.frames);
  const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
  std::printf("timing: lift and textures %.0f ms, prepare %.0f ms, build %.3f ms a frame\n", ms(loadStart, prepareStart), ms(prepareStart, prepareEnd),
              options.frames > 0 ? ms(buildStart, buildEnd) / static_cast<double>(options.frames) : 0.0);
  return options.survey.expectations.check(
      [&figures](const std::string& key) {
        const auto at = figures.find(key);
        return at == figures.end() ? std::string() : at->second;
      },
      kExitOk);
}

}  // namespace kamata::tool
