// V0 cases of the leaves of the cars' sound in space (sim/sound_space.h, docs/behaviour/car-sound.md 2): each case is the shape of a ported function and the fixup that puts its
// arguments, its records and the game's constants where the function reads them. In the moderate domain the arguments come from the ranges the game uses (a speed in metres a second, a
// heading in radians, a pitch word with its note and fraction), so that the comparisons the functions make (the 198 of the speed, the wraps of an angle, the cone) are met on both
// sides; the wide and full domains keep the harness's random bits, to count the differences of the float rules.
#include "core/atan.h"
#include "core/atan_polynomial.h"
#include "tree_machine.h"
#include "car_sound_support.h"
#include "v0_case.h"

void sub_002A1748_0x2a1748(std::uint8_t*, R5900Context*, PS2Runtime*);  // the generated hearing function (not in the update tree)

namespace kamata::v1::v0case {

namespace {

constexpr std::uint32_t kFirst = kWindow + 0x1000u, kSecond = kWindow + 0x1010u, kThird = kWindow + 0x1020u;  // vectors and words the functions read
constexpr std::uint32_t kClosestAt = kWindow + 0x1100u, kFractionAt = kWindow + 0x1200u, kDistanceAt = kWindow + 0x1210u;


bool moderate(const Side& side) { return side.domain == Domain::Moderate; }


// A function that reads a constant of the game's data (here one it then does not use) needs the global pointer to point inside the window.
void gpFixup(Side& side, Rng&) { SET_GPR_U32(&side.ctx, 28, kGlobals); }

// An engine table (the groups of 16 records of 0x84 bytes, the first record 0x10 after the table's start) in the window: in most cases curves as the disc has them, the revs
// increasing from 0 to 10000 in twelve steps, in some the bytes as the harness left them.
void engineCurveFixup(Side& side, Rng& rng) {
  constexpr std::uint32_t kTable = kWindow + 0x1000u;
  const std::uint32_t curve = rng.below(2), record = rng.below(16), group = rng.below(2);
  SET_GPR_U32(&side.ctx, 4, curve);
  SET_GPR_U32(&side.ctx, 5, record);
  static const std::int32_t revs[] = {0, 400, 1000, 5000, 9999, 10000, 12000, -50, 123456, -123456};
  SET_GPR_S32(&side.ctx, 6, revs[rng.below(10)] + static_cast<std::int32_t>(rng.below(300)) - 150);
  SET_GPR_U32(&side.ctx, 7, group);
  SET_GPR_U32(&side.ctx, 8, kTable);
  if (rng.below(6) == 0) return;
  const std::uint32_t at = kTable + group * 0x840u + record * 0x84u;
  side.mem.write32(at + 0x18, (static_cast<std::uint32_t>(rng.below(4000) + 1) << 16) | rng.below(80));
  for (std::uint32_t c = 0; c < 2; ++c) {
    std::uint32_t x = rng.below(3) == 0 ? 1 + rng.below(40) : 0;
    for (std::uint32_t i = 0; i < 12; ++i) {
      if (rng.below(12) != 0) x += rng.below(400);  // now and then a point equal to the one before
      writeHalf(side, at + 0x2A + 0x30 * c + 2 * i, x);
      writeHalf(side, at + 0x42 + 0x30 * c + 2 * i, rng.below(5) == 0 ? rng.u32() : rng.below(128));
    }
  }
}

void levelCurveFixup(Side& side, Rng& rng) {
  static const std::uint32_t limits[] = {0xFFFFu, 50000u, 1000u, 7u, 1u, 0u, 0xFFFFFFF0u};
  SET_GPR_U32(&side.ctx, 4, rng.below(3) == 0 ? 1 + rng.below(70000) : limits[rng.below(7)]);
  if (moderate(side)) setRegister(side, 12, within(rng, -2000.0f, 120000.0f));
}

void speedVolumeFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  SET_GPR_U32(&side.ctx, 4, rng.below(5) == 0 ? 0u : kFirst);   // the pitch word
  SET_GPR_U32(&side.ctx, 5, rng.below(5) == 0 ? 0u : kSecond);  // the volume word
  SET_GPR_U32(&side.ctx, 6, rng.below(4) == 0 ? rng.u32() : ((rng.below(256) << 8) | rng.below(256)));
  SET_GPR_U32(&side.ctx, 7, rng.below(2));
  side.mem.write32(kFirst, rng.below(4) == 0 ? rng.u32() : ((rng.below(0x90) << 8) | rng.below(0x100)));
  side.mem.write32(kSecond, rng.below(4) == 0 ? rng.u32() : rng.below(70000));
  setGlobal(side, -0x6D28, f32_bits(rng.below(6) == 0 ? within(rng, -100.0f, 100.0f) : within(rng, 100.0f, 70000.0f)));
  if (!moderate(side)) return;
  setRegister(side, 12, within(rng, -90.0f, 90.0f));
  setRegister(side, 13, within(rng, -4.0f, 4.0f));
  setRegister(side, 14, within(rng, 0.0f, 6.0f));
}

void warpedPanFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kFirst);
  side.mem.write32(kFirst, rng.below(6) == 0 ? rng.u32() : rng.below(256));
  if (moderate(side)) setRegister(side, 12, within(rng, -600.0f, 600.0f));
}

void closestFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kFirst);
  SET_GPR_U32(&side.ctx, 5, kSecond);
  SET_GPR_U32(&side.ctx, 6, kThird);
  const bool wantsPoint = rng.below(8) != 0;
  SET_GPR_U32(&side.ctx, 7, wantsPoint ? kClosestAt : 0u);
  SET_GPR_U32(&side.ctx, 8, rng.below(8) != 0 ? kFractionAt : 0u);
  SET_GPR_U32(&side.ctx, 9, wantsPoint && rng.below(8) != 0 ? kDistanceAt : 0u);  // the distance reads the point back: it needs one
  if (!moderate(side)) return;
  placeFixup(side, rng, kFirst);
  placeFixup(side, rng, kSecond);
  placeFixup(side, rng, kThird);
  if (rng.below(8) == 0) {  // a segment with no length in the ground plane
    side.mem.write32(kSecond, side.mem.read32(kFirst));
    side.mem.write32(kSecond + 8, side.mem.read32(kFirst + 8));
  }
}

void headingFixup(Side& side, Rng& rng) {
  arctangentFixup(side);
  headingConstantsFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kFirst);
  if (moderate(side)) placeFixup(side, rng, kFirst);
}

void panFixup(Side& side, Rng& rng) {
  arctangentFixup(side);
  headingConstantsFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kFirst);
  SET_GPR_U32(&side.ctx, 5, kSecond);
  if (!moderate(side)) return;
  placeFixup(side, rng, kFirst);
  placeFixup(side, rng, kSecond);
  if (rng.below(6) == 0) {  // the source over the listener in the ground plane
    side.mem.write32(kFirst, side.mem.read32(kSecond));
    side.mem.write32(kFirst + 8, side.mem.read32(kSecond + 8));
  }
  setRegister(side, 12, within(rng, -0.5f, 6.8f));
}

void coneFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const float constants[] = {kPi, kTwoPi, -kPi, kTwoPi, 0.4f, 2.0f, 1.0f, 0.25f};
  for (unsigned i = 0; i < 8; ++i) setGlobal(side, -0x6E04 + static_cast<std::int32_t>(4 * i), f32_bits(constantOf(rng, constants[i], 4)));
  if (!moderate(side)) return;
  for (const unsigned reg : {12u, 13u, 14u}) setRegister(side, reg, within(rng, -0.5f, 6.8f));
}

void ringFixup(Side& side, Rng& rng) {
  const std::uint32_t count = 2 + rng.below(2000);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  setGlobal(side, -0x592C, rng.below(16) == 0 ? rng.u32() : count);  // the number of nodes of the ring
  const auto node = [&] { return rng.below(8) == 0 ? rng.u32() : rng.below(count); };
  SET_GPR_U32(&side.ctx, 4, node());
  SET_GPR_U32(&side.ctx, 5, node());
}

void pitchWordFixup(Side& side, Rng& rng) {
  const auto word = [&] { return rng.below(4) == 0 ? rng.u32() : ((rng.below(0x90) << 8) | rng.below(0x100)); };
  const auto step = [&] {
    switch (rng.below(4)) {
      case 0: return rng.u32();
      case 1: return static_cast<std::uint32_t>(-static_cast<std::int32_t>(rng.below(0x3000)));
      default: return rng.below(0x3000);
    }
  };
  SET_GPR_U32(&side.ctx, 4, word());
  SET_GPR_U32(&side.ctx, 5, step());
}


// A point for the polynomial arctangent: the ratio now and then near one in magnitude (the series' two forms meet there), a zero on either side, a negative zero for x.
void polynomialArctangentFixup(Side& side, Rng& rng) {
  for (unsigned i = 0; i < 4; ++i) setFloat(side, 0x3124D0u + 4 * i, core::atan_polynomial_detail::kCoefficient[i]);  // the game's quad of coefficients
  if (!moderate(side)) return;
  float y = within(rng, -8.0f, 8.0f), x = within(rng, -8.0f, 8.0f);
  switch (rng.below(10)) {
    case 0: y = 0.0f; break;
    case 1: x = 0.0f; break;
    case 2: x = f32_from_bits(0x80000000u); break;
    case 3: x = y * within(rng, 0.97f, 1.03f); break;
    case 4: x = -y * within(rng, 0.97f, 1.03f); break;
    default: break;
  }
  setRegister(side, 12, y);
  setRegister(side, 13, x);
}

// The vectors of the inner product, and of the root a value near any size.
void innerProductFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kFirst);
  SET_GPR_U32(&side.ctx, 5, kSecond);
  if (!moderate(side)) return;
  placeFixup(side, rng, kFirst);
  placeFixup(side, rng, kSecond);
}

// 0x2A1748 and the two that call it: a listener and a source (a place and a velocity each) at a few tens of metres, the view an angle, and the words they write.
constexpr std::uint32_t kListenerAt = kWindow + 0x1000u, kSourceAt = kWindow + 0x1020u, kOutputs = kWindow + 0x1300u;

void hearingEndsFixup(Side& side, Rng& rng, std::uint32_t listenerAt, std::uint32_t listenerVelocity, std::uint32_t sourceAt, std::uint32_t sourceVelocity) {
  placeFixup(side, rng, listenerAt);
  placeFixup(side, rng, sourceAt);
  if (rng.below(6) == 0) {  // one place on the ground
    side.mem.write32(sourceAt, side.mem.read32(listenerAt));
    side.mem.write32(sourceAt + 8, side.mem.read32(listenerAt + 8));
    if (rng.below(3) == 0) side.mem.write32(sourceAt + 4, side.mem.read32(listenerAt + 4));
  }
  const float reach = rng.below(5) == 0 ? 500.0f : 90.0f;
  for (const std::uint32_t velocity : {listenerVelocity, sourceVelocity}) {
    setFloat(side, velocity, within(rng, -reach, reach));
    setFloat(side, velocity + 4, within(rng, -reach, reach));
    setFloat(side, velocity + 8, within(rng, -reach, reach));
  }
}

void hearSourceFixup(Side& side, Rng& rng) {
  hearingConstantsFixup(side, rng);
  SET_GPR_U32(&side.ctx, 4, kListenerAt);
  SET_GPR_U32(&side.ctx, 5, kListenerAt + 0x10u);
  SET_GPR_U32(&side.ctx, 6, kSourceAt);
  SET_GPR_U32(&side.ctx, 7, kSourceAt + 0x10u);
  SET_GPR_U32(&side.ctx, 8, kOutputs);
  SET_GPR_U32(&side.ctx, 9, kOutputs + 0x10u);
  SET_GPR_U32(&side.ctx, 10, kOutputs + 0x20u);
  SET_GPR_U32(&side.ctx, 11, rng.below(4) == 0 ? 0u : kOutputs + 0x30u);
  side.mem.write32(0x200000u, rng.below(3) == 0 ? 0u : kOutputs + 0x40u);
  side.mem.write32(0x200008u, rng.below(3) == 0 ? 0u : kOutputs + 0x50u);
  if (!moderate(side)) return;
  hearingEndsFixup(side, rng, kListenerAt, kListenerAt + 0x10u, kSourceAt, kSourceAt + 0x10u);
  setRegister(side, 12, within(rng, -0.5f, 6.8f));
  setRegister(side, 13, rng.below(4) == 0 ? within(rng, -4.0f, 4.0f) : within(rng, -0.6f, 0.6f));  // now and then enough to wrap the elevation
}

// 0x2A1C08: the same places, a pitch word and a volume word (each or none), the pan's word, the volume's cap and the game's pitch ratio and volume scale.
void hearWordsFixup(Side& side, Rng& rng) {
  hearingConstantsFixup(side, rng);
  setGlobal(side, -0x6D28, f32_bits(rng.below(6) == 0 ? within(rng, -100.0f, 100.0f) : within(rng, 100.0f, 70000.0f)));
  SET_GPR_U32(&side.ctx, 4, kListenerAt);
  SET_GPR_U32(&side.ctx, 5, kListenerAt + 0x10u);
  SET_GPR_U32(&side.ctx, 6, kSourceAt);
  SET_GPR_U32(&side.ctx, 7, kSourceAt + 0x10u);
  SET_GPR_U32(&side.ctx, 8, rng.below(5) == 0 ? 0u : kOutputs + 0x60u);
  SET_GPR_U32(&side.ctx, 9, rng.below(5) == 0 ? 0u : kOutputs + 0x70u);
  SET_GPR_U32(&side.ctx, 10, kOutputs + 0x20u);
  side.mem.write32(kOutputs + 0x60u, rng.below(4) == 0 ? rng.u32() : ((rng.below(0x90) << 8) | rng.below(0x100)));
  side.mem.write32(kOutputs + 0x70u, rng.below(4) == 0 ? rng.u32() : rng.below(70000));
  if (!moderate(side)) return;
  hearingEndsFixup(side, rng, kListenerAt, kListenerAt + 0x10u, kSourceAt, kSourceAt + 0x10u);
  setRegister(side, 12, within(rng, -0.5f, 6.8f));
  setRegister(side, 13, within(rng, -4.0f, 4.0f));
  setRegister(side, 14, within(rng, 0.0f, 6.0f));
}

// 0x2A1AC0: the listener records the game keeps (0x70 bytes from 0x01E37370), the groups' base pitches, and a recorder for the voice start it ends with (0x2963F0): it logs
// the seven registers it is entered with in the window, which the case compares, and returns a fixed word.
constexpr std::uint32_t kListenerRecords = 0x1E37370u, kListenerRecordBytes = 0x70u, kGroupRecords = 0x1D73B70u, kGroupRecordBytes = 0x18u, kStartLog = kWindow + 0x3F00u;

void recordVoiceStart(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  for (unsigned n = 0; n < 7; ++n) runtime->guestStore<std::uint32_t>(rdram, kStartLog + 4 * n, GPR_U32(ctx, 4 + n));
  SET_GPR_U32(ctx, 2, 0x2963F0u);
  ctx->pc = GPR_U32(ctx, 31);
}

void heardStartFixup(Side& side, Rng& rng) {
  v1::registerTree(side.runtime);  // the real functions again: an earlier case may have left a recorder where the next one needs the function
  side.runtime.registerFunction(0x2A1748u, &sub_002A1748_0x2a1748);  // not in the tree: the loops' cases leave a recorder in its place, which the generated 0x2A1AC0 would call
  side.runtime.registerFunction(0x2963F0u, &recordVoiceStart);
  hearingConstantsFixup(side, rng);
  setGlobal(side, -0x6D28, f32_bits(rng.below(6) == 0 ? within(rng, -100.0f, 100.0f) : within(rng, 100.0f, 70000.0f)));
  for (std::uint32_t group = 0; group < 4; ++group) side.mem.write32(kGroupRecords + group * kGroupRecordBytes + 8u, (rng.u32() & 0xFFFF0000u) | rng.below(0x9000));
  const std::uint32_t listener = rng.below(4), record = kListenerRecords + listener * kListenerRecordBytes;
  SET_GPR_U32(&side.ctx, 4, rng.below(4));
  SET_GPR_U32(&side.ctx, 5, rng.below(4) == 0 ? rng.u32() : rng.below(70000));
  SET_GPR_U32(&side.ctx, 6, rng.u32());
  SET_GPR_U32(&side.ctx, 7, kSourceAt);
  SET_GPR_U32(&side.ctx, 8, kSourceAt + 0x10u);
  SET_GPR_U32(&side.ctx, 9, listener);
  SET_GPR_U32(&side.ctx, 10, rng.below(3) == 0 ? 0u : rng.u32());
  SET_GPR_U32(&side.ctx, 11, rng.below(2));
  if (!moderate(side)) return;
  hearingEndsFixup(side, rng, record, record + 0x30u, kSourceAt, kSourceAt + 0x10u);
  setFloat(side, record + 0x24u, within(rng, -0.5f, 6.8f));
  setRegister(side, 12, within(rng, -4.0f, 4.0f));
  setRegister(side, 13, within(rng, 0.0f, 6.0f));
}

// The cars' engine sound (0x29A7C8, 0x29A8D8, 0x29AA58, 0x29A9B0, 0x29AC38; sim/engine_voice_stage.h, sim/engine_bank.h): the mode byte, the option word and the ceilings of a layer's
// level; a car's record of its engine voices for a listener (0x98 bytes, the cars 0xBE0 a listener); the sound record's model and class bytes and the rows they pick; and the banks
// of the engines' layers (two sets of 16 records of 0x84 bytes from 0x10, the first sound's number at 0x1800).
constexpr std::uint32_t kEngineModeByte = 0x1E37440u, kEngineOptionWord = 0x1DC0B14u, kEngineCeilings = 0x1E37450u;
constexpr std::uint32_t kEngineSlots = 0x1D9A948u, kEngineCarBytes = 0x98u, kEngineListenerBytes = 0xBE0u, kEngineSlotsRegionBytes = 2u * kEngineListenerBytes;
constexpr std::uint32_t kBankOfNumber = 0x1D9A880u, kEngineBanks = 0x1D7C380u, kEngineBankBytes = 0x1840u, kEnginePercents = 0x1E365F0u;
constexpr std::uint32_t kEngineRecord = kWindow + 0x1400u, kRandomState = kWindow + 0x1200u;
constexpr std::uint32_t kSoundTablesRegion = 0x1D72340u, kSoundTablesRegionBytes = 0x1A80u;

std::uint32_t engineSlotsAt(std::uint32_t car, std::uint32_t listener) { return kEngineSlots + car * kEngineCarBytes + listener * kEngineListenerBytes; }

void engineMixFixup(Side& side, Rng& rng) {
  static const std::uint32_t modes[] = {0, 0, 0, 1, 1, 2, 0xFF};
  writeByte(side, kEngineModeByte, modes[rng.below(7)]);
  side.mem.write32(kEngineOptionWord, rng.coin() ? 1u : rng.below(4));
  static const std::uint32_t ceilings[] = {0xFFFF, 0x7F7F, 50000, 1000, 127, 100, 1, 0};
  for (std::uint32_t i = 0; i < 5; ++i) side.mem.write32(kEngineCeilings + 4 * i, ceilings[rng.below(8)]);
}

// A car (a player's, or another's), a set and a listener.
struct EngineWho {
  std::uint32_t car, set, listener;
};
EngineWho engineWho(Rng& rng) {
  const std::uint32_t car = rng.below(3) == 0 ? rng.below(2) : 2 + rng.below(18);
  const std::uint32_t set = rng.below(2);
  return {car, set, rng.below(2)};
}

// A held count near a mark: below it, on it, past it, or any byte.
std::uint32_t heldNear(Rng& rng, std::int32_t mark) {
  if (rng.below(5) == 0) return rng.below(256);
  const std::int32_t held = mark + static_cast<std::int32_t>(rng.below(21)) - 10;
  return static_cast<std::uint32_t>(held < 0 ? 0 : held > 255 ? 255 : held);
}

// The marks of a layer record at `at` (the original's pointer less 8 bytes: the marks from +0x14 to +0x20), as halfwords.
void engineMarks(Side& side, Rng& rng, std::uint32_t at, std::int32_t* width, std::int32_t* lowAt) {
  *width = rng.below(8) == 0 ? static_cast<std::int32_t>(rng.below(3)) - 1 : 1 + static_cast<std::int32_t>(rng.below(120));
  *lowAt = static_cast<std::int32_t>(rng.below(60));
  writeHalf(side, at + 0x14, rng.below(6) == 0 ? rng.below(2) : 0u);                               // follows the speed (+0x0C of the record; the original reads it at +0x1C of a layer's pointer less 8)
  writeHalf(side, at + 0x16, rng.below(6) == 0 ? rng.u32() : rng.below(256));                    // the start chance
  writeHalf(side, at + 0x18, static_cast<std::uint32_t>(*width));
  writeHalf(side, at + 0x1A, static_cast<std::uint32_t>(*lowAt));
  writeHalf(side, at + 0x1C, rng.below(60));                                                      // the high mark
  writeHalf(side, at + 0x1E, rng.below(4) == 0 ? 0xFFu + rng.below(3) : rng.below(256));          // the mix weight
  writeHalf(side, at + 0x20, rng.below(4) == 0 ? 0xFFu + rng.below(3) : rng.below(256));          // the fade weight
}

void engineLevelFixup(Side& side, Rng& rng) {
  engineMixFixup(side, rng);
  const EngineWho who = engineWho(rng);
  std::int32_t width, lowAt;
  engineMarks(side, rng, kEngineRecord, &width, &lowAt);
  writeByte(side, engineSlotsAt(who.car, who.listener) + 4 + who.set, heldNear(rng, lowAt + width));
  SET_GPR_U32(&side.ctx, 4, kEngineRecord);
  SET_GPR_U32(&side.ctx, 5, who.car);
  SET_GPR_U32(&side.ctx, 6, who.set);
  SET_GPR_U32(&side.ctx, 7, who.listener);
}

void engineStartFixup(Side& side, Rng& rng) {
  const EngineWho who = engineWho(rng);
  const std::uint32_t part = rng.below(16), at = engineSlotsAt(who.car, who.listener);
  std::int32_t width, lowAt;
  engineMarks(side, rng, kEngineRecord, &width, &lowAt);
  static const std::uint32_t states[] = {0, 0, 0, 1, 2, 3};
  writeByte(side, at + 6 + part, states[rng.below(6)]);
  writeByte(side, at + 4, heldNear(rng, lowAt));
  writeByte(side, at + 5, heldNear(rng, lowAt));
  side.mem.write32(0x3182CCu, kRandomState);
  side.mem.write32(kRandomState + 0x58u, rng.u32());
  SET_GPR_U32(&side.ctx, 4, kEngineRecord);
  SET_GPR_U32(&side.ctx, 5, who.car);
  SET_GPR_U32(&side.ctx, 6, who.set);
  SET_GPR_U32(&side.ctx, 7, part);
  SET_GPR_U32(&side.ctx, 8, who.listener);
}

// A car's sound record bytes (model below 15, class below 3) and the row of its table (ten words of noise, the first the engine's number).
void engineRowFixup(Side& side, Rng& rng, std::uint32_t car, std::uint32_t* number) {
  const std::uint32_t model = rng.below(15), carClass = rng.below(3), record = kCarSoundRecords + car * kCarSoundRecordBytes;
  writeByte(side, record + 1, model);
  writeByte(side, record + 2, carClass);
  const std::uint32_t row = (car < 2 ? kPlayersRows : kOthersRows) + model * 0x78u + carClass * 0x28u;
  for (std::uint32_t word = 0; word < 10; ++word) side.mem.write32(row + 4 * word, rng.u32());
  *number = rng.below(100);
  side.mem.write32(row, *number);
}

// 0x217528 (D690): the hub's counts of players (at most two) and computer cars (at most the 18 records after the players' two hold), the low bytes of the players' two menu words and the
// model numbers of the computer cars' entries (0 to 31: both sides of the 12 where a later model starts, odd and even). The block it writes (the range selector at 0x1E36810 and the
// sound records' first bytes) is a region: noise on both sides, which the port must leave where the original does.
constexpr std::uint32_t kHub = 0x1DBFCE0u, kSoundBlock = 0x1E36810u, kSoundBlockBytes = 0xA50u;
void carSoundRecordsFixup(Side& side, Rng& rng) {
  const std::uint32_t players = rng.below(3), computers = rng.below(19);
  side.mem.write32(kHub + 0xAC, players);
  side.mem.write32(kHub + 0xB0, computers);
  writeByte(side, kHub + 0x18, rng.below(256));  // the course group, whose low byte is the range selector
  for (std::uint32_t p = 0; p < 2; ++p) {
    writeByte(side, kHub + 0xC0 + 0x70u * p, rng.below(256));
    writeByte(side, kHub + 0xC4 + 0x70u * p, rng.below(256));
  }
  for (std::uint32_t c = 0; c < computers; ++c) side.mem.write32(kHub + 0x1A0 + 0x20u * (players + c), rng.below(32));
}

void engineNumberFixup(Side& side, Rng& rng) {
  std::uint32_t number;
  const std::uint32_t car = rng.below(20);
  engineRowFixup(side, rng, car, &number);
  SET_GPR_U32(&side.ctx, 4, car);
}

void engineParameterFixup(Side& side, Rng& rng) {
  engineNumberFixup(side, rng);
  SET_GPR_U32(&side.ctx, 5, rng.below(8));
}

// One record of a bank, `record` its first byte: the tone, the note and span, the marks (the original's pointer is 8 bytes less), the two curves.
void engineBankRecord(Side& side, Rng& rng, std::uint32_t record, std::int32_t tone) {
  side.mem.write32(record, static_cast<std::uint32_t>(tone));
  side.mem.write32(record + 8, (static_cast<std::uint32_t>(rng.below(4000) + 1) << 16) | rng.below(80));
  std::int32_t width, lowAt;
  engineMarks(side, rng, record - 8, &width, &lowAt);
  for (std::uint32_t c = 0; c < 2; ++c) {
    std::uint32_t x = rng.below(3) == 0 ? 1 + rng.below(40) : 0;
    for (std::uint32_t i = 0; i < 12; ++i) {
      if (rng.below(12) != 0) x += rng.below(900);
      writeHalf(side, record + 0x1A + 0x30 * c + 2 * i, x);
      writeHalf(side, record + 0x32 + 0x30 * c + 2 * i, rng.below(5) == 0 ? rng.u32() : rng.below(128));
    }
  }
}

// The bank of a block: two sets of 16 records, the sets agreeing on a part's tone in most parts, some parts with no tone; the first sound's number.
void engineBankFixup(Side& side, Rng& rng, std::uint32_t block) {
  const std::uint32_t bank = kEngineBanks + block * kEngineBankBytes;
  side.mem.write32(bank + 0x1800u, rng.below(100));
  for (std::uint32_t part = 0; part < 16; ++part) {
    const std::int32_t first = rng.below(5) == 0 ? -1 : static_cast<std::int32_t>(rng.below(12));
    for (std::uint32_t s = 0; s < 2; ++s) {
      const std::int32_t tone = rng.below(4) == 0 ? (rng.below(5) == 0 ? -1 : static_cast<std::int32_t>(rng.below(12))) : first;
      engineBankRecord(side, rng, bank + 0x10u + s * 0x840u + part * 0x84u, tone);
    }
  }
}

// A car's engine voices for a listener: the set that sounded, the held counts, the parts' states and the 32 handles with voices of their own (some holding, some playing).
void engineSlotsFixup(Side& side, Rng& rng, const EngineWho& who) {
  const std::uint32_t at = engineSlotsAt(who.car, who.listener);
  const std::uint32_t before = rng.below(5);
  side.mem.write32(at, before == 0 ? 0xFFFFFFFFu : before == 1 ? 1u - who.set : who.set);
  writeByte(side, at + 4, rng.below(4) == 0 ? 0xFEu + rng.below(2) : rng.below(256));
  writeByte(side, at + 5, rng.below(4) == 0 ? 0xFEu + rng.below(2) : rng.below(256));
  static const std::uint32_t states[] = {0, 0, 1, 2, 3};
  for (std::uint32_t part = 0; part < 16; ++part) writeByte(side, at + 6 + part, states[rng.below(5)]);
  for (std::uint32_t slot = 0; slot < 32; ++slot)
    soundHandleFixup(side, rng, at + 0x18u + 4 * slot, rng.below(kSoundVoiceCount), rng.below(5) != 0, rng.below(4) != 0, rng.below(5) != 0);
}


void engineVoicesFixup(Side& side, Rng& rng) {
  soundWorldFixup(side, rng);
  side.runtime.registerFunction(0x2963F0u, &recordVoiceStarts);
  side.mem.write32(kStartsLog, 0);  // the recorder keeps the first calls after the count: it starts at zero (the window is noise)
  engineMixFixup(side, rng);
  const EngineWho who = engineWho(rng);
  std::uint32_t number;
  engineRowFixup(side, rng, who.car, &number);
  const std::uint32_t block = rng.below(20);
  writeHalf(side, kBankOfNumber + 2 * number, block);
  static const std::uint32_t percents[] = {0, 10, 50, 100, 100, 150, 200, 400, 1000};
  side.mem.write32(kEnginePercents + 4 * number, percents[rng.below(9)]);
  engineBankFixup(side, rng, block);
  engineSlotsFixup(side, rng, who);
  const std::uint32_t record = kCarSoundRecords + who.car * kCarSoundRecordBytes;
  setGlobal(side, -0x6E28, f32_bits(within(rng, 0.0f, 3.0f)));
  setGlobal(side, -0x6E24, f32_bits(within(rng, 0.0f, 3.0f)));
  setGlobal(side, -0x6D28, f32_bits(rng.below(6) == 0 ? within(rng, -100.0f, 100.0f) : within(rng, 100.0f, 70000.0f)));
  setFloat(side, record + 0x40u, within(rng, -5.0f, 120.0f));
  setFloat(side, record + 4u, within(rng, 0.0f, 1.2f));
  static const std::int32_t revs[] = {0, 400, 1000, 5000, 9999, 10000, 12000, -50};
  SET_GPR_U32(&side.ctx, 4, who.car);
  SET_GPR_U32(&side.ctx, 5, who.set);
  SET_GPR_S32(&side.ctx, 6, revs[rng.below(8)] + static_cast<std::int32_t>(rng.below(300)) - 150);
  SET_GPR_U32(&side.ctx, 7, rng.below(3) == 0 ? rng.u32() : (rng.below(0x90) << 8) | rng.below(0x100));
  SET_GPR_U32(&side.ctx, 8, rng.below(256));
  SET_GPR_U32(&side.ctx, 9, who.listener);
  if (!moderate(side)) return;
  setRegister(side, 12, within(rng, -50.0f, 500.0f));
  setRegister(side, 13, within(rng, 0.0f, 3.0f));
  setRegister(side, 14, within(rng, -0.5f, 1.5f));
}

}  // namespace

bool carSoundShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x2a1410: *shape = {.float_arguments = 1, .fixup = &levelCurveFixup, .result_gprs = 1u << 2}; return true;
    case 0x2a14a0: *shape = {.float_arguments = 3, .fixup = &speedVolumeFixup}; return true;
    case 0x29aaf0: *shape = {.float_arguments = 1, .fixup = &warpedPanFixup}; return true;
    case 0x29a6a0: *shape = {.fixup = &closestFixup, .result_gprs = 1u << 2}; return true;
    case 0x2a1600: *shape = {.result_float_registers = 1u << 0, .fixup = &headingFixup}; return true;
    case 0x2a1660: *shape = {.float_arguments = 1, .fixup = &panFixup, .result_gprs = 1u << 2}; return true;
    case 0x29ca00: *shape = {.float_arguments = 4, .result_float_registers = 1u << 0, .fixup = &gpFixup}; return true;
    case 0x29cad0: *shape = {.float_arguments = 3, .result_float_registers = 1u << 0, .fixup = &coneFixup}; return true;
    case 0x299178: *shape = {.fixup = &ringFixup, .result_gprs = 1u << 2}; return true;
    case 0x2a2a00: *shape = {.fixup = &engineCurveFixup, .result_gprs = 1u << 2}; return true;
    case 0x2a1748: *shape = {.float_arguments = 2, .fixup = &hearSourceFixup, .result_gprs = 1u << 2}; return true;
    case 0x2a1c08: *shape = {.float_arguments = 3, .fixup = &hearWordsFixup}; return true;
    case 0x2a1ac0: *shape = {.float_arguments = 2, .fixup = &heardStartFixup, .result_gprs = 1u << 2}; return true;
    case 0x2a3c90: *shape = {.float_arguments = 2, .result_float_registers = 1u << 0, .fixup = &polynomialArctangentFixup, .moderate_span = 6}; return true;
    case 0x2a3e78: *shape = {.float_arguments = 1, .result_float_registers = 1u << 0}; return true;
    case 0x2ca2b8: *shape = {.result_float_registers = 1u << 0, .fixup = &innerProductFixup}; return true;
    case 0x296c58: *shape = {.fixup = &pitchWordFixup, .result_gprs = 1u << 2}; return true;
    case 0x29a7c8: *shape = {.fixup = &engineLevelFixup, .result_gprs = 1u << 2}; return true;
    case 0x29a8d8: *shape = {.fixup = &engineStartFixup, .result_gprs = 1u << 2, .regions = {{{kEngineSlots, kEngineSlotsRegionBytes}}}}; return true;
    case 0x217528: *shape = {.fixup = &carSoundRecordsFixup, .regions = {{{kSoundBlock, kSoundBlockBytes}}}}; return true;
    case 0x29aa58: *shape = {.fixup = &engineNumberFixup, .result_gprs = 1u << 2}; return true;
    case 0x29a9b0: *shape = {.fixup = &engineParameterFixup, .result_gprs = 1u << 2}; return true;
    case 0x29ac38: *shape = {.float_arguments = 3, .fixup = &engineVoicesFixup, .regions = {{{kSoundTablesRegion, kSoundTablesRegionBytes}, {kEngineSlots, kEngineSlotsRegionBytes}}}}; return true;
    default: return false;
  }
}

}  // namespace kamata::v1::v0case
