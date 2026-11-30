#include "assets/texture/host_transfer.h"

#include <string>

#include "core/hash.h"

namespace kamata::assets::gs {

namespace {

constexpr std::uint32_t kDirectionHostToLocal = 0;
constexpr std::uint32_t kDirectionOff = 3;

}  // namespace

core::Status HostTransfer::writeRegister(std::uint32_t address, std::uint64_t value) {
  switch (address) {
    case kBitBltBuf: bitBltBuf_ = value; return core::done();
    case kTrxPos: trxPos_ = value; return core::done();
    case kTrxReg: trxReg_ = value; return core::done();
    case kTrxDir: {
      const std::uint32_t direction = static_cast<std::uint32_t>(value & 3);
      if (direction == kDirectionOff) return core::done();
      if (direction != kDirectionHostToLocal) return core::failed("image transfer: direction " + std::to_string(direction) + " (only host to local is supported)");
      return start();
    }
    default: return core::failed("image transfer: no register at 0x" + core::toHexNumber(address));
  }
}

core::Outcome<TransferRectangle> parseTransferRectangle(std::uint64_t bitBltBuf, std::uint64_t trxPos, std::uint64_t trxReg) {
  using Result = core::Outcome<TransferRectangle>;
  TransferRectangle r;
  r.formatCode = static_cast<std::uint32_t>((bitBltBuf >> 56) & 63);
  r.block = static_cast<std::uint32_t>((bitBltBuf >> 32) & 0x3FFF);
  r.widthIn64 = static_cast<std::uint32_t>((bitBltBuf >> 48) & 63);
  if (r.widthIn64 == 0) return Result::failure("image transfer: a destination buffer of width 0");

  r.x = static_cast<std::uint32_t>((trxPos >> 32) & 0x7FF);
  r.y = static_cast<std::uint32_t>((trxPos >> 48) & 0x7FF);
  const std::uint32_t order = static_cast<std::uint32_t>((trxPos >> 59) & 3);
  if (order != 0) return Result::failure("image transfer: pixel order " + std::to_string(order) + " (only left to right, top to bottom is supported)");

  r.width = static_cast<std::uint32_t>(trxReg & 0xFFF);
  r.height = static_cast<std::uint32_t>((trxReg >> 32) & 0xFFF);
  if (r.width == 0 || r.height == 0) return Result::failure("image transfer: an empty rectangle");
  if (std::uint64_t{r.x} + r.width > std::uint64_t{r.widthIn64} * 64) return Result::failure("image transfer: the rectangle reaches past the width of its destination buffer");
  return Result::success(r);
}

core::Outcome<TransferRequest> transferRequest(const TransferRectangle& rectangle) {
  using Result = core::Outcome<TransferRequest>;
  const std::optional<PixelFormat> format = formatFromCode(rectangle.formatCode);
  if (!format) return Result::failure("image transfer: pixel storage mode " + std::to_string(rectangle.formatCode) + " is not one the chains use (0, 19, 20, 27, 36, 44)");
  if (!usesWordPlaces(*format) && rectangle.widthIn64 % 2 != 0) return Result::failure("image transfer: an indexed destination with an odd buffer width");
  TransferRequest request;
  request.buffer = {rectangle.block, rectangle.widthIn64, *format};
  request.x = rectangle.x;
  request.y = rectangle.y;
  request.width = rectangle.width;
  request.height = rectangle.height;
  return Result::success(request);
}

core::Outcome<TransferRequest> parseTransferRequest(std::uint64_t bitBltBuf, std::uint64_t trxPos, std::uint64_t trxReg) {
  const auto rectangle = parseTransferRectangle(bitBltBuf, trxPos, trxReg);
  if (!rectangle.ok()) return core::Outcome<TransferRequest>::failure(rectangle.error);
  return transferRequest(rectangle.value);
}

core::Status HostTransfer::start() {
  if (inProgress()) return core::failed("image transfer: a new transfer starts before the last one received all its data");
  const auto request = parseTransferRequest(bitBltBuf_, trxPos_, trxReg_);
  if (!request.ok()) return core::failed(request.error);
  destination_ = request.value.buffer;
  originX_ = request.value.x;
  originY_ = request.value.y;
  width_ = request.value.width;
  x_ = 0;
  y_ = 0;
  remainingPixels_ = std::uint64_t{width_} * request.value.height;
  const std::uint64_t payloadBytes = (remainingPixels_ * bitsPerPixel(destination_.format) + 7) / 8;
  remainingPadding_ = (payloadBytes + 15) / 16 * 16 - payloadBytes;
  return core::done();
}

// The pixels go to memory a piece of a row at a time: flushRow stores the `batched_` pixels that end just before column x_ of the current row.
void HostTransfer::putPixel(std::uint32_t value) {
  batch_[batched_++] = value;
  --remainingPixels_;
  ++x_;
  if (x_ == width_ || batched_ == batch_.size()) flushRow();
  if (x_ == width_) {
    x_ = 0;
    ++y_;
  }
}

void HostTransfer::flushRow() {
  memory_.writeRow(destination_, originX_ + x_ - static_cast<std::uint32_t>(batched_), originY_ + y_, std::span<const std::uint32_t>(batch_.data(), batched_));
  batched_ = 0;
}

core::Status HostTransfer::imageData(std::span<const std::uint8_t> bytes) {
  if (!inProgress()) return core::failed("image transfer: image data with no transfer open");
  std::size_t at = 0;
  const PixelFormat format = destination_.format;
  while (at < bytes.size() && remainingPixels_ > 0) {
    switch (format) {
      case PixelFormat::Ct32: {
        if (bytes.size() - at < 4) {
          flushRow();
          return core::failed("image transfer: data ends inside a pixel");
        }
        putPixel(std::uint32_t{bytes[at]} | std::uint32_t{bytes[at + 1]} << 8 | std::uint32_t{bytes[at + 2]} << 16 | std::uint32_t{bytes[at + 3]} << 24);
        at += 4;
        break;
      }
      case PixelFormat::T8H:
      case PixelFormat::T8: putPixel(bytes[at++]); break;
      case PixelFormat::T4HH:
      case PixelFormat::T4HL:
      case PixelFormat::T4: {
        putPixel(bytes[at] & 15u);
        if (remainingPixels_ > 0) putPixel(bytes[at] >> 4);
        ++at;
        break;
      }
    }
  }
  flushRow();
  const std::size_t extra = bytes.size() - at;
  if (extra > remainingPadding_) return core::failed("image transfer: " + std::to_string(extra) + " bytes of image data past the rectangle");
  remainingPadding_ -= extra;
  return core::done();
}

}  // namespace kamata::assets::gs
