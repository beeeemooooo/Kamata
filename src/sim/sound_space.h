#pragma once
// The leaves of the cars' sound in space (docs/behaviour/car-sound.md 2, slice Q3a): the arithmetic the car-sound functions share before they ask for a voice. Pure
// functions of values; each is the body of one function of the original (its address in the comment), with the original's order of operations and its integer
// wrapping. The roles are assumed from the arithmetic. The constants the original reads from its data (through the global pointer) are parameters here: a struct of
// the values, named by what the code does with them (car_sound_constants.h), which `load::loadCarSoundData` reads from the executable.
#include <cstdint>
#include <optional>

#include "core/atan.h"
#include "core/convert.h"
#include "core/vec4.h"
#include "sim/car_sound_constants.h"

namespace kamata::sim {

// 0x2A1410: a soft curve of an amount over a limit, an integer from 0 to the limit: the limit minus the bend of the amount's share of the limit times a fifth of
// the limit.
inline std::int32_t levelCurve(float amount, std::int32_t limit) {
  const float whole = static_cast<float>(limit);
  const float knee = (amount * 5.0f) / whole;
  const float bend = 6.0f / (knee + 1.0f) - 1.0f;
  std::int32_t level = core::softFloatToInt32(whole - bend * (whole / 5.0f));
  if (limit < level) level = limit;
  if (level < 0) level = 0;
  return level;
}

// 0x2A14A0, its first half (the volume word, when the caller passes one): a volume made smaller as the square of the speed times `scale` goes over 198, and never
// above `cap` (the original's variable is a limit, not a floor); then cut to an integer, by the soft curve over 0xFFFF when `curved`.
inline std::int32_t speedVolume(float speed, float scale, std::int32_t volume, float cap, bool curved) {
  const float pressure = speed * speed * scale;
  float amount = static_cast<float>(volume);
  if (198.0f < pressure) {
    amount = (amount * 198.0f) / pressure;
    if (!(amount < cap)) amount = cap;
  }
  return curved ? levelCurve(amount, 0xFFFF) : core::softFloatToInt32(amount);
}

namespace sound_space_detail {
// The pitch word is a note in its high bits (above bit 8) and a fraction of 128 in its low seven bits; the second half of 0x2A14A0 works on it as the pair.
inline std::int32_t pitchStep(std::int32_t word) { return core::addWrapped(word & 0x7F, core::multiplyWrapped(core::subtractWrapped(word >> 8, 0x80), 0x80)); }
}  // namespace sound_space_detail

// 0x2A14A0, its second half (the pitch word, when the caller passes one): `pitchWord` moved by the signed step that `offsetWord` names (its note above 0x80 times 128
// plus its fraction), times `ratio`, with the carry of the fraction, and kept from 0 to 0x7F in both parts.
inline std::int32_t shiftedPitch(std::int32_t pitchWord, std::int32_t offsetWord, float ratio) {
  using sound_space_detail::pitchStep;
  const std::int32_t shift = core::softFloatToInt32(static_cast<float>(pitchStep(offsetWord)) * ratio);
  std::int32_t high = core::addWrapped((shift >= 0 ? shift : core::addWrapped(shift, 0x7F)) >> 7, pitchWord >> 8);
  std::int32_t low = core::addWrapped(shift & 0x7F, pitchWord & 0xFF);
  if (low >= 0x80) {
    low = core::subtractWrapped(low, 0x80);
    high = core::addWrapped(high, 1);
  }
  if (high < 0) {
    high = 0;
    low = 0;
  } else if (high >= 0x80) {
    high = 0x7F;
    low = 0x7F;
  }
  return high * 0x100 + low;
}

// 0x29AAF0: a pan (a byte; 0x40 and 0xC0 are its centres, below 0x80 or not) moved toward its centre by the share `factor` over 400 of its distance from it. The
// distance is cut to an integer after the move. A factor of 400 or more puts the pan at its centre (it never crosses it), a negative factor moves it away.
inline std::int32_t warpedPan(std::int32_t pan, float factor) {
  const std::int32_t centre = pan < 0x80 ? 0x40 : 0xC0;
  const std::int32_t away = core::subtractWrapped(pan, centre);
  const float x = static_cast<float>(away);
  const float y = (x * factor) / 400.0f;
  const bool moves = away < 0 ? x < y : y < x;
  return core::addWrapped(core::softFloatToInt32(moves ? x - y : x - x), centre);
}

// 0x29A6A0: the closest point to `point` on the segment from `from` to `to`, in the ground plane (x and z; the height follows the same fraction), and its distance in
// that plane. Not present for a segment with no length there. The fraction is not kept between 0 and 1: the point may lie on the line beyond the ends.
struct SegmentClosest {
  float fraction, x, y, z, distance;
};
inline std::optional<SegmentClosest> closestOnSegment(const core::Vec4& from, const core::Vec4& to, const core::Vec4& point) {
  const float dx = to.x - from.x, dz = to.z - from.z;
  const float length2 = dx * dx + dz * dz;
  if (length2 == 0.0f) return std::nullopt;
  SegmentClosest closest;
  closest.fraction = ((point.x - from.x) * dx + (point.z - from.z) * dz) / length2;
  closest.x = dx * closest.fraction + from.x;
  closest.y = (to.y - from.y) * closest.fraction + from.y;
  closest.z = dz * closest.fraction + from.z;
  closest.distance = core::horizontalLength(closest.x - point.x, closest.z - point.z);
  return closest;
}

// 0x2A1600: the heading of the direction (x, z) as an angle from the z axis turned to the other side (the arctangent of -x over z), moved by `offset` and wrapped
// into [0, limit] by `wrapUp` below zero and `limit` above (`HeadingConstants`: pi, 2 pi, 2 pi in the game).
inline float headingOf(float x, float z, const HeadingConstants& k) {
  float angle = core::arctangent2(-x, z, core::MathLibraryMode::Xopen).value + k.offset;
  if (angle < 0.0f) angle += k.wrapUp;
  else if (k.limit < angle) angle -= k.limit;
  return angle;
}

// 0x2A1660 and the first half of 0x2A1748: the heading of `source` seen from `listener` (the view itself when they are at one place in the ground plane), less the view,
// wrapped by `wrapUp` below zero and `limit` above. The three wraps of the pan are the game's (2 pi) and the heading's.
inline float viewDelta(float view, const core::Vec4& source, const core::Vec4& listener, const HeadingConstants& heading, float wrapUp, float limit) {
  const float dx = source.x - listener.x, dz = source.z - listener.z;
  const float aim = (dx != 0.0f || dz != 0.0f) ? headingOf(dx, dz, heading) : view;
  float delta = aim - view;
  if (delta < 0.0f) delta += wrapUp;
  else if (limit < delta) delta -= limit;
  return delta;
}

// 0x2A1660: the pan byte of a source at `source` heard from `listener` looking along `view` (an angle): the view delta as a share of a turn in 255 steps, plus 0x40, in a
// byte. The constants are `PanConstants` and the heading's.
inline std::int32_t panByte(float delta, float turn) { return (core::softFloatToInt32((delta * 255.0f) / turn) + 0x40) & 0xFF; }
inline std::int32_t panOfSource(float view, const core::Vec4& source, const core::Vec4& listener, const HeadingConstants& heading, const PanConstants& k) {
  return panByte(viewDelta(view, source, listener, heading, k.wrapUp, k.limit), k.turn);
}

// 0x29CA00: the loudness factor of a passing car from its relative speed. The function works a ratio out and compares it, and returns one on both sides of the
// comparison; its inputs reach nothing. The value is one.
inline constexpr float kPassingLoudness = 1.0f;

// 0x29CAD0: how much the car's own heading `b`..`c` (the angle between two headings, as the difference of `c` and `b` wrapped, less `a`, as a size) lies inside the
// cone the game allows, as a factor from 0 to `farValue` (1 inside the cone, one minus the distance past its edge, `farValue` beyond the cutoff). The constants are `ConeConstants`.
inline float headingMatch(float a, float b, float c, const ConeConstants& k) {
  float difference = c - b;
  if (k.upper < difference) difference -= k.wrapDown;
  else if (difference < k.lower) difference += k.wrapUp;
  float size = difference - a;
  if (!(0.0f < size)) size = -size;
  const float x = (size - k.margin) * k.slope;
  if (k.cutoff < x) return k.farValue;
  if (!(0.0f < x)) return 1.0f;
  return 1.0f - x;
}

// 0x299178: the distance between two nodes of a ring of `count` nodes, the short way round.
inline std::int32_t ringDistance(std::int32_t a, std::int32_t b, std::int32_t count) {
  const std::int32_t half = count / 2;
  if (b < a) {
    const std::int32_t d = core::subtractWrapped(a, b);
    return half < d ? core::subtractWrapped(core::addWrapped(b, count), a) : d;
  }
  const std::int32_t d = core::subtractWrapped(b, a);
  return half < d ? core::subtractWrapped(core::addWrapped(a, count), b) : d;
}

// 0x296C58: a pitch word (a note above bit 8, a fraction of 128 below; the note is read with the half-note bit 7 added in, as the original does) plus a signed step
// given in the same units (a note shifted by 7 bits), the fraction carried or borrowed, each part kept from 0 to 0x7F. The result is the pitch word again.
inline std::int32_t addPitchSteps(std::uint32_t word, std::int32_t step) {
  const bool forward = step >= 0;
  if (!forward) step = core::subtractWrapped(0, step);
  const std::int32_t stepNote = (step < 0 ? core::addWrapped(step, 0x7F) : step) >> 7;
  const std::int32_t signedWord = static_cast<std::int32_t>(word);
  const std::int32_t wordNote = ((signedWord < 0 ? core::addWrapped(signedWord, 0xFF) : signedWord) >> 8) + ((signedWord & 0x80) >> 7);
  const std::int32_t wordTrim = (signedWord < 0 ? core::addWrapped(signedWord, 0x7F) : signedWord) >> 7;
  std::int32_t note = wordNote;
  std::int32_t fraction = core::addWrapped(signedWord, core::multiplyWrapped(wordTrim, -0x80));
  const std::int32_t stepFraction = core::addWrapped(step, core::multiplyWrapped(stepNote, -0x80));
  if (forward) {
    fraction = core::addWrapped(fraction, stepFraction);
    note = core::addWrapped(note, stepNote);
    if (fraction > 0x7F) {
      note = core::addWrapped(note, 1);
      fraction = core::subtractWrapped(fraction, 0x80);
    }
  } else {
    fraction = core::subtractWrapped(fraction, stepFraction);
    note = core::subtractWrapped(note, stepNote);
    if (fraction < 0) {
      note = core::subtractWrapped(note, 1);
      fraction = core::addWrapped(fraction, 0x80);
    }
  }
  if (note < 0) note = 0;
  if (fraction < 0) fraction = 0;
  if (note > 0x7F) note = 0x7F;
  if (fraction > 0x7F) fraction = 0x7F;
  return note * 0x100 + fraction;
}

// The volume of a car's effect from its speed: 1800 times the speed, cut to `over` when that is above `ceiling`, else `scale` of it, as an integer.
inline std::int32_t effectSpeedLoudness(float speed, float ceiling, float scale, std::int32_t over) {
  const float amount = speed * 1800.0f;
  return ceiling < amount ? over : core::softFloatToInt32(amount * scale);
}

}  // namespace kamata::sim
