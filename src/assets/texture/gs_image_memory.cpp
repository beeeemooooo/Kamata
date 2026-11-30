#include "assets/texture/gs_image_memory.h"

#include "core/contract.h"

namespace kamata::assets::gs {

namespace {

// What is read and written at a place, one type per mode: the one statement of how a pixel's bits lie in the bytes at its place, used by the single-pixel and the bulk forms alike.
struct Ct32Access {
  static std::uint32_t get(const std::uint8_t* bytes, std::uint32_t place) {
    const std::uint8_t* word = &bytes[std::size_t{place} * 4];
    return std::uint32_t{word[0]} | std::uint32_t{word[1]} << 8 | std::uint32_t{word[2]} << 16 | std::uint32_t{word[3]} << 24;
  }
  static void set(std::uint8_t* bytes, std::uint32_t place, std::uint32_t value) {
    std::uint8_t* word = &bytes[std::size_t{place} * 4];
    word[0] = static_cast<std::uint8_t>(value);
    word[1] = static_cast<std::uint8_t>(value >> 8);
    word[2] = static_cast<std::uint8_t>(value >> 16);
    word[3] = static_cast<std::uint8_t>(value >> 24);
  }
};
struct T8HAccess {
  static std::uint32_t get(const std::uint8_t* bytes, std::uint32_t place) { return bytes[std::size_t{place} * 4 + 3]; }
  static void set(std::uint8_t* bytes, std::uint32_t place, std::uint32_t value) { bytes[std::size_t{place} * 4 + 3] = static_cast<std::uint8_t>(value); }
};
struct T4HHAccess {
  static std::uint32_t get(const std::uint8_t* bytes, std::uint32_t place) { return bytes[std::size_t{place} * 4 + 3] >> 4; }
  static void set(std::uint8_t* bytes, std::uint32_t place, std::uint32_t value) {
    std::uint8_t& top = bytes[std::size_t{place} * 4 + 3];
    top = static_cast<std::uint8_t>((top & 0x0Fu) | ((value & 15u) << 4));
  }
};
struct T4HLAccess {
  static std::uint32_t get(const std::uint8_t* bytes, std::uint32_t place) { return bytes[std::size_t{place} * 4 + 3] & 15u; }
  static void set(std::uint8_t* bytes, std::uint32_t place, std::uint32_t value) {
    std::uint8_t& top = bytes[std::size_t{place} * 4 + 3];
    top = static_cast<std::uint8_t>((top & 0xF0u) | (value & 15u));
  }
};
struct T8Access {
  static std::uint32_t get(const std::uint8_t* bytes, std::uint32_t place) { return bytes[place]; }
  static void set(std::uint8_t* bytes, std::uint32_t place, std::uint32_t value) { bytes[place] = static_cast<std::uint8_t>(value); }
};
struct T4Access {
  static std::uint32_t get(const std::uint8_t* bytes, std::uint32_t place) { return (bytes[place >> 1] >> ((place & 1) * 4)) & 15u; }
  static void set(std::uint8_t* bytes, std::uint32_t place, std::uint32_t value) {
    std::uint8_t& byte = bytes[place >> 1];
    const unsigned shift = (place & 1) * 4;
    byte = static_cast<std::uint8_t>((byte & ~(15u << shift)) | ((value & 15u) << shift));
  }
};

// Calls `body(Access{})` with the access type of `format`.
template <class Body>
void withAccess(PixelFormat format, Body&& body) {
  switch (format) {
    case PixelFormat::Ct32: body(Ct32Access{}); return;
    case PixelFormat::T8H: body(T8HAccess{}); return;
    case PixelFormat::T4HH: body(T4HHAccess{}); return;
    case PixelFormat::T4HL: body(T4HLAccess{}); return;
    case PixelFormat::T8: body(T8Access{}); return;
    case PixelFormat::T4: body(T4Access{}); return;
  }
}

template <class Out>
void readRectInto(const std::vector<std::uint8_t>& memory, const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::span<Out> out) {
  if (out.size() != std::size_t{width} * height) core::contractViolation("ImageMemory::readRect: the output holds other than width * height values");
  withAccess(buffer.format, [&](auto access) {
    for (std::uint32_t row = 0; row < height; ++row) {
      const RowPlacer placer = rowPlacer(buffer, y + row);
      Out* dest = out.data() + std::size_t{row} * width;
      for (std::uint32_t i = 0; i < width; ++i) dest[i] = static_cast<Out>(access.get(memory.data(), placer(x + i)));
    }
  });
}

}  // namespace

std::uint32_t ImageMemory::read(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y) const {
  const std::uint32_t place = pixelPlace(buffer, x, y);
  std::uint32_t value = 0;
  withAccess(buffer.format, [&](auto access) { value = access.get(bytes_.data(), place); });
  return value;
}

void ImageMemory::write(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t value) {
  const std::uint32_t place = pixelPlace(buffer, x, y);
  withAccess(buffer.format, [&](auto access) { access.set(bytes_.data(), place, value); });
}

void ImageMemory::readRect(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::span<std::uint32_t> out) const {
  readRectInto(bytes_, buffer, x, y, width, height, out);
}

void ImageMemory::readRect(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::span<std::uint8_t> out) const {
  readRectInto(bytes_, buffer, x, y, width, height, out);
}

void ImageMemory::writeRow(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::span<const std::uint32_t> values) {
  withAccess(buffer.format, [&](auto access) {
    const RowPlacer placer = rowPlacer(buffer, y);
    for (std::size_t i = 0; i < values.size(); ++i) access.set(bytes_.data(), placer(x + static_cast<std::uint32_t>(i)), values[i]);
  });
}

void ImageMemory::fillRect(const PixelBuffer& buffer, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::uint32_t value) {
  withAccess(buffer.format, [&](auto access) {
    for (std::uint32_t row = 0; row < height; ++row) {
      const RowPlacer placer = rowPlacer(buffer, y + row);
      for (std::uint32_t i = 0; i < width; ++i) access.set(bytes_.data(), placer(x + i), value);
    }
  });
}

}  // namespace kamata::assets::gs
