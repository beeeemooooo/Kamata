#pragma once
// The image transfers of a run of packets, read from its register writes (docs/formats/GS_IMAGE_MEMORY.md, 4): each transfer's rectangle as `parseTransferRectangle` gives it and, when asked, the bytes
// the image packets after it carry. One reader for every walker of a run that needs to know what was sent where (the Namco logo's chains, which are also played into a memory; the title's pictures,
// which are taken as they are sent).
#include <cstdint>
#include <span>
#include <vector>

#include "assets/texture/gif_stream.h"
#include "assets/texture/host_transfer.h"
#include "core/status.h"

namespace kamata::assets::gs {

struct LoggedTransfer {
  TransferRectangle rectangle;
  std::vector<std::uint8_t> data;   // the image data sent after it, padding included; empty when the log does not keep data
};

class TransferLog final : public GifSink {
 public:
  enum class Data : std::uint8_t { Dropped, Kept };
  explicit TransferLog(Data data) : data_(data) {}

  core::Status writeRegister(std::uint32_t address, std::uint64_t value) override;
  core::Status imageData(std::span<const std::uint8_t> bytes) override;

  const std::vector<LoggedTransfer>& transfers() const { return transfers_; }

 private:
  Data data_;
  std::vector<LoggedTransfer> transfers_;
  std::uint64_t bitBltBuf_ = 0, trxPos_ = 0, trxReg_ = 0;
};

}  // namespace kamata::assets::gs
