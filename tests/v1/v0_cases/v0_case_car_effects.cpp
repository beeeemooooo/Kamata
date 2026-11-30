// V0 cases of the cars' effect voices (the car voice headers, docs/behaviour/car-sound.md 2, slice Q3c-4): the voices that sound for a car beside its engine. A case builds the sound
// tables of the voice API (the fixture of v0_case_sound.cpp), the handles of a car's effects at their words of the game's memory, and the constants of the effects' volume (the values
// the game has, 1.4 and 0.65 at gp - 0x6E20 and - 0x6E1C, with a share of other values). The voice start (0x2963F0) is a recorder on both sides: its seven arguments are compared.
#include "car_sound_support.h"
#include "tree_machine.h"
#include "v0_case.h"

namespace kamata::v1::v0case {

namespace {

bool moderate(const Side& side) { return side.domain == Domain::Moderate; }

// The tables of the cars' effects (0x1D9C108 to 0x1D9C738) and the sound tables the voice API works on are the regions the cases compare.
constexpr std::uint32_t kEffectRegion = 0x1D9C108u, kEffectRegionBytes = 0x630u, kSoundTablesRegion = 0x1D72340u, kSoundTablesRegionBytes = 0x1A80u;
constexpr std::uint32_t kPadLog = kWindow + 0x3D00u;  // the pad's and the game's requests, recorded (recordPadRequests)
constexpr std::uint32_t kPassingPool = 0x1D9C108u, kBodyHandles = 0x1D9C218u, kWindHandles = 0x1D9C498u, kModeByte = 0x1E37440u;

std::uint32_t pick(Rng& rng, const std::uint32_t* values, unsigned count) { return values[rng.below(count)]; }

// A handle word at `address` that holds a voice (mostly), plays it (mostly) and is its owner (mostly).
void handleFixup(Side& side, Rng& rng, std::uint32_t address) {
  soundHandleFixup(side, rng, address, rng.below(kSoundVoiceCount), rng.below(8) != 0, rng.below(4) != 0, rng.below(5) != 0);
}

// The sound tables, the recorder of the voice start, the mode byte (0 one screen, 1 the two-player split, 2 the end) and the constants of the effects' volume.
void effectWorld(Side& side, Rng& rng) {
  soundWorldFixup(side, rng);
  side.runtime.registerFunction(0x2963F0u, &recordVoiceStarts);
  side.mem.write32(kStartsLog, 0);  // the recorders keep the first calls after the count: it starts at zero (the window is noise)
  side.mem.write32(kPadLog, 0);
  static const std::uint32_t modes[] = {0, 0, 1, 1, 2, 0xFF};
  writeByte(side, kModeByte, pick(rng, modes, 6));
  setGlobal(side, -0x6E20, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 3.0f) : 1.4f));
  setGlobal(side, -0x6E1C, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 3.0f) : 0.65f));
  setGlobal(side, -0x6D28, f32_bits(rng.below(6) == 0 ? within(rng, -100.0f, 100.0f) : within(rng, 100.0f, 70000.0f)));
}

// The base pitch (the word at +8 of the group's record, a note and a fraction in the high half) of a sound group the effects ask for.
constexpr std::uint32_t kGroupRecords = 0x1D73B70u, kGroupRecordBytes = 0x18u;
void basePitchFixup(Side& side, Rng& rng, std::uint32_t group) {
  side.mem.write32(kGroupRecords + group * kGroupRecordBytes + 8u, (rng.u32() & 0xFFFF0000u) | rng.below(0x9000));
}

// A pitch word (a note and a fraction), a volume, an offset word and a pan, as the cars give them.
std::uint32_t pitchWord(Rng& rng) { return rng.below(4) == 0 ? rng.u32() : (rng.below(0x90) << 8) | rng.below(0x100); }
std::uint32_t volumeWord(Rng& rng) { return rng.below(5) == 0 ? rng.u32() : rng.below(90000); }

void placeSpeed(Side& side, Rng& rng) {
  if (moderate(side)) setRegister(side, 12, within(rng, -5.0f, 60.0f));
}

void passingPlaceFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(20);
  for (std::uint32_t place = 0; place < 4; ++place) {
    side.mem.write32(kPassingPool + 8u * place, rng.below(3) == 0 ? car : rng.below(20));
    handleFixup(side, rng, kPassingPool + 8u * place + 4u);
  }
  SET_GPR_U32(&side.ctx, 4, car);
}

void bodyStopFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(20);
  for (std::uint32_t part = 0; part < 8; ++part) handleFixup(side, rng, kBodyHandles + 0x20u * car + 4u * part);
  SET_GPR_U32(&side.ctx, 4, car);
}

void windStopFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(20);
  handleFixup(side, rng, kWindHandles + 4u * car);
  SET_GPR_U32(&side.ctx, 4, car);
}

// A car's model and class bytes and the rows of the engine tables they pick: the eight groups of the car's own voices (a word each, -1 ends the list).
void bodyRowFixup(Side& side, Rng& rng, std::uint32_t car) {
  const std::uint32_t model = rng.below(15), carClass = rng.below(3), record = kCarSoundRecords + car * kCarSoundRecordBytes;
  writeByte(side, record + 1, model);
  writeByte(side, record + 2, carClass);
  const std::uint32_t row = (car < 2 ? kPlayersRows : kOthersRows) + model * 0x78u + carClass * 0x28u;
  const std::uint32_t end = rng.below(3) == 0 ? rng.below(8) : 8u;
  for (std::uint32_t n = 0; n < 8; ++n) side.mem.write32(row + 8u + 4u * n, n == end ? 0xFFFFFFFFu : rng.below(0x140));
}

void bodyFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(3) == 0 ? rng.below(2) : 2 + rng.below(18);
  bodyRowFixup(side, rng, car);
  for (std::uint32_t part = 0; part < 8; ++part) handleFixup(side, rng, kBodyHandles + 0x20u * car + 4u * part);
  SET_GPR_U32(&side.ctx, 4, car);
  SET_GPR_U32(&side.ctx, 5, pitchWord(rng));
  SET_GPR_U32(&side.ctx, 6, volumeWord(rng));
  SET_GPR_U32(&side.ctx, 7, pitchWord(rng));
  SET_GPR_U32(&side.ctx, 8, rng.below(256));
  placeSpeed(side, rng);
}

void windFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(20);
  handleFixup(side, rng, kWindHandles + 4u * car);
  SET_GPR_U32(&side.ctx, 4, car);
  basePitchFixup(side, rng, 0x75);
  SET_GPR_U32(&side.ctx, 5, rng.below(3) == 0 ? 0xFFFFFFFFu : pitchWord(rng));
  SET_GPR_U32(&side.ctx, 6, volumeWord(rng));
  SET_GPR_U32(&side.ctx, 7, pitchWord(rng));
  SET_GPR_U32(&side.ctx, 8, rng.below(256));
  placeSpeed(side, rng);
}

// The records the effects read: a car's sound record (0x90 bytes from 0x1E36820) and a listener's (0x70 bytes from 0x1E37370), and the nodes' ring size (gp - 0x592C).
constexpr std::uint32_t kListeners = 0x1E37370u, kListenerBytes = 0x70u;
constexpr std::uint32_t kRecordRegion = 0x1E36820u, kRecordRegionBytes = 0xC30u;  // the 20 records and the two listeners (to 0x1E37450)

void setVector(Side& side, std::uint32_t at, float x, float y, float z) {
  setFloat(side, at, x);
  setFloat(side, at + 4, y);
  setFloat(side, at + 8, z);
  setFloat(side, at + 12, 1.0f);
}

// The record of car `car` and of listener `listener`, the fields of the passing sound: the ring of nodes, the distances, the speeds, the offsets and a listener that lies near the
// line the car's velocity makes (so that the closest point is met, with its fraction and distance).
void passingRecordsFixup(Side& side, Rng& rng, std::uint32_t car, std::uint32_t listener) {
  const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes, view = kListeners + listener * kListenerBytes;
  const std::int32_t count = 2 + static_cast<std::int32_t>(rng.below(300));
  setGlobal(side, -0x592C, static_cast<std::uint32_t>(count));
  writeHalf(side, at + 0xA, rng.below(static_cast<std::uint32_t>(count)));
  writeHalf(side, view + 0x44, rng.below(static_cast<std::uint32_t>(count)));
  const float px = within(rng, -100.0f, 100.0f), py = within(rng, -5.0f, 5.0f), pz = within(rng, -100.0f, 100.0f);
  const float vx = within(rng, -60.0f, 60.0f), vy = within(rng, -3.0f, 3.0f), vz = within(rng, -60.0f, 60.0f), along = within(rng, -0.1f, 0.5f);
  setVector(side, at + 0x10, px, py, pz);
  setVector(side, at + 0x30, vx, vy, vz);
  setVector(side, view, px + vx * along + within(rng, -8.0f, 8.0f), py, pz + vz * along + within(rng, -8.0f, 8.0f));
  setFloat(side, at + 0x40, within(rng, 0.0f, 40.0f));
  setFloat(side, at + 0x70, within(rng, 0.0f, 30.0f));
  setFloat(side, at + 0x74, within(rng, -20.0f, 100.0f));
  setFloat(side, at + 0x78, within(rng, -30.0f, 30.0f));
  setFloat(side, at + 0x7C, within(rng, -30.0f, 30.0f));
  side.mem.write32(at + 0x80, rng.below(4) == 0 ? rng.u32() : rng.below(256));
  setFloat(side, at + 0x88, within(rng, 0.0f, 1.2f));
  setFloat(side, view + 0x4C, within(rng, 0.5f, 30.0f));
  setFloat(side, view + 0x50, within(rng, 0.5f, 30.0f));
  writeByte(side, view + 0x49, rng.below(3) == 0 ? 1u : rng.below(3));
  setGlobal(side, -0x6E18, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 2.0f) : 0.8f));
  setGlobal(side, -0x6E14, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 2.0f) : 0.8f));
  setGlobal(side, -0x6E10, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 2.0f) : 0.3f));
  setGlobal(side, -0x6E0C, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 90000.0f) : 65530.0f));
}

void passingFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(20), listener = rng.below(2);
  passingRecordsFixup(side, rng, car, listener);
  for (std::uint32_t place = 0; place < 4; ++place) {
    side.mem.write32(kPassingPool + 8u * place, rng.below(3) == 0 ? car : rng.below(20));
    handleFixup(side, rng, kPassingPool + 8u * place + 4u);
  }
  SET_GPR_U32(&side.ctx, 4, car);
  SET_GPR_U32(&side.ctx, 5, listener);
}

// The table of a word for each course node (gp - 0x5614 points at it) with `count` entries, the sign bit of a third of them set.
constexpr std::uint32_t kNodeTable = kWindow + 0x3800u;
void nodeTableFixup(Side& side, Rng& rng, std::uint32_t count) {
  setGlobal(side, -0x5614, kNodeTable);
  for (std::uint32_t node = 0; node < count; ++node) side.mem.write32(kNodeTable + 4u * node, rng.below(3) == 0 ? rng.u32() | 0x80000000u : rng.u32() & 0x7FFFFFFFu);
}

void tyreFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t n = rng.below(2);
  passingRecordsFixup(side, rng, n, n);
  handleFixup(side, rng, GPR_U32(&side.ctx, 28) - 0x5A48u + 4u * n);
  basePitchFixup(side, rng, 0x6A);
  nodeTableFixup(side, rng, 64);
  writeHalf(side, kListeners + n * kListenerBytes + 0x44u, rng.below(64));
  setFloat(side, kListeners + n * kListenerBytes + 0x40u, within(rng, -50.0f, 50.0f));
  setFloat(side, kCarSoundRecords + n * kCarSoundRecordBytes + 0x40u, within(rng, 0.0f, 80.0f));
  setGlobal(side, -0x6DE4, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 40.0f) : 20.7f));
  setGlobal(side, -0x6DE0, f32_bits(rng.below(5) == 0 ? within(rng, 1.0f, 80.0f) : 42.6f));
  setGlobal(side, -0x6DDC, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 60000.0f) : 21840.0f));
  setGlobal(side, -0x6DD8, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 60000.0f) : 21840.0f));
  SET_GPR_U32(&side.ctx, 4, n);
}

// The pad's request (0x203F78) as a recorder: the count at kPadLog and the three registers of each call (at most 8).
constexpr std::uint32_t kRequestsOffByte = 0x1E373D0u, kWideByte = 0x1E36811u;
void recordPadRequests(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  const std::uint32_t count = runtime->guestLoad<std::uint32_t>(rdram, kPadLog);
  if (count < 8u)
    for (unsigned n = 0; n < 3; ++n) runtime->guestStore<std::uint32_t>(rdram, kPadLog + 4u + 12u * count + 4u * n, GPR_U32(ctx, 4 + n));
  runtime->guestStore<std::uint32_t>(rdram, kPadLog, count + 1u);
  ctx->pc = GPR_U32(ctx, 31);
}

void recordOfFixup(Side& side, Rng& rng) { SET_GPR_U32(&side.ctx, 4, rng.below(4) == 0 ? rng.u32() : rng.below(20)); }

void flaggedNodeFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  const std::uint32_t count = 2 + rng.below(300);
  setGlobal(side, -0x592C, count);
  nodeTableFixup(side, rng, count);
  SET_GPR_U32(&side.ctx, 4, rng.below(count));
  SET_GPR_U32(&side.ctx, 5, rng.below(count));
}

void nodeMarksFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  side.runtime.registerFunction(0x203F78u, &recordPadRequests);
  const std::uint32_t car = rng.below(3) == 0 ? rng.below(2) : 2 + rng.below(18), count = 2 + rng.below(300);
  passingRecordsFixup(side, rng, car, 0);
  setGlobal(side, -0x592C, count);
  nodeTableFixup(side, rng, count);
  const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes;
  writeHalf(side, at + 0xA, rng.below(count));
  writeHalf(side, at + 0xC, rng.below(count));
  setFloat(side, at + 0x40, within(rng, 0.0f, 100.0f));
  basePitchFixup(side, rng, 0x7C);
  basePitchFixup(side, rng, 0x7D);
  static const std::uint32_t delays[] = {0xFFFFFFFFu, 0, 1, 2, 5, 0x10, 0x20};
  side.mem.write32(0x1D9C690u + 4u * car, rng.below(3) == 0 ? 0xFFFFFFFFu : rng.below(count));
  side.mem.write32(0x1D9C6E0u + 4u * car, pick(rng, delays, 7));
  setGlobal(side, -0x6DD4, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 90000.0f) : 65535.0f));
  setGlobal(side, -0x6DD0, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 1.0f) : 0.4f));
  SET_GPR_U32(&side.ctx, 4, car);
}

void surfaceFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(20);
  passingRecordsFixup(side, rng, car, 0);
  const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes;
  setFloat(side, at + 0x40, within(rng, 0.0f, 60.0f));
  writeByte(side, at + 0x4E, rng.below(4) == 0 ? rng.below(256) : 1 + rng.below(2));
  handleFixup(side, rng, 0x1D9C588u + 4u * car);
  handleFixup(side, rng, 0x1D9C130u + 0xCu * car);
  side.mem.write32(0x1D9C4E8u + 8u * car, rng.u32());
  side.mem.write32(0x1D9C4ECu + 8u * car, rng.u32());
  side.mem.write32(0x1D9C128u + 0xCu * car, rng.u32());
  side.mem.write32(0x1D9C12Cu + 0xCu * car, rng.below(2));
  setGlobal(side, -0x6DCC, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 90000.0f) : 65535.0f));
  setGlobal(side, -0x6DC8, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 1.0f) : 0.7f));
  SET_GPR_U32(&side.ctx, 4, car);
}

// A car's sound record for the contact: the positions, the motion, the model byte, the pan.
void contactRecordFixup(Side& side, Rng& rng, std::uint32_t car) {
  const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes;
  setVector(side, at + 0x10, within(rng, -50.0f, 50.0f), within(rng, -5.0f, 5.0f), within(rng, -50.0f, 50.0f));
  setVector(side, at + 0x60, within(rng, -12.0f, 12.0f), within(rng, -3.0f, 3.0f), within(rng, -12.0f, 12.0f));
  writeByte(side, at + 1, rng.below(3) == 0 ? 10 : rng.below(14));
  side.mem.write32(at + 0x80, rng.below(4) == 0 ? rng.u32() : rng.below(256));
  setFloat(side, at + 0x70, within(rng, 0.0f, 30.0f));
}

void contactFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  side.runtime.registerFunction(0x2A0A50u, &recordPadRequests);
  arctangentFixup(side);  // the pan of 0x2A1660 takes the heading of 0x2A1600, whose arctangent reads its tables from the game's memory
  const std::uint32_t car = rng.below(3) == 0 ? 1u : rng.below(20), listener = rng.below(2), view = rng.below(3) == 0 ? 0u : rng.below(20);
  contactRecordFixup(side, rng, car);
  contactRecordFixup(side, rng, view);
  const std::uint32_t at = kListeners + listener * kListenerBytes;
  setVector(side, at, within(rng, -50.0f, 50.0f), within(rng, -5.0f, 5.0f), within(rng, -50.0f, 50.0f));
  setFloat(side, at + 0x24, within(rng, -1.0f, 8.0f));
  writeByte(side, at + 0x48, view);
  writeByte(side, kRequestsOffByte, rng.below(3) == 0 ? 1u : 0u);
  handleFixup(side, rng, 0x1D9C588u + 4u * car);
  handleFixup(side, rng, 0x1D9C130u + 0xCu * car);
  side.mem.write32(0x1D9C4E8u + 8u * car, rng.below(3) == 0 ? 0u : rng.u32() & 0xFFu);
  side.mem.write32(0x1D9C4ECu + 8u * car, rng.below(2) == 0 ? view : rng.below(20));
  side.mem.write32(0x1D9C128u + 0xCu * car, rng.u32());
  setGlobal(side, -0x62B0, rng.below(2));
  static const float constants[] = {3.14159274f, 6.28318548f, 6.28318548f, 6.28318548f, 6.28318548f, 6.28318548f};
  for (std::uint32_t n = 0; n < 6; ++n) setGlobal(side, -0x6D24 + 4 * static_cast<std::int32_t>(n), f32_bits(constants[n]));
  setGlobal(side, -0x6DC4, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 3000.0f) : 1500.0f));
  setGlobal(side, -0x6DC0, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 90000.0f) : 45000.0f));
  setGlobal(side, -0x6DBC, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 90000.0f) : 65535.0f));
  SET_GPR_U32(&side.ctx, 4, car);
  SET_GPR_U32(&side.ctx, 5, listener);
}

// The marks' sounds (0x29E1D0, 0x29E490, 0x29E6B8) and the rain (0x29E6E8): a car with a mark, its distance, its offset from the first listener's box, the groups' base pitches.
void marksFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(3) == 0 ? rng.below(2) : 2 + rng.below(18), at = kCarSoundRecords + car * kCarSoundRecordBytes;
  side.mem.write32(0x1E37370u + 0x4Cu, f32_bits(within(rng, 1.0f, 30.0f)));
  side.mem.write32(0x1E37370u + 0x50u, f32_bits(within(rng, 1.0f, 30.0f)));
  writeByte(side, at + 0x4F, rng.below(4) == 0 ? 0u : 1 + rng.below(255));
  setFloat(side, at + 0x70, within(rng, 0.0f, rng.below(3) == 0 ? 400.0f : 70.0f));
  setFloat(side, at + 0x78, within(rng, -40.0f, 40.0f));
  setFloat(side, at + 0x7C, within(rng, -40.0f, 40.0f));
  setFloat(side, at + 0x8C, within(rng, 0.0f, 2.0f));
  side.mem.write32(at + 0x80, rng.below(4) == 0 ? rng.u32() : rng.below(256));
  writeByte(side, kWideByte, rng.coin() ? 1u : 0u);
  for (std::uint32_t group = 0x80; group < 0x83; ++group) basePitchFixup(side, rng, group);
  setGlobal(side, -0x6D5C, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 2.0f) : 0.8f));
  setGlobal(side, -0x6D58, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 2.0f) : 0.8f));
  setGlobal(side, -0x6D54, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 1.0f) : 0.3f));
  setGlobal(side, -0x6D50, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 1.0f) : 0.6f));
  setGlobal(side, -0x6D4C, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 0.1f) : 0.01f));
  setGlobal(side, -0x6D48, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 1.0f) : 0.3f));
  setGlobal(side, -0x6D44, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 1.0f) : 0.3f));
  setGlobal(side, -0x6D40, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 0.1f) : 0.01f));
  SET_GPR_U32(&side.ctx, 4, car);
}

void rainFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t player = rng.below(5) == 0 ? 2 + rng.below(18) : rng.below(2), at = kCarSoundRecords + player * kCarSoundRecordBytes;
  handleFixup(side, rng, GPR_U32(&side.ctx, 28) - 0x5A30u);
  handleFixup(side, rng, GPR_U32(&side.ctx, 28) - 0x5A2Cu);
  setFloat(side, at + 0x40, within(rng, 0.0f, 90.0f));
  setFloat(side, at + 0x50, within(rng, -0.2f, 1.2f));
  basePitchFixup(side, rng, 0x72);
  setGlobal(side, -0x6D3C, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 60.0f) : 27.777f));
  setGlobal(side, -0x6D38, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 90000.0f) : 65535.0f));
  SET_GPR_U32(&side.ctx, 4, player);
}

// 0x29DE90: the first player's record (the wheels byte, the speed, the distance, the pitch word, the pan), the road's handle and the groups' base pitches.
void roadFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t at = kCarSoundRecords;
  static const std::uint32_t kinds[] = {0, 1, 2, 3, 4, 5, 10, 10, 1, 2, 3, 4};
  writeByte(side, at + 0x48, rng.below(5) == 0 ? 0u : (kinds[rng.below(12)] | (rng.below(4) << 4)));
  setFloat(side, at + 0x40, within(rng, 0.0f, 60.0f));
  setFloat(side, at + 0x70, within(rng, 0.0f, 40.0f));
  side.mem.write32(at + 0x84, rng.below(4) == 0 ? rng.u32() : (rng.below(0x90) << 8) | rng.below(0x100));
  side.mem.write32(at + 0x80, rng.below(4) == 0 ? rng.u32() : rng.below(256));
  handleFixup(side, rng, GPR_U32(&side.ctx, 28) - 0x62E8u);
  for (std::uint32_t group = 0x6B; group < 0x72; ++group) basePitchFixup(side, rng, group);
  setGlobal(side, -0x6D68, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 40000.0f) : 20000.0f));
  setGlobal(side, -0x6D64, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 3.0f) : 0.65f));
  setGlobal(side, -0x6D60, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 20.0f) : 8.3f));
}

// 0x29D850: the car's record (its node, speed, place, motion, model and pan), the two tables of the course (0x40 and 0x28 bytes a node), the listener's record, the still vector the
// game keeps beside the cars' records, the words of the frame the edge points leave unset, the surface words of the car and the constants of the sound.
constexpr std::uint32_t kLandingNodes = kWindow + 0x1800u, kLandingHeadings = kWindow + 0x1A00u, kStillVector = 0x1E36800u, kLandingFrame = 0x200000u - 0xE0u, kLandingNodeCount = 6;

void landingConstants(Side& side, Rng& rng) {
  setGlobal(side, -0x6DB8, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 100000.0f) : 65535.0f));
  setGlobal(side, -0x6DB4, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 1.0f) : 0.1f));
  static const float angles[] = {kPi, kTwoPi, 1.5707964f, kTwoPi, kPi};  // gp - 0x6DB0 to - 0x6DA0, the game's roles assumed
  for (unsigned n = 0; n < 5; ++n) setGlobal(side, -0x6DB0 + 4 * static_cast<std::int32_t>(n), f32_bits(constantOf(rng, angles[n], 4)));
  static const float line[] = {0.0f, 66000.0f, 0.0f, 66000.0f, 0.0f, 0.0f};  // the base, the limit and the tail of each side, - 0x6D9C to - 0x6D88
  for (unsigned n = 0; n < 6; ++n) {
    const float value = n % 3 == 1 ? (rng.below(4) == 0 ? within(rng, 0.0f, 200000.0f) : 66000.0f) : within(rng, -2.0f, 4.0f) * (n % 3 == 2 ? 10000.0f : 1000.0f);
    setGlobal(side, -0x6D9C + 4 * static_cast<std::int32_t>(n), f32_bits(rng.below(3) == 0 ? line[n] : value));
  }
  setGlobal(side, -0x6D84, f32_bits(within(rng, -1.0f, 3.0f)));
  for (const std::int32_t at : {-0x6D80, -0x6D74}) setGlobal(side, at, f32_bits(within(rng, -2.0f, 4.0f)));
  for (const std::int32_t at : {-0x6D7C, -0x6D78, -0x6D70, -0x6D6C}) setGlobal(side, at, f32_bits(rng.below(5) == 0 ? within(rng, 0.0f, 3.0f) : 1.0f));
}

void landingFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  hearingConstantsFixup(side, rng);
  landingConstants(side, rng);
  const std::uint32_t car = rng.below(20), listener = rng.below(2), node = rng.below(kLandingNodeCount), at = kCarSoundRecords + car * kCarSoundRecordBytes;
  setGlobal(side, -0x591C, kLandingNodes);
  setGlobal(side, -0x5920, kLandingHeadings);
  for (std::uint32_t n = 0; n < kLandingNodeCount; ++n) {
    const std::uint32_t row = kLandingNodes + 0x40u * n;
    setFloat(side, row, within(rng, -60.0f, 60.0f));
    setFloat(side, row + 8, within(rng, -60.0f, 60.0f));
    for (const std::uint32_t offset : {0x10u, 0x14u, 0x38u, 0x3Cu}) writeHalf(side, row + offset, rng.below(400) - 200u);
    setFloat(side, kLandingHeadings + 0x28u * n + 4u, within(rng, 0.0f, kTwoPi));
  }
  writeHalf(side, at + 0xA, node);
  writeByte(side, at + 1, rng.below(3) == 0 ? 10 : rng.below(14));
  setFloat(side, at + 0x40, within(rng, -2.0f, rng.below(3) == 0 ? 90.0f : 30.0f));
  setVector(side, at + 0x10, within(rng, -60.0f, 60.0f), within(rng, -5.0f, 5.0f), within(rng, -60.0f, 60.0f));
  setVector(side, at + 0x60, within(rng, -12.0f, 12.0f), within(rng, -3.0f, 3.0f), within(rng, -12.0f, 12.0f));
  side.mem.write32(at + 0x80, rng.below(4) == 0 ? rng.u32() : rng.below(256));
  const std::uint32_t where = kListeners + listener * kListenerBytes;
  placeFixup(side, rng, where);
  placeFixup(side, rng, where + 0x30u);
  setFloat(side, where + 0x24u, within(rng, -0.5f, 6.8f));
  placeFixup(side, rng, kStillVector);
  for (const std::uint32_t offset : {0x4u, 0xCu, 0x14u, 0x1Cu}) setFloat(side, kLandingFrame + offset, within(rng, -10.0f, 10.0f));
  for (const std::uint32_t group : {0x64u, 0x65u, 0x66u, 0x69u, 0x110u, 0x112u}) basePitchFixup(side, rng, group);
  handleFixup(side, rng, 0x1D9C588u + 4u * car);
  handleFixup(side, rng, 0x1D9C130u + 0xCu * car);
  side.mem.write32(0x1D9C4E8u + 8u * car, rng.below(3) == 0 ? 0u : rng.u32() & 0xFFu);
  static const std::uint32_t kinds[] = {0x63, 0x64, 0x63, 0x64, 0};
  side.mem.write32(0x1D9C4ECu + 8u * car, rng.below(5) == 0 ? rng.u32() : kinds[rng.below(5)]);
  side.mem.write32(0x1D9C128u + 0xCu * car, rng.u32());
  SET_GPR_U32(&side.ctx, 4, car);
  SET_GPR_U32(&side.ctx, 5, listener);
}

// 0x29C580: two places (an address each); the distance in f0.
void groundDistanceFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x1000u);
  SET_GPR_U32(&side.ctx, 5, kWindow + 0x1010u);
  if (side.domain != Domain::Moderate) return;
  placeFixup(side, rng, kWindow + 0x1000u);
  placeFixup(side, rng, kWindow + 0x1010u);
}

// The stops and the race's own sounds (sim/car_sound_loops.h, sim/race_sound_beds.h, slice Q3d-1): the engines' records of a car for each listener (the table at 0x1D9A948: 0x98 bytes a
// car, 0xBE0 a listener, the 32 handle words from +0x18), the cars' records, the course node words and the beds' and jingle's handles (gp's words).
constexpr std::uint32_t kEngineSlotsAt = 0x1D9A948u, kEngineCarBytes = 0x98u, kEngineListenerBytes = 0xBE0u, kEngineSlotsRegionBytes = 2u * kEngineListenerBytes;
constexpr std::uint32_t kTable = kWindow + 0x1C00u;  // the course's words, one for each node (the pointer is gp - 0x5614)

std::uint32_t engineSlotsAt(std::uint32_t car, std::uint32_t listener) { return kEngineSlotsAt + car * kEngineCarBytes + listener * kEngineListenerBytes; }

// A car's two engine records (one for each listener): the set, held counts and parts' states of noise, and its 64 handle words.
void engineRecordsFixup(Side& side, Rng& rng, std::uint32_t car) {
  for (std::uint32_t listener = 0; listener < 2; ++listener) {
    const std::uint32_t at = engineSlotsAt(car, listener);
    side.mem.write32(at, rng.u32());
    side.mem.write32(at + 4u, rng.u32());
    for (std::uint32_t handle = 0; handle < 32; ++handle) handleFixup(side, rng, at + 0x18u + 4u * handle);
  }
}

void nearestFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  float last = 0;
  for (std::uint32_t car = 2; car < 20; ++car) {
    const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes;
    writeByte(side, at, rng.below(5) == 0 ? 0u : 1u + rng.below(255));
    last = rng.below(4) == 0 ? last : within(rng, 0.0f, 900.0f);
    setFloat(side, at + 0x70, last);
  }
  SET_GPR_U32(&side.ctx, 4, kWindow + 0x1000u);
}

void stopEngineFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  const std::uint32_t car = rng.below(20);
  engineRecordsFixup(side, rng, car);
  SET_GPR_U32(&side.ctx, 4, car);
}

void stopOtherEnginesFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  for (std::uint32_t car = 2; car < 20; ++car) engineRecordsFixup(side, rng, car);
}

void stopPassingFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  for (std::uint32_t place = 0; place < 4; ++place) {
    side.mem.write32(kPassingPool + 8u * place, rng.u32());
    handleFixup(side, rng, kPassingPool + 8u * place + 4u);
  }
}

void stopRaceFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  for (std::uint32_t car = 0; car < 2; ++car) {
    writeByte(side, kCarSoundRecords + car * kCarSoundRecordBytes, rng.below(3) == 0 ? 0u : 1u + rng.below(255));
    for (std::uint32_t part = 0; part < 8; ++part) handleFixup(side, rng, kBodyHandles + 0x20u * car + 4u * part);
    engineRecordsFixup(side, rng, car);
    handleFixup(side, rng, kGlobals - 0x5A48u + 4u * car);
    handleFixup(side, rng, kGlobals - 0x5A30u + 4u * car);
  }
  handleFixup(side, rng, kGlobals - 0x62E8u);
}

void nearestDistanceFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  for (std::uint32_t car = 0; car < 20; ++car) {
    const std::uint32_t at = kCarSoundRecords + car * kCarSoundRecordBytes;
    writeByte(side, at, rng.below(3) == 0 ? 0u : 1u + rng.below(255));
    setFloat(side, at + 0x70, within(rng, 0.0f, 1200.0f));
  }
  setGlobal(side, -0x6D34, f32_bits(rng.below(4) == 0 ? within(rng, 0.0f, 1500.0f) : 800.0f));
}

void nodeReverbFixup(Side& side, Rng& rng) {
  nearestDistanceFixup(side, rng);
  static const std::uint32_t modes[] = {0, 1, 1, 2, 0xFF};
  writeByte(side, kModeByte, modes[rng.below(5)]);
  writeByte(side, kRequestsOffByte, rng.below(3) == 0 ? 1u : 0u);
  setGlobal(side, -0x5614, kTable);
  for (std::uint32_t node = 0; node < 64; ++node) side.mem.write32(kTable + 4u * node, rng.u32());
  writeHalf(side, kListeners + 0x44u, rng.below(64));
  writeHalf(side, kListeners + kListenerBytes + 0x44u, rng.below(64));
}

// The first car's speed and the floor of the beds, the beds' handles (gp - 0x5A38, gp - 0x5A34) and the mode and effects' bytes.
void bedsFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  handleFixup(side, rng, kGlobals - 0x5A38u);
  handleFixup(side, rng, kGlobals - 0x5A34u);
  static const std::uint32_t modes[] = {0, 0, 1, 2, 0xFF};
  writeByte(side, kModeByte, modes[rng.below(5)]);
  writeByte(side, kRequestsOffByte, rng.below(3) == 0 ? 1u : 0u);
  const float floor = within(rng, 0.0f, 20.0f);
  setGlobal(side, -0x6D30, f32_bits(floor));
  setFloat(side, kCarSoundRecords + 0x40u, rng.below(5) == 0 ? floor : within(rng, 0.0f, 40.0f));
  for (const std::uint32_t group : {0x7Eu, 0x7Fu}) basePitchFixup(side, rng, group);
}

void windBedsFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  handleFixup(side, rng, kGlobals - 0x5A38u);
  handleFixup(side, rng, kGlobals - 0x5A34u);
  basePitchFixup(side, rng, 0x7E);
}

constexpr std::uint32_t kSelectorAt = 0x1E373BAu;
void jingleFixup(Side& side, Rng& rng) {
  effectWorld(side, rng);
  handleFixup(side, rng, kGlobals - 0x5A40u);
  const std::uint32_t word = side.mem.read32(kGlobals - 0x5A40u);
  static const std::uint32_t groups[] = {200, 0xCD, 0xD0, 0xCE, 0};
  if (rng.below(2) == 0) side.mem.write32(kGlobals - 0x5A40u, (word & ~(0xFFFu << 8)) | (groups[rng.below(5)] << 8));
  writeByte(side, kSelectorAt, rng.below(7));
  static const std::uint32_t cases[] = {0x29F59Cu, 0x29F5C4u, 0x29F62Cu, 0x29F694u, 0x29F6DCu};  // the switch's jump table (0x32F280)
  for (std::uint32_t n = 0; n < 5; ++n) side.mem.write32(0x32F280u + 4u * n, cases[n]);
}

}  // namespace

bool carEffectShape(std::uint32_t address, Shape* shape) {
  const GuestRegion tables{kSoundTablesRegion, kSoundTablesRegionBytes}, effects{kEffectRegion, kEffectRegionBytes};
  switch (address) {
    case 0x29c6b8: *shape = {.fixup = &passingPlaceFixup, .result_gprs = 1u << 2, .regions = {{tables, effects}}}; return true;
    case 0x29c438: *shape = {.fixup = &bodyStopFixup, .regions = {{tables, effects}}}; return true;
    case 0x29c568: *shape = {.fixup = &windStopFixup, .regions = {{tables, effects}}}; return true;
    case 0x29c700: *shape = {.fixup = &passingFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29cb88: *shape = {.fixup = &tyreFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29cd98: *shape = {.fixup = &recordOfFixup, .result_gprs = 1u << 2}; return true;
    case 0x2991e0: *shape = {.fixup = &flaggedNodeFixup, .result_gprs = 1u << 2}; return true;
    case 0x29ce10: *shape = {.fixup = &nodeMarksFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29d150: *shape = {.fixup = &surfaceFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29d850: *shape = {.fixup = &landingFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29c580: *shape = {.result_float_registers = 1u << 0, .fixup = &groundDistanceFixup}; return true;
    case 0x29d3c8: *shape = {.fixup = &contactFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29de90: *shape = {.fixup = &roadFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29e6e8: *shape = {.fixup = &rainFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29ec50: *shape = {.fixup = &nearestFixup, .regions = {{GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29b718: *shape = {.fixup = &stopEngineFixup, .regions = {{tables, effects, GuestRegion{kEngineSlotsAt, kEngineSlotsRegionBytes}}}}; return true;
    case 0x29f270: *shape = {.fixup = &stopOtherEnginesFixup, .regions = {{tables, effects, GuestRegion{kEngineSlotsAt, kEngineSlotsRegionBytes}}}}; return true;
    case 0x29c650: *shape = {.fixup = &stopPassingFixup, .regions = {{tables, effects}}}; return true;
    case 0x29f1d0: *shape = {.fixup = &stopRaceFixup, .regions = {{tables, effects, GuestRegion{kEngineSlotsAt, kEngineSlotsRegionBytes}, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29f310: *shape = {.result_float_registers = 1u << 0, .fixup = &nearestDistanceFixup, .regions = {{GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29f3a0: *shape = {.fixup = &nodeReverbFixup, .regions = {{tables, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29f738: *shape = {.fixup = &bedsFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}}}}; return true;
    case 0x29f868: *shape = {.fixup = &windBedsFixup, .regions = {{tables, effects}}}; return true;
    case 0x29f558: *shape = {.fixup = &jingleFixup, .regions = {{tables, effects, GuestRegion{kRecordRegion, kRecordRegionBytes}, GuestRegion{0x1E373BAu & ~3u, 4u}}}}; return true;
    case 0x29c2c8: *shape = {.float_arguments = 1, .fixup = &bodyFixup, .regions = {{tables, effects}}}; return true;
    case 0x29c488: *shape = {.float_arguments = 1, .fixup = &windFixup, .regions = {{tables, effects}}}; return true;
    default: return false;
  }
}

// The two other functions of 0x29DE90's generated body, its entries 0x29E1D0 and 0x29E490.
bool carEffectExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape) {
  if (address != 0x29de90 || index > 1) return false;
  *shape = {.fixup = &marksFixup, .entry_pc = index == 0 ? 0x29E1D0u : 0x29E490u, .regions = {{{kSoundTablesRegion, kSoundTablesRegionBytes}, {kEffectRegion, kEffectRegionBytes},
                                                                                              {kRecordRegion, kRecordRegionBytes}}}};
  return true;
}

}  // namespace kamata::v1::v0case
