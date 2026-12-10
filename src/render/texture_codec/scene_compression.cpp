#include "render/texture_codec/scene_compression.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace kamata::render {
namespace {

// `job(i)` for every i below `count`, on up to `workers` threads (this one among them); the first exception any job throws stops the others at their next item and is rethrown here.
template <typename Job>
void runOnThreads(std::size_t count, unsigned workers, const Job& job) {
  std::atomic<std::size_t> next{0};
  std::mutex failed;
  std::exception_ptr failure;
  const auto work = [&] {
    try {
      for (std::size_t i = next++; i < count; i = next++) job(i);
    } catch (...) {
      const std::lock_guard lock(failed);
      if (!failure) failure = std::current_exception();
      next = count;
    }
  };
  std::vector<std::thread> threads;
  try {
    for (unsigned w = 1; w < std::max(1u, workers); ++w) threads.emplace_back(work);
  } catch (const std::system_error&) {   // no more threads now: the ones made and this one do the rest
  }
  work();
  for (std::thread& thread : threads) thread.join();
  if (failure) std::rethrow_exception(failure);
}

// The encoder's share of the pass (`compressSceneTextures`): `forEncoder`'s textures, a chunk of `chunkBytes` at a time, the next chunk encoding while the workers make this one's textures;
// the processor's `compressTexture` (`encodeHere`) for a chunk the encoder failed and every chunk after it. `loadDone` at the end, however it ends.
template <typename EncodeHere>
void encodeOnEncoder(Scene& scene, const std::vector<std::size_t>& forEncoder, unsigned workers, TextureEncoder* encoder, std::uint64_t chunkBytes, const EncodeHere& encodeHere,
                     SceneCompressionStats& stats) {
  // Told when the load is done however it ends (its device's memory is not kept for the run's frames).
  struct LoadDone {
    TextureEncoder* encoder;
    ~LoadDone() {
      try {
        encoder->loadDone();
      } catch (...) {
      }
    }
  } loadDone{encoder};
  std::atomic<std::size_t> onEncoder{0};
  // The chunks: [first, last) of `forEncoder` and their levels, in order.
  struct Chunk {
    std::size_t first = 0, last = 0;
    std::vector<const SceneTextureLevel*> levels;
  };
  std::vector<Chunk> chunks;
  for (std::size_t first = 0; first < forEncoder.size();) {
    Chunk& chunk = chunks.emplace_back();
    chunk.first = chunk.last = first;
    std::uint64_t bytes = 0;
    while (chunk.last < forEncoder.size() && (chunk.last == first || bytes + textureBytes(scene.textures[forEncoder[chunk.last]]) <= chunkBytes)) {
      const SceneTexture& texture = scene.textures[forEncoder[chunk.last]];
      bytes += textureBytes(texture);
      for (const SceneTextureLevel& level : texture.levels) chunk.levels.push_back(&level);
      ++chunk.last;
    }
    first = chunk.last;
  }
  // The encoder's call for a chunk, on a thread of its own: the next chunk encodes while the workers finish this one (`compressedFrom`: a tenth of the Deck's encode). Its textures are not the
  // ones being replaced. Empty blocks and a reason when it threw.
  struct Encoded {
    std::vector<std::vector<std::uint8_t>> blocks;
    std::string failure;
  };
  const auto encode = [&](const Chunk& chunk) {
    Encoded result;
    try {
      result.blocks = encoder->encodeColour(chunk.levels);
      if (result.blocks.size() != chunk.levels.size()) throw std::runtime_error("the encoder gave another number of levels than it was given");
    } catch (const std::exception& e) {
      result.failure = e.what();
      result.blocks.clear();
    }
    return result;
  };
  Encoded current = encode(chunks[0]);
  for (std::size_t c = 0; c < chunks.size(); ++c) {
    if (!current.failure.empty()) stats.encoderFailure = current.failure;   // this chunk and the rest are encoded here
    Encoded next;
    std::thread ahead;
    struct Join {
      std::thread& thread;
      ~Join() {
        if (thread.joinable()) thread.join();   // (before `next` and the chunks go, whatever ends the step)
      }
    } join{ahead};
    if (c + 1 < chunks.size() && stats.encoderFailure.empty()) {
      try {
        ahead = std::thread([&] { next = encode(chunks[c + 1]); });
      } catch (const std::system_error&) {   // no thread now: the next chunk is encoded after this one
      }
    }
    const Chunk& chunk = chunks[c];
    std::vector<std::size_t> firstLevel(chunk.last - chunk.first + 1, 0);
    for (std::size_t i = chunk.first; i < chunk.last; ++i) firstLevel[i - chunk.first + 1] = firstLevel[i - chunk.first] + scene.textures[forEncoder[i]].levels.size();
    runOnThreads(chunk.last - chunk.first, workers, [&](std::size_t i) {
      SceneTexture& texture = scene.textures[forEncoder[chunk.first + i]];
      if (current.blocks.empty()) {
        encodeHere(texture);
        return;
      }
      std::vector<std::vector<std::uint8_t>> colour(std::make_move_iterator(current.blocks.begin() + static_cast<std::ptrdiff_t>(firstLevel[i])),
                                                    std::make_move_iterator(current.blocks.begin() + static_cast<std::ptrdiff_t>(firstLevel[i + 1])));
      texture = compressedFrom(texture, std::move(colour));
      ++onEncoder;
    });
    if (ahead.joinable()) ahead.join();
    else if (c + 1 < chunks.size() && stats.encoderFailure.empty()) next = encode(chunks[c + 1]);
    current = std::move(next);
  }
  stats.onEncoder = onEncoder;
}

}  // namespace

SceneCompressionStats compressSceneTextures(Scene& scene, const TextureCodecOptions& options, unsigned workers, TextureEncoder* encoder, std::uint64_t chunkBytes) {
  SceneCompressionStats stats;
  std::vector<std::size_t> chosen;   // the compressible textures, in the scene's order
  for (std::size_t t = 0; t < scene.textures.size(); ++t) {
    stats.bytesBefore += textureBytes(scene.textures[t]);
    if (compressible(scene.textures[t])) chosen.push_back(t);
  }
  // Each texture is one worker's: replaced in place, so that the scene never holds a texture twice over (a race's RGBA8 and all of its compressed copy at once).
  const auto encodeHere = [&](SceneTexture& texture) { texture = compressTexture(texture, options); };
  // The encoder's textures: every level within its limit (`TextureEncoder::maxLevelBlocks`); the others, and every one without an encoder, on the processor first.
  std::vector<std::size_t> forEncoder, here;
  for (const std::size_t t : chosen) {
    bool fits = encoder != nullptr;
    for (const SceneTextureLevel& level : scene.textures[t].levels) fits = fits && std::uint64_t{(level.width + 3) / 4} * ((level.height + 3) / 4) <= encoder->maxLevelBlocks();
    (fits ? forEncoder : here).push_back(t);
  }
  runOnThreads(here.size(), workers, [&](std::size_t i) { encodeHere(scene.textures[here[i]]); });
  if (!forEncoder.empty()) encodeOnEncoder(scene, forEncoder, workers, encoder, chunkBytes, encodeHere, stats);
  stats.compressed = chosen.size();
  stats.kept = scene.textures.size() - stats.compressed;
  for (const SceneTexture& texture : scene.textures) stats.bytesAfter += textureBytes(texture);
  return stats;
}

}  // namespace kamata::render
