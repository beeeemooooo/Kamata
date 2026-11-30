#include "file_io.h"

#include <fstream>
#include <iterator>
#include <utility>

namespace kamata::tool {

core::Outcome<std::vector<std::uint8_t>> readFile(const std::string& path) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  std::ifstream in(path, std::ios::binary);
  if (!in) return Result::failure(path + ": cannot open");
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (in.bad()) return Result::failure(path + ": read error");
  return Result::success(std::move(bytes));
}

core::Outcome<std::size_t> writeFile(const std::string& path, const std::vector<std::uint8_t>& bytes) {
  using Result = core::Outcome<std::size_t>;
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return Result::failure(path + ": cannot create");
  out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (!out) return Result::failure(path + ": write error");
  return Result::success(bytes.size());
}

}  // namespace kamata::tool
