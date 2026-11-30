#include "assets/title_words.h"

namespace kamata::assets {

core::Outcome<TitleWords> readTitleWords(const ExecutableImage& image, const ReleaseInfo& release) {
  ImageReader reader(image);
  TitleWords out;
  for (std::uint32_t i = 0; i < out.spriteTable.size(); ++i) {
    const std::uint32_t at = release.title.spriteTable + 8 * i;
    out.spriteTable[i] = static_cast<std::uint64_t>(reader.u32(at)) | (static_cast<std::uint64_t>(reader.u32(at + 4)) << 32);
  }
  for (std::uint32_t i = 0; i < out.spriteDelay.size(); ++i) out.spriteDelay[i] = static_cast<std::int16_t>(reader.u16(release.title.spriteDelay + 2 * i));
  if (!reader.status().ok()) return core::Outcome<TitleWords>::failure(reader.status().error);
  for (std::uint32_t i = 0; i < out.spriteDelay.size(); ++i) {
    if (out.spriteDelay[i] < 0 || (i > 0 && out.spriteDelay[i] < out.spriteDelay[i - 1])) return core::Outcome<TitleWords>::failure("the title's sprite delays do not grow from one sprite to the next");
  }
  return core::Outcome<TitleWords>::success(out);
}

}  // namespace kamata::assets
