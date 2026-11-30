#pragma once
// A thunk binds a port to the generated calling convention: it reads the arguments from the guest registers and the
// records from guest memory, calls the port (a function of values, in src), and writes the results back. It is the only
// place that knows the guest addresses and registers of a call (docs/behaviour/simstate.md 1.4). The same thunk is used
// twice: in V0 beside the generated function it replaces (tests/v1/v0_ports.cpp) and in V1 in place of it, in the tree
// (tests/v1/CMakeLists.txt makes an alias with the generated function's name).
#include <bit>
#include <cstdint>
#include <cstring>

#include "core/vec4.h"
#include "access_trace.h"
#include "denormal_count.h"
#include "ps2_runtime.h"

namespace kamata::v1 {

// What the adapter of a callee that was tail-called returns to a stage: the callee's result is in the result register, not here (simstate.md 7.3.1 f).
struct TailCalled {};

class Call {
 public:
  // `function` is the address of the function the thunk is for (the tree's aliases pass it; the access census keys on it).
  Call(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime, std::uint32_t function = 0)
      : rdram_(rdram), ctx_(ctx), runtime_(runtime), entry_(ctx->pc), function_(function) {}

  // The address the function was entered at: a generated function that holds several functions switches on it.
  std::uint32_t entry() const { return entry_; }
  std::uint32_t function() const { return function_; }

  // a0 to a3 (registers 4 to 7), the low 32 bits.
  std::uint32_t argument(unsigned n) const { return GPR_U32(ctx_, 4 + n); }
  // The whole 64-bit register, for arguments the original compares as 64 bits.
  std::uint64_t argument64(unsigned n) const { return GPR_U64(ctx_, 4 + n); }
  // The floating-point argument or result registers.
  float floatRegister(unsigned n) const { return ctx_->f[n]; }
  void setFloatRegister(unsigned n, float value) { ctx_->f[n] = value; }

  // The global pointer (register 28): the game's data section is addressed relative to it.
  std::uint32_t globalPointer() const { return GPR_U32(ctx_, 28); }

  // Single fields of a record, at an address in guest memory.
  float readFloat(std::uint32_t address) {
    traceAccess(function_, address, AccessKind::Float, false);
    return std::bit_cast<float>(runtime_->guestLoad<std::uint32_t>(rdram_, address));
  }
  std::uint32_t readU32(std::uint32_t address) {
    traceAccess(function_, address, AccessKind::U32, false);
    return runtime_->guestLoad<std::uint32_t>(rdram_, address);
  }
  std::int32_t readS32(std::uint32_t address) { return static_cast<std::int32_t>(readU32(address)); }
  std::uint8_t readU8(std::uint32_t address) {
    traceAccess(function_, address, AccessKind::U8, false);
    return runtime_->guestLoad<std::uint8_t>(rdram_, address);
  }
  std::int8_t readS8(std::uint32_t address) {
    traceAccess(function_, address, AccessKind::S8, false);
    return static_cast<std::int8_t>(runtime_->guestLoad<std::uint8_t>(rdram_, address));
  }
  std::uint16_t readU16(std::uint32_t address) {
    traceAccess(function_, address, AccessKind::U16, false);
    return runtime_->guestLoad<std::uint16_t>(rdram_, address);
  }
  void writeU8(std::uint32_t address, std::uint8_t value) {
    traceAccess(function_, address, AccessKind::U8, true);
    runtime_->guestStore<std::uint8_t>(rdram_, address, value);
  }
  void writeU16(std::uint32_t address, std::uint16_t value) {
    traceAccess(function_, address, AccessKind::U16, true);
    runtime_->guestStore<std::uint16_t>(rdram_, address, value);
  }
  void writeU32(std::uint32_t address, std::uint32_t value) {
    traceAccess(function_, address, AccessKind::U32, true);
    runtime_->guestStore<std::uint32_t>(rdram_, address, value);
  }
  void writeFloat(std::uint32_t address, float value) {
    traceAccess(function_, address, AccessKind::Float, true);
    countDenormal(value);
    runtime_->guestStore<std::uint32_t>(rdram_, address, std::bit_cast<std::uint32_t>(value));
  }

  // Whole records: 16 bytes for a vector, 64 for a matrix, 16-byte aligned like the quadword access they replace.
  core::Vec4 readVec4(std::uint32_t address) {
    traceAccess(function_, address, AccessKind::Vec4, false);
    return load<core::Vec4>(address);
  }
  core::Mat4 readMat4(std::uint32_t address) {
    traceAccess(function_, address, AccessKind::Mat4, false);
    return load<core::Mat4>(address);
  }
  void writeVec4(std::uint32_t address, const core::Vec4& v) {
    traceAccess(function_, address, AccessKind::Vec4, true);
    for (const float lane : {v.x, v.y, v.z, v.w}) countDenormal(lane);
    store(address, v);
  }
  void writeMat4(std::uint32_t address, const core::Mat4& m) {
    traceAccess(function_, address, AccessKind::Mat4, true);
    store(address, m);
  }
  // A quadword copied as it is, the original's lq and sq: no lane is looked at, so no denormal is counted.
  void copyQuad(std::uint32_t destination, std::uint32_t source) {
    traceAccess(function_, source, AccessKind::Quad, false);
    traceAccess(function_, destination, AccessKind::Quad, true);
    runtime_->guestStore<__m128i>(rdram_, destination, runtime_->guestLoad<__m128i>(rdram_, source));
  }

  // The whole 64-bit result register (v0), for a double.
  void setResult64(std::uint64_t value) { SET_GPR_U64(ctx_, 2, value); }

  // The integer result register (v0), sign-extended.
  void setResult(std::int32_t value) { SET_GPR_S32(ctx_, 2, value); }

  // The original raised an exception (a break, a divide by zero): the layer counts it as a violation, as for the generated code.
  void trap(const char* what) { runtime_->violation(what, ctx_->pc); }

  // The original ends by jumping to the entry of another function, or by calling it and then only restoring its frame and returning
  // (0x20AD40, 0x20AD90): either way it returns to our caller. The target runs through the registry, as the generated code does. (The
  // saved ra the callee finds on the stack differs from the original's, in dead stack.)
  // The target may return to the dispatcher with a resume address in pc (formats/ORACLE_TREE.md 1a), so finish() leaves pc alone.
  void tailCall(std::uint32_t address) {
    ctx_->pc = address;
    runtime_->lookupFunction(address)(rdram_, ctx_, runtime_);
    tailCalled_ = true;
  }

  bool tailCalled() const { return tailCalled_; }

  // A function that glues others together (a long sequence of calls with a few decisions between them) keeps its own frame in guest
  // memory, as the original did, so that the functions it calls cannot overwrite what it passes them by address.
  std::uint32_t stackPointer() const { return GPR_U32(ctx_, 29); }
  void pushFrame(std::uint32_t bytes) { SET_GPR_U32(ctx_, 29, stackPointer() - bytes); }
  void popFrame(std::uint32_t bytes) { SET_GPR_U32(ctx_, 29, stackPointer() + bytes); }
  void setArgument(unsigned n, std::uint32_t value) {
    if (n >= 8) trap("a call has eight argument registers");
    else SET_GPR_U32(ctx_, 4 + n, value);
  }
  // The integer result of the function called last (v0).
  std::int32_t result() const { return static_cast<std::int32_t>(GPR_U32(ctx_, 2)); }

  // A call of another function of the tree through the registry, as the generated code makes one: the arguments are in the registers
  // already, the result is in v0 or f0 afterwards. The registers the callee must keep (ra among them) are the callee's business; ra is
  // restored here. The callee may return to the dispatcher with a resume address in pc, which is run on (formats/ORACLE_TREE.md 1a).
  void call(std::uint32_t address) {
    // Where a callee returns to; no function starts there. It replaces the real return address, so the saved-ra slots in the frames of the
    // callees differ from the original's: the comparers ignore the dead stack below sp.
    constexpr std::uint32_t kReturnMarker = 0x20FFF8;
    constexpr unsigned kMaxResumes = 64;
    const std::uint32_t savedReturn = GPR_U32(ctx_, 31);
    SET_GPR_U32(ctx_, 31, kReturnMarker);
    ctx_->pc = address;
    runtime_->lookupFunction(address)(rdram_, ctx_, runtime_);
    if (ctx_->pc == address) ctx_->pc = kReturnMarker;  // the generated code takes a callee that leaves pc where it was as returned
    for (unsigned resumes = 0; resumes < kMaxResumes && ctx_->pc != kReturnMarker; ++resumes)
      runtime_->lookupFunction(ctx_->pc)(rdram_, ctx_, runtime_);
    if (ctx_->pc != kReturnMarker) trap("a called function did not return");
    SET_GPR_U32(ctx_, 31, savedReturn);
  }

  // `call` with a0 to t3 set from `arguments` first (the others are left as they are); the result is the v0 the callee leaves.
  std::int32_t callWith(std::uint32_t address, std::initializer_list<std::uint32_t> arguments = {}) {
    unsigned n = 0;
    for (const std::uint32_t value : arguments) setArgument(n++, value);
    call(address);
    return result();
  }

  // The return jump the generated function ends with.
  void finish() {
    if (!tailCalled_) ctx_->pc = GPR_U32(ctx_, 31);
  }

 private:
  template <class T>
  T load(std::uint32_t address) {
    T value;
    for (std::uint32_t offset = 0; offset < sizeof(T); offset += 16) {
      const __m128i quad = runtime_->guestLoad<__m128i>(rdram_, address + offset);
      std::memcpy(reinterpret_cast<std::uint8_t*>(&value) + offset, &quad, 16);
    }
    return value;
  }
  template <class T>
  void store(std::uint32_t address, const T& value) {
    for (std::uint32_t offset = 0; offset < sizeof(T); offset += 16) {
      __m128i quad;
      std::memcpy(&quad, reinterpret_cast<const std::uint8_t*>(&value) + offset, 16);
      runtime_->guestStore<__m128i>(rdram_, address + offset, quad);
    }
  }

  std::uint8_t* rdram_;
  R5900Context* ctx_;
  PS2Runtime* runtime_;
  std::uint32_t entry_;
  std::uint32_t function_;
  bool tailCalled_ = false;
};

// One thunk per ported function: thunk_<address>. Declared where it is defined (tests/v1/thunks) and listed by the build.
using Thunk = void (*)(Call&);

// A frame of `bytes` on the guest stack for the length of a scope: the locals a function passes by address, below the caller's sp and
// above the frames of the functions it calls.
class Frame {
 public:
  Frame(Call& call, std::uint32_t bytes) : call_(call), bytes_(bytes) {
    call_.pushFrame(bytes_);
    base_ = call_.stackPointer();
  }
  ~Frame() { call_.popFrame(bytes_); }
  Frame(const Frame&) = delete;
  Frame& operator=(const Frame&) = delete;
  std::uint32_t base() const { return base_; }

 private:
  Call& call_;
  std::uint32_t bytes_;
  std::uint32_t base_ = 0;
};

}  // namespace kamata::v1
