#include "menu/trace_reader.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace kamata::menutest {

namespace {

class Cursor {
 public:
  Cursor(const std::vector<std::uint8_t>& data, std::size_t at) : data_(data), at_(at) {}
  bool has(std::size_t n) const { return at_ + n <= data_.size(); }
  std::uint8_t u8() { return data_[at_++]; }
  std::uint16_t u16() {
    const std::uint16_t v = static_cast<std::uint16_t>(data_[at_] | (data_[at_ + 1] << 8));
    at_ += 2;
    return v;
  }
  std::uint32_t u32() {
    std::uint32_t v;
    std::memcpy(&v, &data_[at_], 4);
    at_ += 4;
    return v;
  }
  const std::uint8_t* take(std::size_t n) {
    const std::uint8_t* p = &data_[at_];
    at_ += n;
    return p;
  }
  std::size_t at() const { return at_; }

 private:
  const std::vector<std::uint8_t>& data_;
  std::size_t at_;
};

}  // namespace

bool MenuTrace::open(const std::string& path, std::string& error) {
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
  if (got != data_.size() || data_.size() < 40 || std::memcmp(data_.data(), "KMTR", 4) != 0) {
    error = path + " is not a menu trace";
    return false;
  }
  Cursor c(data_, 4);
  version_ = c.u32();
  if (version_ != 1 && version_ != 2) {
    error = path + ": trace version is neither 1 nor 2";
    return false;
  }
  first_ = c.u32();
  last_ = c.u32();
  const std::uint32_t functionCount = c.u32();
  functions_.clear();
  for (std::uint32_t i = 0; i < functionCount; ++i) {
    if (!c.has(24)) {
      error = "truncated header";
      return false;
    }
    TraceFunction f;
    f.address = c.u32();
    f.kind = static_cast<char>(c.u8());
    f.ints = c.u8();
    f.floats = c.u8();
    f.stack = c.u8();
    const std::uint8_t* name = c.take(16);
    f.name.assign(reinterpret_cast<const char*>(name), strnlen(reinterpret_cast<const char*>(name), 16));
    if (version_ >= 2) {
      if (!c.has(2)) {
        error = "truncated header";
        return false;
      }
      f.returns = c.u8() != 0;
      const std::uint8_t pointers = c.u8();
      for (std::uint8_t k = 0; k < pointers; ++k) {
        if (!c.has(4)) {
          error = "truncated header";
          return false;
        }
        TracePointerRead r;
        r.arg = c.u8();
        r.mode = c.u8();
        r.length = c.u16();
        f.pointers.push_back(r);
      }
    }
    functions_.push_back(f);
  }
  const std::uint32_t wordCount = c.u32();
  wordAddresses_.clear();
  for (std::uint32_t i = 0; i < wordCount; ++i) wordAddresses_.push_back(c.u32());
  const std::uint32_t blockCount = c.u32();
  blockInfo_.clear();
  for (std::uint32_t i = 0; i < blockCount; ++i) {
    TraceBlockInfo b;
    b.address = c.u32();
    b.length = c.u32();
    if (version_ >= 2) b.indirect = (c.u32() & 1u) != 0;
    blockInfo_.push_back(b);
  }
  c.u32();   // randPointer
  c.u32();   // randStateOffset
  c.u32();   // randFunction
  chunk_ = c.u32();
  body_ = c.at();
  return true;
}

int MenuTrace::functionAt(std::uint32_t address) const {
  for (std::size_t i = 0; i < functions_.size(); ++i)
    if (functions_[i].address == address) return static_cast<int>(i);
  return -1;
}

int MenuTrace::wordIndex(std::uint32_t address) const {
  for (std::size_t i = 0; i < wordAddresses_.size(); ++i)
    if (wordAddresses_[i] == address) return static_cast<int>(i);
  return -1;
}

int MenuTrace::blockIndex(std::uint32_t address) const {
  for (std::size_t i = 0; i < blockInfo_.size(); ++i)
    if (blockInfo_[i].address == address) return static_cast<int>(i);
  return -1;
}

int MenuTrace::indirectBlockIndex(std::uint32_t address) const {
  for (std::size_t i = 0; i < blockInfo_.size(); ++i)
    if (blockInfo_[i].address == address && blockInfo_[i].indirect) return static_cast<int>(i);
  return -1;
}

bool MenuTrace::readSpan(std::uint32_t from, std::uint32_t to, std::vector<TraceTick>& out, Before& before, std::string& error) const {
  out.clear();
  before = Before{};
  std::vector<std::vector<std::uint8_t>> mem;
  for (const TraceBlockInfo& b : blockInfo_) mem.emplace_back(b.length, std::uint8_t{0});

  Cursor c(data_, body_);
  const std::size_t end = data_.size() - 9;   // the 0xFF record and its 64-bit hash
  std::vector<TraceCall> calls;
  std::vector<TraceDraw> draws;
  std::vector<TraceEvent> events;

  while (c.at() < end) {
    const std::uint8_t kind = c.u8();
    if (kind == 1) {
      if (!c.has(6)) break;
      TraceCall call;
      call.function = c.u8();
      call.flags = c.u8();
      call.returnAddress = c.u32();
      if (call.function >= functions_.size()) {
        error = "bad function index in the trace";
        return false;
      }
      const TraceFunction& f = functions_[call.function];
      for (int i = 0; i < f.ints; ++i) call.ints.push_back(c.u32());
      for (int i = 0; i < f.floats; ++i) call.floats.push_back(c.u32());
      for (int i = 0; i < f.stack; ++i) call.stack.push_back(c.u32());
      for (std::size_t k = 0; k < f.pointers.size(); ++k) {
        const std::uint16_t n = c.u16();
        const std::uint8_t* bytes = c.take(n);
        call.pointed.emplace_back(bytes, bytes + n);
      }
      if (f.returns) {
        call.hasReturn = true;
        call.v0 = c.u32();
        call.f0 = c.u32();
      }
      events.push_back(TraceEvent{false, static_cast<std::uint32_t>(calls.size())});
      calls.push_back(std::move(call));
    } else if (kind == 2) {
      c.u8();
      TraceDraw draw;
      const std::uint8_t flags = c.u8();
      (void)flags;
      draw.returnAddress = c.u32();
      draw.stateBefore = c.u32();
      events.push_back(TraceEvent{true, static_cast<std::uint32_t>(draws.size())});
      draws.push_back(draw);
    } else if (kind == 0x7E) {
      TraceTick tick;
      tick.counter = c.u32();
      for (std::size_t i = 0; i < wordAddresses_.size(); ++i) tick.words.push_back(c.u32());
      tick.randState = c.u32();
      tick.randDraws = c.u32();
      c.u32();   // events
      for (std::size_t b = 0; b < blockInfo_.size(); ++b) {
        const std::uint16_t count = c.u16();
        for (std::uint16_t k = 0; k < count; ++k) {
          const std::size_t offset = static_cast<std::size_t>(c.u16()) * chunk_;
          const std::size_t length = std::min<std::size_t>(chunk_, blockInfo_[b].length - offset);
          std::memcpy(&mem[b][offset], c.take(length), length);
        }
      }
      if (tick.counter < from) {
        for (const TraceCall& call : calls)
          if (functions_[call.function].kind == 'S') before.soundCalls.push_back(call);
        before.entry = tick;
        before.entry.blocks = mem;
        before.hasEntry = true;
      } else if (tick.counter <= to) {
        tick.calls = std::move(calls);
        tick.draws = std::move(draws);
        tick.events = std::move(events);
        tick.blocks = mem;
        out.push_back(std::move(tick));
      } else {
        return true;
      }
      calls.clear();
      draws.clear();
      events.clear();
    } else {
      error = "bad record in the trace";
      return false;
    }
  }
  return true;
}

}  // namespace kamata::menutest
