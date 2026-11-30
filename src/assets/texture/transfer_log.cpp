#include "assets/texture/transfer_log.h"

namespace kamata::assets::gs {

core::Status TransferLog::writeRegister(std::uint32_t address, std::uint64_t value) {
  switch (address) {
    case HostTransfer::kBitBltBuf: bitBltBuf_ = value; break;
    case HostTransfer::kTrxPos: trxPos_ = value; break;
    case HostTransfer::kTrxReg: trxReg_ = value; break;
    case HostTransfer::kTrxDir: {
      if ((value & 3) != 0) return core::failed("a transfer that is not from the host to the chip");
      const auto rectangle = parseTransferRectangle(bitBltBuf_, trxPos_, trxReg_);
      if (!rectangle.ok()) return core::failed(rectangle.error);
      transfers_.push_back({rectangle.value, {}});
      break;
    }
    default: break;   // the other registers are not a transfer's
  }
  return core::done();
}

core::Status TransferLog::imageData(std::span<const std::uint8_t> bytes) {
  if (data_ == Data::Dropped) return core::done();
  if (transfers_.empty()) return core::failed("image data before any transfer");
  std::vector<std::uint8_t>& data = transfers_.back().data;
  data.insert(data.end(), bytes.begin(), bytes.end());
  return core::done();
}

}  // namespace kamata::assets::gs
