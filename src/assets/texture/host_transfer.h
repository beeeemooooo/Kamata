#pragma once
// The chip's image transfer from the host into local memory: the four registers that set it up (BITBLTBUF, TRXPOS, TRXREG,
// TRXDIR) and the image data that fills the rectangle, row after row (docs/formats/GS_IMAGE_MEMORY.md, 4). Only the direction the
// chains use is accepted; the others fail with their name.
#include <array>
#include <cstdint>
#include <span>

#include "assets/texture/gs_address.h"
#include "assets/texture/gs_image_memory.h"
#include "core/status.h"

namespace kamata::assets::gs {

// The rectangle the transfer registers name, as the registers say it and before the storage mode is looked at: the destination buffer's block and width, the mode's code, the rectangle's place and size.
// `parseTransferRectangle` refuses what no transfer can do (a buffer of width 0, a pixel order other than the plain one, an empty rectangle, a rectangle wider than its buffer). A reader that takes a
// transfer's data as it is sent, with no model of the chip's memory (the title's pictures), stops here.
struct TransferRectangle {
  std::uint32_t block = 0;        // the destination buffer, in blocks of 256 bytes
  std::uint32_t widthIn64 = 0;    // its width in units of 64 pixels
  std::uint32_t formatCode = 0;   // the storage mode's code (PSM)
  std::uint32_t x = 0, y = 0, width = 0, height = 0;
};
core::Outcome<TransferRectangle> parseTransferRectangle(std::uint64_t bitBltBuf, std::uint64_t trxPos, std::uint64_t trxReg);

// The same rectangle as a place in the chip's memory. `transferRequest` also refuses what the memory does not hold (a storage mode the chains do not use, an odd width for an indexed buffer);
// `parseTransferRequest` is the two steps. The host transfer and a reader of a chain's transfers share them.
struct TransferRequest {
  PixelBuffer buffer;
  std::uint32_t x = 0, y = 0, width = 0, height = 0;
};
core::Outcome<TransferRequest> transferRequest(const TransferRectangle& rectangle);
core::Outcome<TransferRequest> parseTransferRequest(std::uint64_t bitBltBuf, std::uint64_t trxPos, std::uint64_t trxReg);

class HostTransfer {
 public:
  static constexpr std::uint32_t kBitBltBuf = 0x50;
  static constexpr std::uint32_t kTrxPos = 0x51;
  static constexpr std::uint32_t kTrxReg = 0x52;
  static constexpr std::uint32_t kTrxDir = 0x53;

  explicit HostTransfer(ImageMemory& memory) : memory_(memory) {}

  static bool ownsRegister(std::uint32_t address) { return address >= kBitBltBuf && address <= kTrxDir; }
  // Setting TRXDIR to host-to-local starts a transfer from what the other registers hold; the other three only store.
  core::Status writeRegister(std::uint32_t address, std::uint64_t value);
  // The next quadwords of image data. Fails when no transfer is open or the data runs past the rectangle's last quadword; the
  // bytes of the last quadword after the rectangle's last pixel are padding and are dropped.
  core::Status imageData(std::span<const std::uint8_t> bytes);
  // A transfer that has not received all its pixels (checked at the end of a chain).
  bool inProgress() const { return remainingPixels_ > 0 || remainingPadding_ > 0; }

 private:
  core::Status start();
  void putPixel(std::uint32_t value);
  void flushRow();

  ImageMemory& memory_;
  std::uint64_t bitBltBuf_ = 0;
  std::uint64_t trxPos_ = 0;
  std::uint64_t trxReg_ = 0;

  PixelBuffer destination_;
  std::uint32_t originX_ = 0;
  std::uint32_t originY_ = 0;
  std::uint32_t width_ = 0;
  std::uint32_t x_ = 0;  // the next pixel's column, counted from the rectangle's left edge
  std::uint32_t y_ = 0;  // and row, from the top
  std::array<std::uint32_t, 256> batch_{};  // pixels received and not yet stored; always empty between calls of imageData
  std::size_t batched_ = 0;
  std::uint64_t remainingPixels_ = 0;
  std::uint64_t remainingPadding_ = 0;  // bytes of the last quadword after the last pixel
};

}  // namespace kamata::assets::gs
