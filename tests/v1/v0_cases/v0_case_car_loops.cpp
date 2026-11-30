// V0 cases of the loops over the cars (sim/car_sound_loops.h, docs/behaviour/car-sound.md 1 and 2, slice Q3d-1): the first two cars' sound for a view (0x29E8C8) and the others' (0x29ED90).
// The functions the loops call to make a car's sound (the hearing, the engine, the effects) are recorders on both sides (car_loop_recorders.h): the loops are compared by what they ask
// of them, in what order, and by what they write to the records; the stops they call (the body's, the wind's, the engines', the handles') run as the generated functions do, over
// handles the case puts in the sound tables.
#include "car_loop_recorders.h"
#include "car_sound_support.h"
#include "tree_machine.h"
#include "v0_case.h"

namespace kamata::v1::v0case {

namespace {

constexpr std::uint32_t kEffectRegion = 0x1D9C108u, kEffectRegionBytes = 0x630u, kSoundTablesRegion = 0x1D72340u, kSoundTablesRegionBytes = 0x1A80u;
constexpr std::uint32_t kRecordRegion = 0x1E36820u, kRecordRegionBytes = 0xC30u, kListeners = 0x1E37370u, kListenerBytes = 0x70u, kModeByte = 0x1E37440u, kEffectsOffByte = 0x1E373D0u;
constexpr std::uint32_t kEngineSlotsAt = 0x1D9A948u, kEngineCarBytes = 0x98u, kEngineListenerBytes = 0xBE0u, kEngineSlotsRegionBytes = 2u * kEngineListenerBytes;
constexpr std::uint32_t kBodyHandles = 0x1D9C218u, kWindHandles = 0x1D9C498u, kSurfaceWords = 0x1D9C4E8u, kSurfaceHandles = 0x1D9C588u, kRideWords = 0x1D9C128u;

void handleFixup(Side& side, Rng& rng, std::uint32_t address) {
  soundHandleFixup(side, rng, address, rng.below(kSoundVoiceCount), rng.below(8) != 0, rng.below(4) != 0, rng.below(5) != 0);
}

void setVector(Side& side, std::uint32_t at, float x, float y, float z) {
  setFloat(side, at, x);
  setFloat(side, at + 4, y);
  setFloat(side, at + 8, z);
  setFloat(side, at + 12, 1.0f);
}

// The answers of the recorders: for each call the hearing's, its coincidence and the tail it writes into the record.
void callResults(Side& side, Rng& rng) {
  side.mem.write32(kCallLog, 0);
  side.mem.write32(kCallLog + 4u, 0);
  for (std::uint32_t n = 0; n < kCallEntries; ++n) {
    const std::uint32_t at = kCallResults + kCallResultBytes * n;
    side.mem.write32(at, rng.below(3) == 0 ? 1u : 0u);
    side.mem.write32(at + 4, rng.below(4) == 0 ? rng.u32() : 0x100u + rng.below(0x4000));
    setFloat(side, at + 8, rng.below(2) == 0 ? within(rng, 0.0f, 390.0f) : within(rng, 0.0f, 900.0f));
    side.mem.write32(at + 12, rng.below(4) == 0 ? rng.u32() : rng.below(256));
    setFloat(side, at + 16, within(rng, -30.0f, 120.0f));
    setFloat(side, at + 20, within(rng, -3.2f, 3.2f));
    setFloat(side, at + 24, within(rng, -30.0f, 30.0f));
  }
}

void engineRecords(Side& side, Rng& rng, std::uint32_t car) {
  for (std::uint32_t listener = 0; listener < 2; ++listener) {
    const std::uint32_t at = kEngineSlotsAt + car * kEngineCarBytes + listener * kEngineListenerBytes;
    side.mem.write32(at, rng.u32());
    side.mem.write32(at + 4u, rng.u32());
    for (std::uint32_t handle = 0; handle < 32; ++handle) handleFixup(side, rng, at + 0x18u + 4u * handle);
  }
}

// The world of a loop: the sound tables, the recorders, the mode, the cone and the ring, the cars' records (which of them sound, what they are doing), the listeners', the effect voices'
// timers and handles, and the engines' records.
void loopWorld(Side& side, Rng& rng) {
  soundWorldFixup(side, rng);
  registerLoopRecorders(side);
  callResults(side, rng);
  static const std::uint32_t modes[] = {0, 0, 1, 1, 2, 0xFF};
  writeByte(side, kModeByte, modes[rng.below(6)]);
  writeByte(side, kEffectsOffByte, rng.below(3) == 0 ? 1u : 0u);
  const float cone[] = {kPi, kTwoPi, -kPi, kTwoPi, 0.4f, 2.0f, 1.0f, 0.25f};
  for (unsigned i = 0; i < 8; ++i) setGlobal(side, -0x6E04 + static_cast<std::int32_t>(4 * i), f32_bits(constantOf(rng, cone[i], 4)));
  const std::uint32_t nodes = rng.below(3) == 0 ? 2 + rng.below(400) : 600 + rng.below(1400);  // the ring: over 560 nodes for two to lie more than 0x118 apart
  setGlobal(side, -0x592C, nodes);
  for (std::uint32_t car = 0; car < 20; ++car) {
    const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes;
    writeByte(side, at, rng.below(5) == 0 ? 0u : 1u + rng.below(255));
    writeByte(side, at + 3, rng.u32());
    writeHalf(side, at + 8, rng.u32());
    writeHalf(side, at + 0xA, rng.below(nodes));
    writeByte(side, at + 0x49, rng.below(5));
    writeHalf(side, at + 0x4A, rng.below(4) == 0 ? rng.u32() : rng.below(0x9000));
    writeHalf(side, at + 0x4C, rng.below(4) == 0 ? rng.u32() : rng.below(0xFFFF));
    writeByte(side, at + 0x4E, rng.below(4));
    setVector(side, at + 0x10, within(rng, -50.0f, 50.0f), within(rng, -20.0f, 20.0f), within(rng, -50.0f, 50.0f));
    setFloat(side, at + 0x24, within(rng, -3.2f, 7.0f));
    setFloat(side, at + 0x70, within(rng, 0.0f, 900.0f));
    side.mem.write32(at + 0x80, rng.below(4) == 0 ? rng.u32() : rng.below(256));
    side.mem.write32(at + 0x84, rng.u32());
    setFloat(side, at + 0x78, within(rng, -3.2f, 3.2f));
    side.mem.write32(kSurfaceWords + 8u * car, rng.below(3) == 0 ? 0u : rng.below(4));
    side.mem.write32(kRideWords + 0xCu * car, static_cast<std::uint32_t>(static_cast<std::int32_t>(rng.below(5)) - 1));
    handleFixup(side, rng, kSurfaceHandles + 4u * car);
    handleFixup(side, rng, kRideWords + 0xCu * car + 8u);
    handleFixup(side, rng, kWindHandles + 4u * car);
    for (std::uint32_t part = 0; part < 8; ++part) handleFixup(side, rng, kBodyHandles + 0x20u * car + 4u * part);
    engineRecords(side, rng, car);
  }
  for (std::uint32_t view = 0; view < 2; ++view) {
    const std::uint32_t at = kListeners + view * kListenerBytes;
    static const std::uint32_t views[] = {0xFF, 0xFF, 0xFF, 0x63, 5, 0};
    setVector(side, at, within(rng, -50.0f, 50.0f), within(rng, -20.0f, 20.0f), within(rng, -50.0f, 50.0f));
    setFloat(side, at + 0x20, within(rng, -3.2f, 3.2f));
    setFloat(side, at + 0x24, within(rng, -3.2f, 7.0f));
    writeHalf(side, at + 0x44, rng.below(nodes));
    writeByte(side, at + 0x48, views[rng.below(6)]);
    setFloat(side, at + 0x4C, within(rng, -30.0f, 30.0f));
    setFloat(side, at + 0x50, within(rng, -30.0f, 30.0f));
  }
}

void firstCarsFixup(Side& side, Rng& rng) {
  loopWorld(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(2));
}

void otherCarsFixup(Side& side, Rng& rng) {
  loopWorld(side, rng);
  SET_GPR_U32(&side.ctx, 4, rng.below(2));
}

// The body of the main loop's sound call (0x29F990): the world of the loops with the fade, the listeners' extra fields, the beds and the jingle, the course's words, the options and the
// constants. The voice start (0x2963F0) and the announcer's request (0x2A08E0) are recorders; the announcer's queue is empty (its own V0 case builds one).
constexpr std::uint32_t kFade = 0x1D9C680u, kStill = 0x312280u, kFocal = 0x1DE0CB0u, kGameMode = 0x1DC0140u, kTable = kWindow + 0x1C00u, kLevelTable = 0x1E37468u, kGroupRecords = 0x1D73B70u;
constexpr std::uint32_t kPassingPool = 0x1D9C108u;

void tickFixup(Side& side, Rng& rng) {
  loopWorld(side, rng);
  arctangentFixup(side);
  side.runtime.registerFunction(0x2963F0u, &recordVoiceStarts);
  side.runtime.registerFunction(0x2A08E0u, &recordCall<0x2A08E0u, 3, 0>);
  side.mem.write32(kStartsLog, 0);
  static const std::uint32_t directions[] = {0xFF, 0xFF, 1, 1, 0, 5};
  writeByte(side, kFade, directions[rng.below(6)]);
  side.mem.write32(kFade + 4u, rng.below(8));
  side.mem.write32(kFade + 8u, static_cast<std::uint32_t>(static_cast<std::int32_t>(rng.below(11)) - 2));
  setGlobal(side, -0x62AC, rng.below(4) == 0 ? 0u : rng.below(3));
  setGlobal(side, -0x6D34, f32_bits(rng.below(4) == 0 ? within(rng, 0.0f, 1500.0f) : 800.0f));
  const float floor = within(rng, 0.0f, 20.0f);
  setGlobal(side, -0x6D30, f32_bits(floor));
  setFloat(side, kCarSoundRecords + 0x40u, rng.below(5) == 0 ? floor : within(rng, 0.0f, 40.0f));
  setGlobal(side, -0x6D2C, f32_bits(0.3f + static_cast<float>(rng.below(120)) / 100.0f));
  setFloat(side, kFocal, within(rng, 50.0f, 900.0f));
  setVector(side, kStill, within(rng, -2.0f, 2.0f), within(rng, -2.0f, 2.0f), within(rng, -2.0f, 2.0f));
  static const std::uint32_t modes[] = {0, 0, 1, 2};
  side.mem.write32(kGameMode, modes[rng.below(4)]);
  setGlobal(side, -0x62D0, rng.below(3) == 0 ? 1u : rng.below(4));
  setGlobal(side, -0x5A1C, 0);
  setGlobal(side, -0x5A18, 0);
  setGlobal(side, -0x62D4, rng.below(3));  // the announcer's channel, its handle and the channels' token
  setGlobal(side, -0x5624, rng.u32());
  handleFixup(side, rng, kGlobals - 0x5A10u);
  setGlobal(side, -0x5A04, rng.below(4) == 0 ? 0xFFFFu : rng.below(20));
  for (std::uint32_t view = 0; view < 2; ++view) {
    const std::uint32_t at = kListeners + view * kListenerBytes;
    writeByte(side, at - 0x10u, rng.below(4) == 0 ? rng.below(3) : 1u);
    writeByte(side, at + 0x49u, rng.coin() ? 1u : 0u);
    writeByte(side, at + 0x4Au, rng.below(7));
    setVector(side, at + 0x10u, within(rng, -50.0f, 50.0f), within(rng, -20.0f, 20.0f), within(rng, -50.0f, 50.0f));
    setVector(side, at + 0x30u, within(rng, -5.0f, 5.0f), within(rng, -5.0f, 5.0f), within(rng, -5.0f, 5.0f));
  }
  for (std::uint32_t car = 0; car < 20; ++car) {
    const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes;
    setVector(side, at + 0x30u, within(rng, -40.0f, 40.0f), within(rng, -5.0f, 5.0f), within(rng, -40.0f, 40.0f));
    setVector(side, at + 0x60u, within(rng, -40.0f, 40.0f), within(rng, -5.0f, 5.0f), within(rng, -40.0f, 40.0f));
  }
  setGlobal(side, -0x5614, kTable);
  for (std::uint32_t node = 0; node < 64; ++node) side.mem.write32(kTable + 4u * node, rng.u32());
  for (std::uint32_t view = 0; view < 2; ++view) writeHalf(side, kListeners + view * kListenerBytes + 0x44u, rng.below(64));
  for (std::uint32_t ramp = 0; ramp < 4; ++ramp) {
    writeByte(side, kGlobals - 0x62F0u + ramp, rng.below(16));
    for (std::uint32_t choice = 0; choice < 16; ++choice) side.mem.write32(kLevelTable + ramp * 0x40u + choice * 4u, rng.u32());
  }
  handleFixup(side, rng, kGlobals - 0x5A38u);
  handleFixup(side, rng, kGlobals - 0x5A34u);
  handleFixup(side, rng, kGlobals - 0x5A40u);
  const std::uint32_t word = side.mem.read32(kGlobals - 0x5A40u);
  static const std::uint32_t groups[] = {200, 0xCD, 0xD0, 0xCE, 0};
  if (rng.below(2) == 0) side.mem.write32(kGlobals - 0x5A40u, (word & ~(0xFFFu << 8)) | (groups[rng.below(5)] << 8));
  static const std::uint32_t cases[] = {0x29F59Cu, 0x29F5C4u, 0x29F62Cu, 0x29F694u, 0x29F6DCu};  // the jingle's switch (0x32F280)
  for (std::uint32_t n = 0; n < 5; ++n) side.mem.write32(0x32F280u + 4u * n, cases[n]);
  for (std::uint32_t n = 0; n < 5; ++n) {
    handleFixup(side, rng, kGlobals - 0x5A00u + 8u * n);
    const std::uint32_t fade = kGlobals - 0x5A00u + 8u * n;
    static const std::uint32_t fades[] = {1, 1, 2, 2, 0, 3};
    side.mem.write32(fade, (side.mem.read32(fade) & 0xFFFFFu) | (fades[rng.below(6)] << 20));
  }
  for (std::uint32_t car = 0; car < 2; ++car) {
    handleFixup(side, rng, kGlobals - 0x5A48u + 4u * car);
    handleFixup(side, rng, kGlobals - 0x5A30u + 4u * car);
  }
  handleFixup(side, rng, kGlobals - 0x62E8u);
  for (std::uint32_t place = 0; place < 4; ++place) {
    side.mem.write32(kPassingPool + 8u * place, rng.u32());
    handleFixup(side, rng, kPassingPool + 8u * place + 4u);
  }
  side.mem.write32(kGroupRecords + 0x7Eu * 0x18u + 8u, rng.below(0x9000));
  SET_GPR_U32(&side.ctx, 4, 0);
}

}  // namespace

bool carLoopShape(std::uint32_t address, Shape* shape) {
  const GuestRegion tables{kSoundTablesRegion, kSoundTablesRegionBytes}, effects{kEffectRegion, kEffectRegionBytes}, records{kRecordRegion, kRecordRegionBytes},
      engines{kEngineSlotsAt, kEngineSlotsRegionBytes}, log{kCallLog, kCallLogBytes};
  switch (address) {
    case 0x29e8c8: *shape = {.fixup = &firstCarsFixup, .regions = {{tables, effects, records, engines, log}}}; return true;
    case 0x29ed90: *shape = {.fixup = &otherCarsFixup, .regions = {{tables, effects, records, engines, log}}}; return true;
    case 0x29f990: *shape = {.fixup = &tickFixup, .regions = {{tables, effects, records, engines, log}}}; return true;
    case 0x29e6b8:
      *shape = {.v1_only_reason = "its tail jumps into the entries of 0x29DE90's generated body, which the harness cannot enter (\"did not return after 64 resumes\"); sim::soundCarMark has a unit test (car_voice_unit) and its entries are V0 cases of 0x29DE90"};
      return true;
    default: return false;
  }
}

}  // namespace kamata::v1::v0case

// The sound flush (0x294F08), which the generated 0x29F990 calls last: here it does nothing, as the port's body stops before it. It is sim::soundFlushStage's (sound_flush_stage.h), compared with
// the oracle's flush by v0_sound_flush and v4_sound_flush; compiling the generated one would need its nine callees, which no ledger row holds.
void sub_00294F08_0x294f08(std::uint8_t*, R5900Context*, PS2Runtime*) {}
