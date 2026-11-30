#pragma once
// The voices of a car's contact with the road and with other cars: the surface, the collisions and the landing (docs/behaviour/car-sound.md 2). Each function is the body of one function of the original (its address in the comment), in the original's order of operations, draws and calls; the voices are asked of the sound tables (voice_api.h), the handles come from `CarEffectState`, and the voice start 0x2963F0 is the caller's `start`, called with the original's seven arguments: the sound group, the pitch (-1: the group's own), the volume, the pan, the flag, the handle (0: none) and the ramp. The roles are assumed from the arithmetic.
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"
#include "sim/car_effect_inputs.h"
#include "sim/car_effect_state.h"
#include "sim/car_sound_constants.h"
#include "sim/course.h"
#include "sim/engine_bank.h"
#include "sim/sound_heard.h"
#include "sim/sound_space.h"
#include "sim/voice_api.h"

namespace kamata::sim {

// The groups and the timers of the surface sounds: the road's rumble (0x68) and the ride (0x76) on the first surface, the gravel (0x67) and the other ride (0x7A) on the second.
inline constexpr std::int32_t kRoadGroup = 0x68, kRideGroup = 0x76, kGravelGroup = 0x67, kGravelRideGroup = 0x7A;
inline constexpr std::int32_t kSurfaceTimerStart = 0xF0, kSurfaceKindRoad = kNotedNone, kRideTimerStart = 0x1E;

// 0x29D150: the sound of the surface under a car. The volume follows its speed (to 0xB332 above the ceiling) and its distance. On the first surface the road's voice (held by
// the car's handle) starts when it is not playing, noting its timer and kind, and the ride's voice starts when it neither plays nor is on; on the second the gravel starts as
// a one-shot, the road's voice is stopped if it plays and the ride is turned off, and the other ride's voice starts when it does not play.
template <SoundTables Tables, class Start>
void soundCarSurface(Tables& tables, CarEffectVoices& voices, const EffectCar& record, const SurfaceConstants& k, float volumeCap, Start start) {
  std::int32_t volume = effectSpeedLoudness(record.speed, k.volumeCeiling, k.volumeScale, 0xB332);
  volume = speedVolume(record.distance, 1.0f, volume, volumeCap, true);
  if (volume == 0) return;
  if (record.surface == 1) {
    if ((tables.handle(voices.surface).word & kHandlePlaying) == 0) {
      start(kRoadGroup, -1, volume, record.pan, 0, voices.surface, 0);
      voices.surfaceTimer = kSurfaceTimerStart;
      voices.surfaceKind = kSurfaceKindRoad;
    }
    if ((tables.handle(voices.ride).word & kHandlePlaying) == 0 && voices.rideActive == 0) {
      start(kRideGroup, -1, volume, record.pan, 0, voices.ride, 0);
      voices.rideTimer = kRideTimerStart;
      voices.rideActive = 1;
    }
  } else if (record.surface == 2) {
    start(kGravelGroup, -1, volume, record.pan, 1, 0, 0);
    const std::uint32_t word = tables.handle(voices.surface).word;
    voices.rideActive = 0;
    if ((word & kHandlePlaying) != 0) {
      stopHandleAt(tables, voices.surface);
      voices.surfaceTimer = 0;
    }
    if ((tables.handle(voices.ride).word & kHandlePlaying) == 0) {
      start(kGravelRideGroup, -1, volume, record.pan, 0, voices.ride, 0);
      voices.rideTimer = kRideTimerStart;
    }
  }
}


// The groups of a contact (a bump below a closing speed of 3, a scrape below 10, a crash above), the sounds a heavy car adds, and the request the crash makes.
inline constexpr std::int32_t kBumpGroup = 0x64, kScrapeGroup = 0x65, kCrashGroup = 0x66, kHeavyCarGroup = 0x110, kHeavierCarGroup = 0x112, kContactTimer = 0x14;
inline constexpr std::int32_t kCrashRequestId = 0x1F45;

// 0x29D3C8: the sound of a car against the car its listener's view follows. Nothing for the second player's car when the view follows the first player. The closing speed along the
// line between the two cars (the dot product of their relative motion with the normalised direction, its size) sets the volume and the group; above 5 the car's ride voice starts
// and its timer is set; the pan is the other car's one screen, else the listener's pan to the point halfway between the cars (and the volume is cut by the distance). A contact
// already sounding for this view (timer on, same view) starts the surface voice if it does not play and renews the timer; a new one notes the view, starts the group as a one-shot,
// lets go of a held surface voice, and a crash alternates the game's request (`request`: 0x2A0A50 with the id, 0xFFFF and the ramp 1) on one screen, and a heavy car (model 10, or
// above) adds its own.
template <SoundTables Tables, class Start, class Request>
void soundCarContact(Tables& tables, CarEffectVoices& voices, std::int32_t& toggle, std::int32_t player, const EffectCar& car, const EffectCar& other, const EffectListener& listener,
                     bool oneScreen, bool requestsOff, const ContactSoundConstants& k, float volumeCap, const HeadingConstants& heading, Start start, Request request) {
  if (player == 1 && listener.noted == 0) return;
  const core::Vec4 mid{(car.position.x + other.position.x) * 0.5f, (car.position.y + other.position.y) * 0.5f, (car.position.z + other.position.z) * 0.5f, 1.0f};
  const core::Vec4 line = core::normalize({other.position.x - car.position.x, other.position.y - car.position.y, other.position.z - car.position.z, 1.0f});
  const core::Vec4 relative{car.motion.x - other.motion.x, car.motion.y - other.motion.y, car.motion.z - other.motion.z, 0.0f};
  const float dot = core::innerProduct(relative, line);
  const float closing = 0.0f < dot ? dot : -dot;
  const float loudness = (closing + closing) * k.loudnessScale + k.loudnessBase;
  std::int32_t volume = k.loudnessCeiling < loudness ? 0xFFFF : core::softFloatToInt32(loudness);
  const std::int32_t group = closing < 3.0f ? kBumpGroup : (closing < 10.0f ? kScrapeGroup : kCrashGroup);
  if (5.0f < closing) {
    if ((tables.handle(voices.ride).word & kHandlePlaying) == 0) start(kRideGroup, -1, volume, car.pan, 0, voices.ride, 0);
    voices.rideTimer = kRideTimerStart;
  }
  std::int32_t pan;
  if (oneScreen) {
    pan = other.pan;
  } else {
    pan = panOfSource(listener.angle, listener.position, mid, heading, k.pan);
    volume = speedVolume(car.distance, 1.0f, volume, volumeCap, true);
  }
  if (voices.surfaceTimer != 0 && voices.surfaceKind == listener.noted) {
    if ((tables.handle(voices.surface).word & kHandlePlaying) == 0) start(kRoadGroup, -1, volume, pan, 0, voices.surface, 0);
    voices.surfaceTimer = kContactTimer;
    return;
  }
  voices.surfaceTimer = kContactTimer;
  voices.surfaceKind = listener.noted;
  start(group, -1, volume, pan, 1, 0, 0);
  if ((tables.handle(voices.surface).word & kHandleHolds) != 0) stopHandleAt(tables, voices.surface);
  if (group == kCrashGroup && oneScreen && !requestsOff) {
    request(kCrashRequestId + toggle, 0xFFFF, 1);
    toggle ^= 1;
  }
  if (group == kScrapeGroup || group == kCrashGroup) {
    if (car.model == 10) start(kHeavyCarGroup, -1, 0xFFFF, pan, 1, 0, 0);
    else if (10 < car.model) start(kHeavierCarGroup, -1, 0xFFFF, pan, 1, 0, 0);
  }
}


// What 0x29D850 reads of the course at the car's node: the node's place (x and z) and the offsets, in the node's units, of the two edge points of the road from it, and the node's
// heading (the second table, 0x28 bytes a node).
struct LandingNode {
  float x = 0, z = 0;
  std::int16_t firstX = 0, firstZ = 0, secondX = 0, secondZ = 0;
  float heading = 0;
};

// The two edge points' words on the original's stack before it writes their x and z: it never writes y and w, and the hearing reads them (the distance, the elevation). Its stack
// holds whatever the callees left there; V0 gives both sides the same words (docs/behaviour/car-sound.md, D658).
struct LandingStack {
  core::Vec4 first, second;
};

// The sounds of a landing: group 0x64 (a bump), 0x65 (a scrape) or 0x66 (a crash) by the loudness (below 20000, below 40000, above), with the sounds a heavy car adds, and the
// surface's group 0x69 while on the edge; the ride's.
inline constexpr std::int32_t kLandingBumpLoudness = 20000, kLandingScrapeLoudness = 40000, kSurfaceGroup = 0x69, kLandingSurfaceTimer = 0x14;
inline constexpr std::int32_t kFirstEdgeKind = kNotedLanding, kSecondEdgeKind = 0x64;
inline constexpr float kRideSpeed = 22.0f;

// 0x29C580: the distance between two places in the ground plane (x and z): the square root of the sum of the squares. (The original calls the library's sqrtf when the root is a
// NaN; arithmetic.md 6.10.)
inline float groundDistance(const core::Vec4& from, const core::Vec4& to) { return core::horizontalLength(to.x - from.x, to.z - from.z); }

// 0x29D850: the landing sound of a car for a listener. The loudness follows the car's speed (above the ceiling 0xFFFF); the car's heading against its node's is folded into an
// angle, which sets the volume by a line on each side; the group is a bump, a scrape or a crash by the loudness. A car above 22 and turned past the ride angle makes the ride voice
// (stopped first). The edge of the road nearer the car (the first when strictly nearer) is the source: past its angle limit, and unless the edge's kind is already sounding, the
// group starts as the listener hears it (`heardStart`, the original's 0x2A1AC0 with the edge's volume scale; a bump or a scrape or a crash notes the kind and the timer, and a
// scrape or a crash of a model 10 car adds group 0x110, of a larger one 0x112); otherwise the surface voice starts when it does not play and its timer is renewed. The first edge's
// sounds take the listener's velocity as the source's (the original passes the listener's own record), the second the still vector the game keeps beside the cars' records.
// `start` is 0x2963F0 with the original's seven arguments.
template <SoundTables Tables, class Start>
void soundCarLanding(Tables& tables, CarEffectVoices& voices, const EffectCar& car, const LandingNode& node, const LandingStack& stack, const HearingEnd& listener, float view,
                     const core::Vec4& still, const LandingConstants& k, float volumeCap, const HearingConstants& hearing,
                     std::span<const std::int32_t, kPitchStepCount> pitchSteps, Start start) {
  const float speedLoudness = (car.speed + 1.0f) * 1400.0f;
  std::int32_t volume = k.loudnessCeiling < speedLoudness ? 0xFFFF : core::softFloatToInt32(speedLoudness);
  const std::int32_t group = volume < kLandingBumpLoudness ? kBumpGroup : (volume < kLandingScrapeLoudness ? kScrapeGroup : kCrashGroup);

  core::Vec4 first = stack.first, second = stack.second;
  first.x = node.x + static_cast<float>(node.firstX) * k.edgeScale;
  first.z = node.z + static_cast<float>(node.firstZ) * k.edgeScale;
  second.x = node.x + static_cast<float>(node.secondX) * k.edgeScale;
  second.z = node.z + static_cast<float>(node.secondZ) * k.edgeScale;
  const float firstDistance = groundDistance(car.position, first), secondDistance = groundDistance(car.position, second);

  float angle = headingOf(car.motion.x, car.motion.z, hearing.heading) - k.halfTurn;
  if (angle < 0.0f) angle += k.turn;
  angle -= node.heading + k.nodeBias;
  if (angle < 0.0f) angle += k.foldWrap;
  if (k.nodeBias <= angle) angle = k.foldBase - angle;
  if (k.halfTurn <= angle) angle = k.nodeBias - angle;

  const float loudness = static_cast<float>(volume);
  const bool rising = 0.0f < angle;
  const float amount = rising ? loudness * angle : loudness * -angle;
  const float limit = rising ? k.risingLimit : k.fallingLimit;
  if (limit < amount + (rising ? k.risingBase : k.fallingBase)) volume = 0xFFFF;
  else volume = core::softFloatToInt32(amount + (rising ? k.risingTail : k.fallingTail));

  if (k.rideAngle < angle && kRideSpeed < car.speed) {
    stopHandleAt(tables, voices.ride);
    start(kRideGroup, -1, volume, car.pan, 0, voices.ride, 0);
    voices.rideTimer = kRideTimerStart;
  }

  const bool firstNearer = firstDistance < secondDistance;
  const LandingEdge& edge = firstNearer ? k.first : k.second;
  const core::Vec4& place = firstNearer ? first : second;
  const std::int32_t kind = firstNearer ? kFirstEdgeKind : kSecondEdgeKind;
  const core::Vec4& edgeVelocity = firstNearer ? listener.velocity : still;
  const auto heard = [&](std::int32_t soundGroup, std::uint32_t loudnessWord, const core::Vec4& velocity, HandleRef handle, float scale) {
    const HeardStart words = heardStart(groupBasePitch(tables, soundGroup), loudnessWord, false, listener, {place, velocity}, view, 1.0f, scale, volumeCap, hearing, pitchSteps);
    start(soundGroup, words.pitch, words.volume, words.pan, handle == 0 ? 1 : 0, handle, 0);
  };

  if (!(angle < edge.angleLimit) && (voices.surfaceTimer == 0 || voices.surfaceKind != kind)) {
    heard(group, static_cast<std::uint32_t>(volume), edgeVelocity, 0, edge.landScale);
    voices.surfaceTimer = kLandingSurfaceTimer;
    voices.surfaceKind = kind;
    if (group != kScrapeGroup && group != kCrashGroup) return;
    if (car.model == 10) heard(kHeavyCarGroup, 0xFFFF, listener.velocity, 0, edge.landScale);
    else if (10 < car.model) heard(kHeavierCarGroup, 0xFFFF, listener.velocity, 0, edge.landScale);
    return;
  }
  if ((tables.handle(voices.surface).word & kHandlePlaying) == 0) heard(kSurfaceGroup, static_cast<std::uint32_t>(volume), edgeVelocity, voices.surface, edge.surfaceScale);
  voices.surfaceTimer = kLandingSurfaceTimer;
}

}  // namespace kamata::sim
