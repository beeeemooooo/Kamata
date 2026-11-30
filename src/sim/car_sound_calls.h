#pragma once
// The callees of the loops over the cars (the `Calls` of car_sound_loops.h) made of the functions of the other headers, with the constants of `CarSoundData`, the engines' banks
// and the course (docs/behaviour/car-sound.md 5, slice Q3d-2): the hearing of a car by a listener, its engine, its own voices, wind, landing, contact, surface, tyres, passing, marks
// and rain, each as the original calls the function with the car's record as it is now. The announcer's and the contact's requests and the pad's request are the stage's, given as
// callables; the voice start (0x2963F0) is `startSound`.
#include <cstddef>
#include <cstdint>
#include <span>

#include "sim/car_sound_data.h"
#include "sim/car_sound_loops.h"
#include "sim/course_data.h"
#include "sim/engine_voice_stage.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/voice_services.h"

namespace kamata::sim {

// What the callees read and do not change: the data (constants, the engines' banks and rows), the course, the engines' mix and the byte that lets every car sound its marks.
struct CarSoundEnvironment {
  const SoundData& sound;
  const Course& course;
  EngineMix mix;
  bool marksEverywhere = false;
};

// The callees of the loops made of the stage functions: `Services` is a `VoiceServices` (the tables, the random generator, the pan weights and the voice start), `PadAsk` the pad's request
// (0x203F78) and `Request` the announcer's request (0x2A0A50). The arguments are those of the original's calls (`CarCalls`): a callee that does not read one leaves it unnamed, and
// those that read a car's record read it from the world by the car's number, as the original's function does.
template <class Services, class PadAsk, class Request>
class CarSoundCalls {
 public:
  CarSoundCalls(Services& services, CarSoundWorld& world, const CarSoundEnvironment& env, PadAsk askPad, Request request)
      : services_(services), world_(world), env_(env), k_(env.sound.cars), askPad_(askPad), request_(request) {}

  // 0x2A1748: the car's distance, closing speed, pan, pitch offset and angles from the view's listener; true when the two are at one place on the ground.
  bool hear(std::int32_t view, std::int32_t /*car: the record is its*/, EffectCar& record) {
    const EffectListener& l = listenerOf(view);
    const Hearing h = hearSource({l.position, l.velocity}, {record.position, record.velocity}, l.angle, l.elevationAngle, k_.hearing,
                                 std::span<const std::int32_t, kPitchStepCount>(k_.pitchSteps));
    record.pan = h.pan;
    record.azimuth = h.viewDelta;
    record.elevation = h.elevation;
    record.distance = h.distance;
    record.closing = h.relativeSpeed;
    record.pitchOffset = h.pitchStep;
    return h.coincident;
  }

  // 0x29AC38 with the record's set, revs, pitch offset, pan, distance, loudness and mark loudness.
  void engine(std::int32_t view, std::int32_t car, const EffectCar& record) {
    const std::int32_t number = engineNumber(env_.sound.engineSounds, car, record.model, record.carClass);
    if (number < 0 || static_cast<std::size_t>(number) >= kEngineNumbers) throw SimFault("car sound: an engine number outside the table");
    const std::int16_t bankIndex = env_.sound.engineBankOf[static_cast<std::size_t>(number)];
    if (bankIndex < 0 || static_cast<std::size_t>(bankIndex) >= env_.sound.engineBanks.size()) throw SimFault("car sound: the engine of a car has no bank loaded");
    EngineCar engine;
    engine.speed = record.speed;
    engine.level = record.level;
    engine.percent = k_.enginePercents[static_cast<std::size_t>(number)];
    engine.scaleOneScreen = k_.engineVolume.scaleOneScreen;
    engine.scaleInMode = k_.engineVolume.scaleInMode;
    engine.volumeCap = k_.volumeCap;
    const EngineCall call{car, record.engineSet, static_cast<std::int32_t>(record.revs), record.pitchOffset, record.pan, record.distance, record.loudness, record.markLoudness};
    soundCarEngine(services_.tables, world_.engines[static_cast<std::size_t>(view)][static_cast<std::size_t>(car)], env_.sound.engineBanks[static_cast<std::size_t>(bankIndex)], call, engine, env_.mix,
                   services_.random, services_.panTable, engineVoiceStart(services_));
  }

  void roadNoise(std::int32_t /*car: the road noise is the first player's*/) {
    soundRoadNoise(services_.tables, world_.effects.road, world_.cars[0], oneScreen(), k_.road, k_.volumeCap, splitMode(), services_.random, services_.panTable, start());
  }

  void body(std::int32_t car, const EffectCar& record, std::int32_t volume) {
    soundCarBody(services_.tables, voicesOf(car), env_.sound.engineSounds, record.model, record.carClass, car, record.distance, record.bodyPitch, volume, record.pitchOffset, record.pan, k_.effectVolume,
                 k_.volumeCap, splitMode(), services_.random, services_.panTable, start());
  }

  void wind(std::int32_t car, const EffectCar& record) {
    soundCarWind(services_.tables, voicesOf(car), record.distance, -1, 0xFFFF, record.pitchOffset, record.pan, k_.volumeCap, splitMode(), services_.random, services_.panTable, start());
  }

  // 0x29D850. The two edge points' y and w are words of the original's stack that nothing writes (D658): zero here.
  void landing(std::int32_t car, std::int32_t view) {
    const EffectCar& record = world_.cars[static_cast<std::size_t>(car)];
    const EffectListener& l = listenerOf(view);
    const CourseView course(env_.course);
    const SearchNode edges = course.searchNode(record.node);  // the node's place and its two edge points' offsets
    const LandingNode node{edges.point.x, edges.point.z, static_cast<std::int16_t>(edges.edgeFirst[0]), static_cast<std::int16_t>(edges.edgeFirst[2]), static_cast<std::int16_t>(edges.edgeSecond[0]),
                           static_cast<std::int16_t>(edges.edgeSecond[2]), course.roadAngle(record.node)};
    soundCarLanding(services_.tables, voicesOf(car), record, node, LandingStack{}, HearingEnd{l.position, l.velocity}, l.angle, k_.stillVelocity, k_.landing, k_.volumeCap, k_.hearing,
                    std::span<const std::int32_t, kPitchStepCount>(k_.pitchSteps), start());
  }

  // 0x29D3C8: the car against the car the listener's view follows.
  void contact(std::int32_t car, std::int32_t view) {
    const EffectListener& l = listenerOf(view);
    if (l.noted >= world_.cars.size()) throw SimFault("car sound: a contact noted against a car outside the table");
    soundCarContact(services_.tables, voicesOf(car), world_.effects.toggle, car, world_.cars[static_cast<std::size_t>(car)], world_.cars[l.noted], l, oneScreen(), world_.mode.effectsOff, k_.contact, k_.volumeCap, k_.hearing.heading,
                    start(), request_);
  }

  void surface(std::int32_t car, std::int32_t /*view: the car's own surface*/) {
    soundCarSurface(services_.tables, voicesOf(car), world_.cars[static_cast<std::size_t>(car)], k_.surface, k_.volumeCap, start());
  }

  // 0x29CB88: the tyres of the car of the listener's number; the course node's word is that of the listener's node.
  void tyre(std::int32_t view) {
    const EffectListener& l = listenerOf(view);
    const std::uint32_t word = CourseView(env_.course).flagWord(l.node);
    soundCarTyre(services_.tables, voicesOf(view), world_.cars[static_cast<std::size_t>(view)].speed, l.speed, word, k_.tyre, splitMode(), services_.random, services_.panTable, start());
  }

  void passing(std::int32_t car, std::int32_t view) {
    soundPassingCar(services_.tables, world_.effects.passing, car, world_.cars[static_cast<std::size_t>(car)], listenerOf(view), oneScreen(), k_.passing, world_.ringNodes, splitMode(), services_.random, services_.panTable, start());
  }

  void marks(std::int32_t car, std::int32_t /*view: the car's own marks*/) {
    const CourseView course(env_.course);
    soundNodeMarks(services_.tables, voicesOf(car), car, world_.cars[static_cast<std::size_t>(car)], k_.nodeMarks, k_.volumeCap, world_.ringNodes, [&](std::int32_t node) { return course.flagWord(node); }, start(), askPad_);
  }

  void mark(std::int32_t car) {
    soundCarMark(services_.tables, world_.mode.mode, car, world_.cars[static_cast<std::size_t>(car)], world_.listeners[0], env_.marksEverywhere, k_.marksOneScreen, k_.marksSplit, k_.volumeCap, services_.random, start());
  }

  void rain(std::int32_t car) {
    const EffectCar none{};
    soundRain(services_.tables, world_.effects.rain, car, oneScreen(), car < 2 ? world_.cars[static_cast<std::size_t>(car)] : none, k_.rain, services_.panTable, start());
  }

 private:
  const EffectListener& listenerOf(std::int32_t view) const { return world_.listeners[static_cast<std::size_t>(view)]; }
  CarEffectVoices& voicesOf(std::int32_t car) { return world_.effects.cars[static_cast<std::size_t>(car)]; }
  bool oneScreen() const { return world_.mode.mode == 0; }
  bool splitMode() const { return world_.mode.mode == 1; }
  auto start() {
    return [this](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp) {
      services_.start(group, pitch, volume, pan, flag, handle, ramp);
    };
  }

  Services& services_;
  CarSoundWorld& world_;
  const CarSoundEnvironment& env_;
  const CarSoundData& k_;
  PadAsk askPad_;
  Request request_;
};

}  // namespace kamata::sim
