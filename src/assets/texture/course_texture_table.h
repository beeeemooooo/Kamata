#pragma once
// The textures of one course, by the key its draws name them with (docs/formats/COURSE_MODEL.md, 8): plain CPU data, with nothing of
// the graphics chip's memory in it (course_textures.h makes them from the course's chain).
#include <cstddef>
#include <utility>
#include <vector>

#include "assets/geometry/texture_key.h"
#include "assets/texture/cpu_texture.h"

namespace kamata::assets {

// A texture and its mip levels: levels[0] is the key's size, each next one half as wide and as high (down to one texel), the game's own
// pictures, not filtered from the first.
struct CourseTexture {
  std::vector<CpuTexture> levels;
};

// The textures of a course, one per distinct key, found by key.
class CourseTextures {
 public:
  CourseTextures() = default;

  // The texture `key` names, or null when it was not asked for.
  const CourseTexture* find(const geometry::TextureKey& key) const;

  std::size_t size() const { return keys_.size(); }
  // The keys in ascending order and their textures in the same order.
  const std::vector<geometry::TextureKey>& keys() const { return keys_; }
  const std::vector<CourseTexture>& textures() const { return textures_; }
  // `texture` under `key`, in the keys' order (it replaces the texture `key` had): a table made by hand (the tests'); `liftCourseTextures` makes the course's.
  void add(const geometry::TextureKey& key, CourseTexture texture);

 private:
  friend class CourseTexturesBuilder;
  std::vector<geometry::TextureKey> keys_;  // ascending, without repeats
  std::vector<CourseTexture> textures_;     // textures_[i] is the texture of keys_[i]
};

}  // namespace kamata::assets
