#include "assets/file_system.h"

namespace kamata::assets {

core::Outcome<std::uint64_t> fileSizeOf(FileSystem& files, std::string_view path) {
  using Result = core::Outcome<std::uint64_t>;
  const auto info = files.stat(path);
  if (!info.ok()) return Result::failure(info.error);
  if (!info.value) return Result::failure("'" + std::string(path) + "' is not there");
  if (info.value->isDirectory) return Result::failure("'" + std::string(path) + "' is a directory");
  return Result::success(info.value->size);
}

core::Status readExactly(FileSystem& files, std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out) {
  const auto got = files.read(path, offset, out);
  if (!got.ok()) return core::failed(got.error);
  if (got.value != out.size()) {
    return core::failed("'" + std::string(path) + "' ends " + std::to_string(out.size() - got.value) + " byte(s) short of a read of " +
                        std::to_string(out.size()) + " at offset " + std::to_string(offset));
  }
  return core::done();
}

core::Outcome<std::vector<std::uint8_t>> readWholeFile(FileSystem& files, std::string_view path) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  const auto size = fileSizeOf(files, path);
  if (!size.ok()) return Result::failure(size.error);
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size.value));
  const core::Status read = readExactly(files, path, 0, bytes);
  if (!read.ok()) return Result::failure(read.error);
  return Result::success(std::move(bytes));
}

}  // namespace kamata::assets
