#include "assets/texture/course_textures.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>

#include "assets/texture/chain_interpreter.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/course_texture_reader.h"
#include "core/fixed_split.h"

namespace kamata::assets {

// The one place that fills a CourseTextures (its members are private so that its keys stay sorted and in step with its textures).
class CourseTexturesBuilder {
 public:
  static CourseTextures make(std::vector<geometry::TextureKey> keys, std::vector<CourseTexture> textures) {
    CourseTextures out;
    out.keys_ = std::move(keys);
    out.textures_ = std::move(textures);
    return out;
  }
};

const CourseTexture* CourseTextures::find(const geometry::TextureKey& key) const {
  const auto at = std::lower_bound(keys_.begin(), keys_.end(), key);
  return at != keys_.end() && *at == key ? &textures_[static_cast<std::size_t>(at - keys_.begin())] : nullptr;
}

void CourseTextures::add(const geometry::TextureKey& key, CourseTexture texture) {
  const auto at = std::lower_bound(keys_.begin(), keys_.end(), key);
  const auto index = static_cast<std::size_t>(at - keys_.begin());
  if (at != keys_.end() && *at == key) {
    textures_[index] = std::move(texture);
    return;
  }
  keys_.insert(at, key);
  textures_.insert(textures_.begin() + static_cast<std::ptrdiff_t>(index), std::move(texture));
}

core::Outcome<gs::ImageMemory> composeCourseMemory(std::span<const std::span<const std::uint8_t>> chains, std::uint8_t fill, DirectCodes codes) {
  using Result = core::Outcome<gs::ImageMemory>;
  gs::ImageMemory memory(fill);
  gs::ChainInterpreter interpreter(memory);
  for (std::size_t i = 0; i < chains.size(); ++i) {
    const auto stream = extractChainGifStream(chains[i], codes);
    if (!stream.ok()) return Result::failure("chain " + std::to_string(i) + ": " + stream.error);
    const core::Status played = interpreter.play(stream.value);
    if (!played.ok()) return Result::failure("chain " + std::to_string(i) + ": " + played.error);
  }
  return Result::success(std::move(memory));
}

core::Outcome<CourseTextures> readCourseTextures(const gs::ImageMemory& memory, std::span<const geometry::TextureRequest> requests, unsigned threads) {
  using Result = core::Outcome<CourseTextures>;
  std::vector<geometry::TextureRequest> distinct(requests.begin(), requests.end());
  std::sort(distinct.begin(), distinct.end(), [](const geometry::TextureRequest& a, const geometry::TextureRequest& b) { return a.key < b.key; });
  std::size_t kept = 0;  // merges the requests of one key into the first of them
  for (std::size_t i = 0; i < distinct.size(); ++i) {
    if (kept > 0 && distinct[kept - 1].key == distinct[i].key) distinct[kept - 1].extraLevels = std::max(distinct[kept - 1].extraLevels, distinct[i].extraLevels);
    else distinct[kept++] = distinct[i];
  }
  distinct.resize(kept);

  std::vector<CourseTexture> textures(distinct.size());
  std::vector<std::uint64_t> weights(distinct.size());
  for (std::size_t i = 0; i < weights.size(); ++i) weights[i] = std::uint64_t{1} << (distinct[i].key.widthLog2 + distinct[i].key.heightLog2);
  std::vector<std::string> errors(distinct.size());  // the message of a key that failed; empty for the others
  core::runBlocks(core::splitByWeight(weights, core::partsFor(distinct.size(), threads)), [&](std::size_t, const core::IndexRange& block) {
    for (std::size_t i = block.begin; i < block.end; ++i) {
      auto texture = readCourseTexture(memory, distinct[i].key, distinct[i].extraLevels);
      if (texture.ok()) textures[i] = std::move(texture.value);
      else errors[i] = std::move(texture.error);
    }
  });
  for (std::size_t i = 0; i < errors.size(); ++i) {
    if (errors[i].empty()) continue;
    const geometry::TextureKey& key = distinct[i].key;
    char which[128];
    std::snprintf(which, sizeof which, "texture at block 0x%X (width %u, size %ux%u, palette 0x%X): ", key.base, key.bufferWidth, 1u << key.widthLog2, 1u << key.heightLog2, key.paletteBase);
    return Result::failure(which + errors[i]);
  }
  std::vector<geometry::TextureKey> keys;
  keys.reserve(distinct.size());
  for (const geometry::TextureRequest& request : distinct) keys.push_back(request.key);
  return Result::success(CourseTexturesBuilder::make(std::move(keys), std::move(textures)));
}

core::Outcome<CourseTextures> liftCourseTextures(std::span<const std::span<const std::uint8_t>> chains, std::span<const geometry::TextureRequest> requests, unsigned threads, DirectCodes codes) {
  auto memory = composeCourseMemory(chains, 0, codes);
  if (!memory.ok()) return core::Outcome<CourseTextures>::failure("course textures: " + memory.error);
  return readCourseTextures(memory.value, requests, threads);
}

}  // namespace kamata::assets
