#include "menu/exe_image.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

#include "career/codec.h"

namespace kamata::menutest {

namespace {
std::uint32_t le32(const std::uint8_t* p) {
  std::uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
std::uint16_t le16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
}  // namespace

std::string ExeImage::pathFromEnvironment() {
  if (const char* exe = std::getenv("KAMATA_MENU_EXE")) return exe;
  if (const char* folder = std::getenv("KAMATA_DISC_FOLDER")) return std::string(folder) + "/SLUS_200.02";
  return {};
}

bool ExeImage::open(const std::string& path, std::string& error) {
  std::FILE* file = std::fopen(path.c_str(), "rb");
  if (!file) {
    error = "cannot open " + path;
    return false;
  }
  std::fseek(file, 0, SEEK_END);
  const long size = std::ftell(file);
  std::fseek(file, 0, SEEK_SET);
  data_.assign(static_cast<std::size_t>(size), 0);
  const std::size_t got = std::fread(data_.data(), 1, data_.size(), file);
  std::fclose(file);
  if (got != data_.size() || data_.size() < 0x34 || std::memcmp(data_.data(), "\x7f" "ELF", 4) != 0) {
    error = path + " is not an ELF file";
    return false;
  }
  const std::uint32_t programHeaders = le32(&data_[0x1C]);
  const std::uint16_t entrySize = le16(&data_[0x2A]);
  const std::uint16_t count = le16(&data_[0x2C]);
  segments_.clear();
  for (std::uint16_t i = 0; i < count; ++i) {
    const std::size_t at = programHeaders + static_cast<std::size_t>(i) * entrySize;
    if (at + 32 > data_.size()) break;
    if (le32(&data_[at]) != 1) continue;   // PT_LOAD
    Segment s;
    s.offset = le32(&data_[at + 4]);
    s.address = le32(&data_[at + 8]);
    s.fileSize = le32(&data_[at + 16]);
    segments_.push_back(s);
  }
  if (segments_.empty()) {
    error = path + " has no loadable segment";
    return false;
  }
  return true;
}

const std::uint8_t* ExeImage::at(std::uint32_t address, std::uint32_t length) const {
  for (const Segment& s : segments_)
    if (address >= s.address && static_cast<std::uint64_t>(address) + length <= static_cast<std::uint64_t>(s.address) + s.fileSize) return &data_[s.offset + (address - s.address)];
  return nullptr;
}

bool ExeImage::readable(std::uint32_t address, std::uint32_t length) const { return at(address, length) != nullptr; }
std::uint8_t ExeImage::u8(std::uint32_t address) const {
  const std::uint8_t* p = at(address, 1);
  if (!p) ++misses_;
  return p ? *p : 0;
}
std::uint16_t ExeImage::u16(std::uint32_t address) const {
  const std::uint8_t* p = at(address, 2);
  if (!p) ++misses_;
  return p ? le16(p) : 0;
}
std::uint32_t ExeImage::u32(std::uint32_t address) const {
  const std::uint8_t* p = at(address, 4);
  if (!p) ++misses_;
  return p ? le32(p) : 0;
}
float ExeImage::f32(std::uint32_t address) const {
  const std::uint32_t bits = u32(address);
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

namespace {

// A small interpreter of the game's integer instructions (MIPS III as the console's CPU runs them) over the executable and a private RAM, enough to run the new-record initialiser `0x27A3E8` once: the
// initialiser takes its values from tables, from constants the compiler built out of immediates in the code and from fixed stores, and the only way that reads all three from the user's executable (and writes none of
// them in Kamata's source) is to execute the code. Only the test module has it; production's reader is the assets lane's (docs/status/k8/requests/k3-record-defaults.md). An instruction it does not know is an
// error naming the address, never a silent guess.
class Interpreter {
 public:
  explicit Interpreter(const ExeImage& exe) : exe_(exe) {}

  // The guest's own store (it marks the byte as written); `seed8` is the caller's set-up before the run (not a write of the code).
  void poke8(std::uint32_t address, std::uint8_t value) {
    ram_[address] = value;
    written_.insert(address);
  }
  void seed8(std::uint32_t address, std::uint8_t value) { ram_[address] = value; }
  bool wasWritten(std::uint32_t address) const { return written_.count(address) != 0; }
  std::uint8_t peek8(std::uint32_t address) const {
    const auto found = ram_.find(address);
    if (found != ram_.end()) return found->second;
    return exe_.readable(address, 1) ? exe_.u8(address) : 0;
  }

  // The straight-line prefix of the function at `entry`: executes until the first branch or jump, an instruction it does not know, or a bound. Registers start at zero (a spilled return address is then a zero
  // byte, not a label). What it stored is read back with `storedRuns`.
  void prefix(std::uint32_t entry) {
    constexpr std::uint32_t kStackTop = 0x01FF0000;
    r_.fill(0);
    r_[29] = kStackTop;
    pc_ = entry;
    lenient_ = true;   // the floating-point unit is not modelled: a store of a float register stores zero, its loads and arithmetic are skipped
    for (int executed = 0; executed < 600 && exe_.readable(pc_, 4); ++executed) {
      const std::uint32_t i = exe_.u32(pc_), op = i >> 26, fn = i & 63;
      const bool control = (op >= 1 && op <= 7) || (op >= 20 && op <= 23) || (op == 0 && (fn == 8 || fn == 9));
      if (control) break;
      bool taken = false, likely = false;
      std::uint32_t target = 0;
      std::string ignored;
      if (!execute(i, taken, target, likely, ignored)) break;
      pc_ += 4;
    }
    lenient_ = false;
  }

  // The maximal runs of nonzero bytes among the bytes the code stored, in ascending address order, as strings: the labels a function builds on its stack from constants.
  std::vector<std::string> storedRuns(std::uint32_t first = 0x01FF0000u - 0x2000u, std::uint32_t last = 0x01FF0000u) const {
    std::vector<std::uint32_t> addresses;
    for (const std::uint32_t a : written_)
      if (a >= first && a < last) addresses.push_back(a);   // by default the stack frame only: a store to a global (a counter) is not a label
    std::sort(addresses.begin(), addresses.end());
    std::vector<std::string> runs;
    std::string current;
    std::uint32_t previous = 0;
    for (const std::uint32_t a : addresses) {
      const std::uint8_t b = peek8(a);
      if (!current.empty() && (a != previous + 1 || b == 0)) {
        runs.push_back(current);
        current.clear();
      }
      if (b != 0) current.push_back(static_cast<char>(b));
      previous = a;
    }
    if (!current.empty()) runs.push_back(current);
    return runs;
  }

  // The stack offset of each of `storedRuns`' runs (K8 U4): the labels' distances on the stack, which the test module compares with the oracle's stack addresses of the drawn labels.
  std::vector<std::uint32_t> storedRunStarts(std::uint32_t first = 0x01FF0000u - 0x2000u, std::uint32_t last = 0x01FF0000u) const {
    std::vector<std::uint32_t> addresses;
    for (const std::uint32_t a : written_)
      if (a >= first && a < last) addresses.push_back(a);
    std::sort(addresses.begin(), addresses.end());
    std::vector<std::uint32_t> starts;
    bool inRun = false;
    std::uint32_t previous = 0;
    for (const std::uint32_t a : addresses) {
      const std::uint8_t b = peek8(a);
      if (inRun && (a != previous + 1 || b == 0)) inRun = false;
      if (b != 0 && !inRun) {
        starts.push_back(a);
        inRun = true;
      }
      previous = a;
    }
    return starts;
  }

  // Runs the function at `entry` until it returns; false with `error` set when it cannot.
  bool call(std::uint32_t entry, std::string& error) {
    constexpr std::uint32_t kReturnTrap = 0xFFFF0000, kStackTop = 0x01FF0000, kFormattedCopy = 0x2D6430;
    r_.fill(0);
    r_[29] = kStackTop;
    r_[31] = kReturnTrap;
    pc_ = entry;
    for (std::uint64_t executed = 0; executed < 4'000'000; ++executed) {
      if (pc_ == kReturnTrap) return true;
      if (!exe_.readable(pc_, 4)) return fail(error, "the code ran outside the image at ");
      bool taken = false;
      std::uint32_t target = 0;
      bool likelySkip = false;
      if (!execute(exe_.u32(pc_), taken, target, likelySkip, error)) return false;
      if (taken || likelySkip) {   // a branch or jump: run the delay slot (not after a branch-likely that falls through), then go
        if (!likelySkip) {
          const std::uint32_t slot = pc_ + 4;
          bool t2 = false, s2 = false;
          std::uint32_t target2 = 0;
          pc_ = slot;
          if (!exe_.readable(slot, 4)) return fail(error, "the delay slot is outside the image at ");
          if (!execute(exe_.u32(slot), t2, target2, s2, error)) return false;
          if (taken && target == kFormattedCopy) {   // the C library's formatted copy is native: its arguments were set up by the delay slot
            if (!formattedCopy(error)) return false;
            pc_ = static_cast<std::uint32_t>(r_[31]);
          } else {
            pc_ = taken ? target : slot + 4;
          }
        } else {
          pc_ += 8;
        }
      } else {
        pc_ += 4;
      }
    }
    error = "the initialiser did not return";
    return false;
  }

 private:
  bool fail(std::string& error, const char* what) {
    char text[96];
    std::snprintf(text, sizeof text, "%s0x%X", what, pc_);
    error = text;
    return false;
  }
  std::uint64_t read(std::uint32_t address, int bytes) const {
    std::uint64_t value = 0;
    for (int i = 0; i < bytes; ++i) value |= static_cast<std::uint64_t>(peek8(address + static_cast<std::uint32_t>(i))) << (8 * i);
    return value;
  }
  void write(std::uint32_t address, std::uint64_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) poke8(address + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(value >> (8 * i)));
  }
  static std::uint64_t sext32(std::uint32_t v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(v))); }
  std::uint8_t byteOf(std::uint64_t reg, int index) const { return static_cast<std::uint8_t>(reg >> (8 * index)); }

  // The shared C library's formatted copy (`0x2D6430(dst, format)`) with a plain format: copies it, and refuses a conversion (the initialiser passes none).
  bool formattedCopy(std::string& error) {
    const std::uint32_t dst = static_cast<std::uint32_t>(r_[4]);
    std::uint32_t src = static_cast<std::uint32_t>(r_[5]);
    std::uint32_t length = 0;
    for (;; ++src, ++length) {
      const std::uint8_t c = peek8(src);
      if (c == '%') return fail(error, "a format with a conversion at call from ");
      poke8(dst + length, c);
      if (c == 0) break;
    }
    r_[2] = length;
    return true;
  }

  bool execute(std::uint32_t i, bool& taken, std::uint32_t& target, bool& likelySkip, std::string& error) {
    const std::uint32_t op = i >> 26, rs = (i >> 21) & 31, rt = (i >> 16) & 31, rd = (i >> 11) & 31, sa = (i >> 6) & 31, fn = i & 63;
    const std::int64_t imm = static_cast<std::int16_t>(i & 0xFFFF);
    const std::uint32_t uimm = i & 0xFFFF;
    const std::uint32_t branchTarget = pc_ + 4 + static_cast<std::uint32_t>(imm * 4);
    auto branch = [&](bool condition, bool likely) {
      if (condition) {
        taken = true;
        target = branchTarget;
      } else if (likely) {
        likelySkip = true;
      }
    };
    const std::int64_t s = static_cast<std::int64_t>(r_[rs]), t = static_cast<std::int64_t>(r_[rt]);
    const std::uint32_t address = static_cast<std::uint32_t>(r_[rs] + static_cast<std::uint64_t>(imm));
    auto setT = [&](std::uint64_t v) { if (rt) r_[rt] = v; };
    auto setD = [&](std::uint64_t v) { if (rd) r_[rd] = v; };
    switch (op) {
      case 0:
        switch (fn) {
          case 0: setD(sext32(static_cast<std::uint32_t>(r_[rt]) << sa)); return true;
          case 2: setD(sext32(static_cast<std::uint32_t>(r_[rt]) >> sa)); return true;
          case 3: setD(sext32(static_cast<std::uint32_t>(static_cast<std::int32_t>(r_[rt]) >> sa))); return true;
          case 4: setD(sext32(static_cast<std::uint32_t>(r_[rt]) << (r_[rs] & 31))); return true;
          case 6: setD(sext32(static_cast<std::uint32_t>(r_[rt]) >> (r_[rs] & 31))); return true;
          case 7: setD(sext32(static_cast<std::uint32_t>(static_cast<std::int32_t>(r_[rt]) >> (r_[rs] & 31)))); return true;
          case 8: taken = true; target = static_cast<std::uint32_t>(r_[rs]); return true;
          case 9: taken = true; target = static_cast<std::uint32_t>(r_[rs]); setD(pc_ + 8); return true;
          case 10: if (r_[rt] == 0) setD(r_[rs]); return true;
          case 11: if (r_[rt] != 0) setD(r_[rs]); return true;
          case 16: setD(hi_); return true;
          case 17: hi_ = r_[rs]; return true;
          case 18: setD(lo_); return true;
          case 19: lo_ = r_[rs]; return true;
          case 20: setD(r_[rt] << (r_[rs] & 63)); return true;
          case 22: setD(r_[rt] >> (r_[rs] & 63)); return true;
          case 23: setD(static_cast<std::uint64_t>(t >> (r_[rs] & 63))); return true;
          case 24: {   // mult (the console's form also writes rd)
            const std::int64_t p = static_cast<std::int64_t>(static_cast<std::int32_t>(r_[rs])) * static_cast<std::int32_t>(r_[rt]);
            lo_ = sext32(static_cast<std::uint32_t>(p));
            hi_ = sext32(static_cast<std::uint32_t>(p >> 32));
            setD(lo_);
            return true;
          }
          case 25: {
            const std::uint64_t p = static_cast<std::uint64_t>(static_cast<std::uint32_t>(r_[rs])) * static_cast<std::uint32_t>(r_[rt]);
            lo_ = sext32(static_cast<std::uint32_t>(p));
            hi_ = sext32(static_cast<std::uint32_t>(p >> 32));
            setD(lo_);
            return true;
          }
          case 26: {
            const std::int32_t a = static_cast<std::int32_t>(r_[rs]), b = static_cast<std::int32_t>(r_[rt]);
            if (b != 0 && !(a == INT32_MIN && b == -1)) {
              lo_ = sext32(static_cast<std::uint32_t>(a / b));
              hi_ = sext32(static_cast<std::uint32_t>(a % b));
            }
            return true;
          }
          case 27: {
            const std::uint32_t a = static_cast<std::uint32_t>(r_[rs]), b = static_cast<std::uint32_t>(r_[rt]);
            if (b != 0) {
              lo_ = sext32(a / b);
              hi_ = sext32(a % b);
            }
            return true;
          }
          case 32: case 33: setD(sext32(static_cast<std::uint32_t>(r_[rs] + r_[rt]))); return true;
          case 34: case 35: setD(sext32(static_cast<std::uint32_t>(r_[rs] - r_[rt]))); return true;
          case 36: setD(r_[rs] & r_[rt]); return true;
          case 37: setD(r_[rs] | r_[rt]); return true;
          case 38: setD(r_[rs] ^ r_[rt]); return true;
          case 39: setD(~(r_[rs] | r_[rt])); return true;
          case 42: setD(s < t ? 1 : 0); return true;
          case 43: setD(r_[rs] < r_[rt] ? 1 : 0); return true;
          case 44: case 45: setD(r_[rs] + r_[rt]); return true;
          case 46: case 47: setD(r_[rs] - r_[rt]); return true;
          case 56: setD(r_[rt] << sa); return true;
          case 58: setD(r_[rt] >> sa); return true;
          case 59: setD(static_cast<std::uint64_t>(t >> sa)); return true;
          case 60: setD(r_[rt] << (sa + 32)); return true;
          case 62: setD(r_[rt] >> (sa + 32)); return true;
          case 63: setD(static_cast<std::uint64_t>(t >> (sa + 32))); return true;
          default: return fail(error, "unknown SPECIAL instruction at ");
        }
      case 1:
        switch (rt) {
          case 0: branch(s < 0, false); return true;
          case 1: branch(s >= 0, false); return true;
          case 2: branch(s < 0, true); return true;
          case 3: branch(s >= 0, true); return true;
          default: return fail(error, "unknown REGIMM instruction at ");
        }
      case 28:   // the console's multimedia group: the second multiplier pipe (mult1, multu1, div1, divu1 and their moves), which the compiler uses for the same arithmetic
        switch (fn) {
          case 0x00: case 0x01: case 0x20: case 0x21: {   // madd, maddu, madd1, maddu1: the accumulator (hi:lo, 32 bits each) plus the product; rd gets the new low word
            const bool second = fn >= 0x20, unsignedMul = (fn & 1) != 0;
            std::uint64_t& hi = second ? hi1_ : hi_;
            std::uint64_t& lo = second ? lo1_ : lo_;
            const std::uint64_t accumulator = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(hi)) << 32) | static_cast<std::uint32_t>(lo);
            const std::uint64_t product = unsignedMul ? static_cast<std::uint64_t>(static_cast<std::uint32_t>(r_[rs])) * static_cast<std::uint32_t>(r_[rt])
                                                      : static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(r_[rs])) * static_cast<std::int32_t>(r_[rt]));
            const std::uint64_t sum = accumulator + product;
            lo = sext32(static_cast<std::uint32_t>(sum));
            hi = sext32(static_cast<std::uint32_t>(sum >> 32));
            setD(lo);
            return true;
          }
          case 0x10: setD(hi1_); return true;
          case 0x11: hi1_ = r_[rs]; return true;
          case 0x12: setD(lo1_); return true;
          case 0x13: lo1_ = r_[rs]; return true;
          case 0x18: {
            const std::int64_t p = static_cast<std::int64_t>(static_cast<std::int32_t>(r_[rs])) * static_cast<std::int32_t>(r_[rt]);
            lo1_ = sext32(static_cast<std::uint32_t>(p));
            hi1_ = sext32(static_cast<std::uint32_t>(p >> 32));
            setD(lo1_);
            return true;
          }
          case 0x19: {
            const std::uint64_t p = static_cast<std::uint64_t>(static_cast<std::uint32_t>(r_[rs])) * static_cast<std::uint32_t>(r_[rt]);
            lo1_ = sext32(static_cast<std::uint32_t>(p));
            hi1_ = sext32(static_cast<std::uint32_t>(p >> 32));
            setD(lo1_);
            return true;
          }
          case 0x1A: {
            const std::int32_t a = static_cast<std::int32_t>(r_[rs]), b = static_cast<std::int32_t>(r_[rt]);
            if (b != 0 && !(a == INT32_MIN && b == -1)) {
              lo1_ = sext32(static_cast<std::uint32_t>(a / b));
              hi1_ = sext32(static_cast<std::uint32_t>(a % b));
            }
            return true;
          }
          case 0x1B: {
            const std::uint32_t a = static_cast<std::uint32_t>(r_[rs]), b = static_cast<std::uint32_t>(r_[rt]);
            if (b != 0) {
              lo1_ = sext32(a / b);
              hi1_ = sext32(a % b);
            }
            return true;
          }
          default: return fail(error, "unknown MMI instruction at ");
        }
      case 2: taken = true; target = (pc_ & 0xF0000000u) | ((i & 0x03FFFFFFu) << 2); return true;
      case 3:
        taken = true;
        target = (pc_ & 0xF0000000u) | ((i & 0x03FFFFFFu) << 2);
        r_[31] = pc_ + 8;
        return true;
      case 4: branch(r_[rs] == r_[rt], false); return true;
      case 5: branch(r_[rs] != r_[rt], false); return true;
      case 6: branch(s <= 0, false); return true;
      case 7: branch(s > 0, false); return true;
      case 8: case 9: setT(sext32(static_cast<std::uint32_t>(r_[rs] + static_cast<std::uint64_t>(imm)))); return true;
      case 10: setT(s < imm ? 1 : 0); return true;
      case 11: setT(r_[rs] < static_cast<std::uint64_t>(imm) ? 1 : 0); return true;
      case 12: setT(r_[rs] & uimm); return true;
      case 13: setT(r_[rs] | uimm); return true;
      case 14: setT(r_[rs] ^ uimm); return true;
      case 15: setT(sext32(uimm << 16)); return true;
      case 20: branch(r_[rs] == r_[rt], true); return true;
      case 21: branch(r_[rs] != r_[rt], true); return true;
      case 22: branch(s <= 0, true); return true;
      case 23: branch(s > 0, true); return true;
      case 24: case 25: setT(r_[rs] + static_cast<std::uint64_t>(imm)); return true;
      case 26: {   // ldl
        const std::uint32_t n = address & 7;
        for (std::uint32_t k = 0; k <= n; ++k) r_[rt] = (r_[rt] & ~(0xFFull << (8 * (7 - k)))) | (static_cast<std::uint64_t>(peek8(address - k)) << (8 * (7 - k)));
        return true;
      }
      case 27: {   // ldr
        const std::uint32_t n = address & 7;
        for (std::uint32_t k = 0; k <= 7 - n; ++k) r_[rt] = (r_[rt] & ~(0xFFull << (8 * k))) | (static_cast<std::uint64_t>(peek8(address + k)) << (8 * k));
        return true;
      }
      case 32: setT(static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int8_t>(read(address, 1))))); return true;
      case 33: setT(static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int16_t>(read(address, 2))))); return true;
      case 34: {   // lwl
        const std::uint32_t n = address & 3;
        std::uint32_t word = static_cast<std::uint32_t>(r_[rt]);
        for (std::uint32_t k = 0; k <= n; ++k) word = (word & ~(0xFFu << (8 * (3 - k)))) | (static_cast<std::uint32_t>(peek8(address - k)) << (8 * (3 - k)));
        setT(sext32(word));
        return true;
      }
      case 35: setT(sext32(static_cast<std::uint32_t>(read(address, 4)))); return true;
      case 36: setT(read(address, 1)); return true;
      case 37: setT(read(address, 2)); return true;
      case 38: {   // lwr
        const std::uint32_t n = address & 3;
        std::uint32_t word = static_cast<std::uint32_t>(r_[rt]);
        for (std::uint32_t k = 0; k <= 3 - n; ++k) word = (word & ~(0xFFu << (8 * k))) | (static_cast<std::uint32_t>(peek8(address + k)) << (8 * k));
        if (n == 0) setT(sext32(word));
        else if (rt) r_[rt] = (r_[rt] & 0xFFFFFFFF00000000ull) | word;
        return true;
      }
      case 39: setT(read(address, 4)); return true;
      case 40: write(address, r_[rt], 1); return true;
      case 41: write(address, r_[rt], 2); return true;
      case 42: {   // swl
        const std::uint32_t n = address & 3;
        for (std::uint32_t k = 0; k <= n; ++k) poke8(address - k, byteOf(r_[rt], static_cast<int>(3 - k)));
        return true;
      }
      case 43: write(address, r_[rt], 4); return true;
      case 44: {   // sdl
        const std::uint32_t n = address & 7;
        for (std::uint32_t k = 0; k <= n; ++k) poke8(address - k, byteOf(r_[rt], static_cast<int>(7 - k)));
        return true;
      }
      case 45: {   // sdr
        const std::uint32_t n = address & 7;
        for (std::uint32_t k = 0; k <= 7 - n; ++k) poke8(address + k, byteOf(r_[rt], static_cast<int>(k)));
        return true;
      }
      case 46: {   // swr
        const std::uint32_t n = address & 3;
        for (std::uint32_t k = 0; k <= 3 - n; ++k) poke8(address + k, byteOf(r_[rt], static_cast<int>(k)));
        return true;
      }
      // The console's 128-bit load and store: the registers here are 64 bits wide, which is enough for the spills of the compiler's own (the upper half of a spilled register is never read back by this code).
      case 30: setT(read(address & ~15u, 8)); return true;
      case 31:
        if ((address & ~15u) < 0x01FF0000u - 0x2000u || (address & ~15u) >= 0x01FF0000u) return fail(error, "a 128-bit store outside the stack at ");   // only spills are modelled
        write(address & ~15u, r_[rt], 8);
        write((address & ~15u) + 8, 0, 8);
        return true;
      case 17: if (lenient_) return true; return fail(error, "unknown instruction at ");   // the floating-point unit
      case 49: if (lenient_) return true; return fail(error, "unknown instruction at ");   // lwc1
      case 57:                                                                              // swc1
        if (lenient_) {
          write(address, 0, 4);
          return true;
        }
        return fail(error, "unknown instruction at ");
      case 55: setT(read(address, 8)); return true;
      case 63: write(address, r_[rt], 8); return true;
      default: return fail(error, "unknown instruction at ");
    }
  }

  const ExeImage& exe_;
  std::array<std::uint64_t, 32> r_{};
  std::uint64_t hi_ = 0, lo_ = 0, hi1_ = 0, lo1_ = 0;
  std::uint32_t pc_ = 0;
  std::unordered_map<std::uint32_t, std::uint8_t> ram_;
  std::unordered_set<std::uint32_t> written_;
  bool lenient_ = false;
};

}  // namespace

std::vector<std::string> readInlineLabels(const ExeImage& exe, std::uint32_t function) {
  Interpreter cpu(exe);
  cpu.prefix(function);
  return cpu.storedRuns();
}

std::vector<std::uint32_t> readInlineLabelOffsets(const ExeImage& exe, std::uint32_t function) {
  Interpreter cpu(exe);
  cpu.prefix(function);
  return cpu.storedRunStarts();
}

std::vector<std::string> readBufferLabels(const ExeImage& exe, std::uint32_t entry) {
  constexpr std::uint32_t kFormatBuffer = 0x1E2F550, kFormatBufferEnd = kFormatBuffer + 0x100;
  Interpreter cpu(exe);
  cpu.prefix(entry);
  return cpu.storedRuns(kFormatBuffer, kFormatBufferEnd);
}

bool runRecordInitialiser(const ExeImage& exe, const std::array<std::uint8_t, career::kSlotSize>& previous, int difficulty, std::array<std::uint8_t, career::kSlotSize>& slot,
                          std::array<std::uint8_t, career::kSlotSize>& written, std::string& error) {
  constexpr std::uint32_t kInitialiser = 0x27A3E8, kSlot = 0x1E2D160, kDifficultyAddress = 0x1E2D17D;
  Interpreter cpu(exe);
  for (std::size_t i = 0; i < previous.size(); ++i) cpu.seed8(kSlot + static_cast<std::uint32_t>(i), previous[i]);
  cpu.seed8(kDifficultyAddress, static_cast<std::uint8_t>(difficulty));
  if (!cpu.call(kInitialiser, error)) return false;
  for (std::size_t i = 0; i < slot.size(); ++i) {
    const std::uint32_t address = kSlot + static_cast<std::uint32_t>(i);
    slot[i] = cpu.peek8(address);
    written[i] = cpu.wasWritten(address) ? 1 : 0;
  }
  return true;
}

bool readRecordDefaults(const ExeImage& exe, career::RecordDefaults& out, std::string& error) {
  constexpr std::uint32_t kInitialiser = 0x27A3E8, kSlot = 0x1E2D160, kDifficultyAddress = 0x1E2D17D;
  for (std::size_t difficulty = 0; difficulty < career::kDifficultyCount; ++difficulty) {
    Interpreter cpu(exe);
    cpu.seed8(kDifficultyAddress, static_cast<std::uint8_t>(difficulty));
    if (!cpu.call(kInitialiser, error)) return false;
    std::array<std::uint8_t, career::kSlotSize> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
      const std::uint32_t address = kSlot + static_cast<std::uint32_t>(i);
      bytes[i] = cpu.peek8(address);
      out.written[difficulty][i] = cpu.wasWritten(address) ? 1 : 0;
    }
    out.templates[difficulty] = career::decode_record(bytes);
  }
  return true;
}

// The tables the screens read from the executable (docs/status/k8/requests/u1a-names-tables.md): the name entry's keyboard grid, default names and colour presets, the status report's car table and spinner, by
// address (the record defaults are read by readRecordDefaults).
ui::menu::kit::ext::exe::ExeTables readExeTables(const ExeImage& exe) {
  constexpr std::uint32_t kKeyboard = 0x32E680, kDefaultTeam = 0x32E6F8, kDefaultDriver = 0x32E708, kPresets = 0x3055F8;
  ui::menu::kit::ext::exe::ExeTables tables;
  tables.image = &exe;   // the image itself: the runner's tables are read through it by address (MenuKit::exeWord and its siblings); the caller keeps `exe` alive
  for (std::size_t i = 0; i < tables.keyboard.size(); ++i) tables.keyboard[i] = exe.u8(kKeyboard + static_cast<std::uint32_t>(i));
  const auto readName = [&](std::uint32_t at, auto& out) {   // the string with its terminator, the rest zero
    bool ended = false;
    for (std::size_t i = 0; i < out.size(); ++i) {
      const std::uint8_t c = ended ? 0 : exe.u8(at + static_cast<std::uint32_t>(i));
      out[i] = c;
      if (c == 0) ended = true;
    }
  };
  readName(kDefaultTeam, tables.defaultTeamName);
  readName(kDefaultDriver, tables.defaultDriverName);
  for (std::size_t preset = 0; preset < tables.teamPresets.size(); ++preset)
    for (std::size_t i = 0; i < 12; ++i) tables.teamPresets[preset][i] = exe.u8(kPresets + static_cast<std::uint32_t>(preset * 12 + i));
  constexpr std::uint32_t kCarTable = 0x304A48, kSpinner = 0x333D28;
  for (std::size_t row = 0; row < tables.carRows.size(); ++row)
    for (std::size_t column = 0; column < 3; ++column) tables.carRows[row][column] = exe.u16(kCarTable + static_cast<std::uint32_t>(row * 12 + column * 2));
  for (std::size_t i = 0; i < tables.statusSpinner.size(); ++i) tables.statusSpinner[i] = exe.u8(kSpinner + static_cast<std::uint32_t>(i));
  auto defaults = std::make_shared<career::RecordDefaults>();
  std::string error;
  if (readRecordDefaults(exe, *defaults, error)) tables.recordDefaults = std::move(defaults);
  else std::fprintf(stderr, "readRecordDefaults: %s\n", error.c_str());
  return tables;
}

}  // namespace kamata::menutest
