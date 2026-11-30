#pragma once
// 0x2133E8: one tick of the engine and drivetrain of a car: the torque from the revs and the throttle, the revs that follow, and
// the speed the driven wheels would have. Ported from the instruction order (the decompiler reassociates a product). The roles
// are assumed from the arithmetic; the names say what each value does in it, not what the game calls it. A pure function of
// values; the stage that fills it from the car and the engine data is stepCarEngine (engine_stage.h).

namespace kamata::sim {

// The scalars of the engine data record the car points at (engine_data_record.h; read only here).
struct EngineScalars {
  float redline;      // the revs never go above this
  float idle;         // nor below this
  float outputScale;  // the output revs are the revs times this
  float inertia;
  float drag;         // scales the engine braking
  float drive;        // scales the torque that goes to the wheels
};

// The game's float constants used by the function (globals; the order is that of their addresses, which the thunk reads).
struct EngineConstants {
  float clutchThreshold;
  float brakingScale;
  float signalGain;
  float limitNegative;
  float limitPositive;
  float powerScale;
  float powerDivisor;
  float engagementThreshold;
  float boostScale;
  float slipGain;
  float revsDivisorDriven;
  float inertiaOffset;
  float revsDivisorFree;
  float revsDivisorOpen;
  float limitScale;
};

// What the function reads from the car and its data.
struct EngineInputs {
  EngineScalars data;
  EngineConstants constants;
  float dt;
  int gameMode;        // below 2 the open engine has half the inertia
  bool driven;         // a flag of the car: the wheels are driven
  float gearRatio;     // the ratio of the gear in use
  float torqueCurve;   // the torque curve at the revs (0x213338)
  float revs;
  float clutch;
  float engagement;
  float boost;
  float wheelSpeed;
  float signal;
  float lateral;
  float angularSpeed;  // only read when the wheels are driven
};

// What it writes back (the torque curve value it was given is stored too, by the caller).
struct EngineResult {
  float revs;
  float outputRevs;
  float angularSpeed;
  float angularAcceleration;
  float torque;           // the torque with the clutch and braking added
  float braking;
  float driveTorque;
  float wheelTorque;
  float clutchTorque;
  float drivenSpeed;
  float slipRate;
};

namespace engine_detail {

constexpr float kSixty = 60.0f;  // revs per minute to per second

// The engine braking: from the revs above idle, softened at low signal and reversed in some lateral states.
inline float engineBraking(const EngineInputs& in) {
  const EngineScalars& e = in.data;
  const EngineConstants& k = in.constants;
  if (!(0.0f < in.revs && (in.clutch < k.clutchThreshold || e.redline <= in.revs))) return 0.0f;
  const float base = -(((in.revs - e.idle) * k.brakingScale) * e.drag);
  float braking = base;
  if (in.signal < 20.0f) braking = base * (in.signal * k.signalGain + (1.0f - in.engagement * 0.5f) * 0.5f);
  if (1.0f < in.signal) {
    if (in.lateral < 0.0f) {
      if (k.limitNegative < -in.lateral) braking = -braking;
    } else if (k.limitPositive < in.lateral) {
      braking = -braking;
    }
  }
  return braking;
}

struct Spin {
  float angularSpeed;
  float revs;
};

// The revs of an engine the wheels do not drive: the angular speed grows by the acceleration over dt and the revs follow.
inline Spin freeRunningSpin(float revs, float idle, float divisor, float acceleration, float dt) {
  const float angularSpeed = (((revs - idle) / kSixty) * divisor) + acceleration * dt;
  return {angularSpeed, (angularSpeed * kSixty) / divisor + idle};
}

}  // namespace engine_detail

inline EngineResult updateEngine(const EngineInputs& in) {
  using namespace engine_detail;
  const EngineScalars& e = in.data;
  const EngineConstants& k = in.constants;
  EngineResult out{};
  const float curveTorque = e.redline <= in.revs ? 0.0f : in.torqueCurve;
  const float braking = engineBraking(in);
  const float torque = curveTorque * in.clutch + braking;
  const float driveTorque = (torque * in.gearRatio) * e.drive;
  const float wheelTorque = (driveTorque * k.powerScale) / k.powerDivisor;
  out.braking = braking;
  out.driveTorque = driveTorque;
  out.wheelTorque = wheelTorque;
  out.torque = torque;

  Spin spin;
  if (k.engagementThreshold < in.engagement) {
    if (in.driven) {
      const float boost = (in.engagement * in.boost) * k.boostScale;
      const float slip = (((in.wheelSpeed * (in.gearRatio * e.drive)) - in.angularSpeed) / in.dt) * k.slipGain;
      out.angularAcceleration = (torque * (1.0f - boost)) / e.inertia + slip * boost;
      spin.angularSpeed = in.angularSpeed + out.angularAcceleration * in.dt;
      spin.revs = (spin.angularSpeed * kSixty) / k.revsDivisorDriven + e.idle;
      out.clutchTorque = wheelTorque * in.engagement;
    } else {
      out.angularAcceleration = torque / (e.inertia + k.inertiaOffset);
      spin = freeRunningSpin(in.revs, e.idle, k.revsDivisorFree, out.angularAcceleration, in.dt);
      out.clutchTorque = 0.0f;
    }
  } else {
    out.angularAcceleration = torque / (in.gameMode < 2 ? e.inertia * 0.5f : e.inertia);
    spin = freeRunningSpin(in.revs, e.idle, k.revsDivisorOpen, out.angularAcceleration, in.dt);
    out.clutchTorque = 0.0f;
  }
  out.drivenSpeed = spin.angularSpeed / (in.gearRatio * e.drive);
  out.slipRate = (in.wheelSpeed - out.drivenSpeed) / in.dt;

  if (e.redline < spin.revs) {
    spin.revs = e.redline;
    spin.angularSpeed = ((e.redline - e.idle) / kSixty) * k.limitScale;
  }
  if (spin.revs < e.idle) spin.revs = e.idle;
  out.revs = spin.revs;
  out.angularSpeed = spin.angularSpeed;
  out.outputRevs = spin.revs * e.outputScale;
  return out;
}

}  // namespace kamata::sim
