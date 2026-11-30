#include "tree_machine.h"

#include <cstring>

#include "oracle_import/oracle_tree.h"
#include "thunk.h"

void sub_002045E8_0x2045e8(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

namespace kamata::v1 {
namespace {

// Reads the register image field by field, in the order of ORACLE_TREE.md section 3.
class ImageCursor {
 public:
  explicit ImageCursor(std::span<const std::uint8_t> image) : image_(image) {}
  template <class T>
  void take(T& into) {
    std::memcpy(&into, image_.data() + pos_, sizeof into);
    pos_ += sizeof into;
  }
  std::size_t position() const { return pos_; }

 private:
  std::span<const std::uint8_t> image_;
  std::size_t pos_ = 0;
};

// Returns the number of bytes the image holds, which must be the size the oracle wrote.
std::size_t decodeRegisters(std::span<const std::uint8_t> image, R5900Context& c) {
  ImageCursor in(image);
  for (__m128i& r : c.r) in.take(r);
  in.take(c.hi);
  in.take(c.lo);
  in.take(c.hi1);
  in.take(c.lo1);
  std::uint32_t shift_amount;
  in.take(shift_amount);  // the generated code does not read it
  for (__m128& v : c.vu0_vf) in.take(v);
  for (std::uint16_t& v : c.vi) in.take(v);
  in.take(c.vu0_q);
  in.take(c.vu0_p);
  in.take(c.vu0_i);
  in.take(c.vu0_r);
  in.take(c.vu0_acc);
  in.take(c.vu0_status);
  in.take(c.vu0_mac_flags);
  in.take(c.vu0_clip_flags);
  for (std::uint32_t& v : c.cop2_ccr) in.take(v);
  for (float& v : c.f) in.take(v);
  in.take(c.fcr31);
  return in.position();
}

}  // namespace

TreeMachine::TreeMachine()
    : ram_(new std::uint8_t[kRamBytes]()), scratch_(new std::uint8_t[kScratchBytes]()) {
  runtime_.setScratchpad(scratch_.get());
  registerTree(runtime_);
}

TreeMachine::~TreeMachine() = default;

bool TreeMachine::loadEntry(std::span<const std::uint8_t> ram, std::span<const std::uint8_t> scratchpad,
                            std::span<const std::uint8_t> registers, const char** why) {
  if (ram.size() != kRamBytes || scratchpad.size() != kScratchBytes ||
      registers.size() != oracle_import::kTreeRegisterImageBytes) {
    *why = "an entry snapshot has the wrong size";
    return false;
  }
  std::memcpy(ram_.get(), ram.data(), kRamBytes);
  std::memcpy(scratch_.get(), scratchpad.data(), kScratchBytes);
  context_ = R5900Context{};
  if (decodeRegisters(registers, context_) != registers.size()) {
    *why = "the register image does not have the layout the decoder reads";
    return false;
  }
  entry_stack_pointer_ = GPR_U32(&context_, 29);
  runtime_.violations = {};
  return true;
}

unsigned TreeMachine::runTree() {
  const std::uint32_t caller = GPR_U32(&context_, 31);
  sub_002045E8_0x2045e8(ram_.get(), &context_, &runtime_);
  // A generated function that returns to a place inside itself leaves the program counter there and unwinds every frame;
  // the tree is finished when the control reaches the root's caller (assumed to be the return address the root was called
  // with, as the oracle's snapshot ends there). The dispatcher of the original resumes the function at that address; so does
  // this loop. A resume that goes nowhere (an unregistered address) is a violation, and so is a loop that does not end.
  constexpr unsigned kMaxResumes = 1000000;
  unsigned resumes = 0;
  while (context_.pc != caller && resumes < kMaxResumes && runtime_.violations.count == 0) {
    runtime_.lookupFunction(context_.pc)(ram_.get(), &context_, &runtime_);
    ++resumes;
  }
  if (context_.pc != caller && runtime_.violations.count == 0)
    runtime_.violation("the tree did not return to its caller within the resume limit", context_.pc);
  return runtime_.violations.count;
}

void TreeMachine::withCall(const std::function<void(Call&)>& use) {
  Call call(ram_.get(), &context_, &runtime_, 0);
  use(call);
}

std::int32_t TreeMachine::resultWord() const { return static_cast<std::int32_t>(GPR_U32(&context_, 2)); }
float TreeMachine::floatResult() const { return context_.f[0]; }

void TreeMachine::registerFunction(std::uint32_t address, RecompiledFunction function) { runtime_.registerFunction(address, function); }

unsigned TreeMachine::callFunction(std::uint32_t address, std::initializer_list<std::uint32_t> arguments) {
  Call call(ram_.get(), &context_, &runtime_, address);
  call.callWith(address, arguments);
  return runtime_.violations.count;
}

}  // namespace kamata::v1
