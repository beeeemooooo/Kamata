#include "sim/light_trails.h"

#include <cstddef>

#include "sim/car_draw_frames.h"
#include "sim/light_trails_step.h"
#include "sim/sim_fault.h"
#include "sim/status_slot.h"
#include "sim/trail_levels.h"

namespace kamata::sim {
namespace {

std::int32_t listedSlots(const SimState& state) {
  std::array<std::int8_t, kStatusSlotsMax> indices{};
  for (std::size_t i = 0; i < indices.size(); ++i) indices[i] = state.status[i].index;
  return statusSlotsListed(indices);
}

// The ring's matrix is the draw matrix times the world-to-view matrix, its x, y and z lanes moved by the pull (a point's w stays 1).
core::Mat4 pulledRows(const core::Mat4& m, float pull) {
  core::Mat4 out;
  for (std::size_t r = 0; r < 4; ++r) out.row[r] = {m.row[r].x * pull, m.row[r].y * pull, m.row[r].z * pull, m.row[r].w};
  return out;
}

// The write into the update's state (register row D411, the D73 precedent): the view's levels of every slot and the ring's counter.
void writeTrailLevels(SimState& state, std::size_t view, const std::array<TrailLevels, kTrailSlots>& levels, std::uint32_t counter) {
  state.facts.trailLevels[view] = levels;
  state.words.trailCounter = counter;
}

}  // namespace

void stepLightTrails(LightTrails& trails, SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const DrawSelection& selection, const CameraState& camera, bool lampRefreshed, std::int32_t view) {
  if (view < 0 || view >= static_cast<std::int32_t>(kTrailViews)) throw SimFault("light trails: a view with no bank");
  LightTrails next = trails;   // a refusal below leaves the record as it was and the state untouched: everything is written at the end
  std::array<TrailLevels, kTrailSlots> levels = state.facts.trailLevels[static_cast<std::size_t>(view)];
  std::uint32_t counter = state.words.trailCounter;
  const std::int32_t listed = listedSlots(state);
  // The camera's buttons (0x200E28 -> 0x229020): every listed slot is asked to refresh.
  if (lampRefreshed)
    for (std::int32_t slot = 0; slot < listed; ++slot) next.rings[static_cast<std::size_t>(slot)].resetPending = true;
  // The viewer, when the draw hands it to the car pass (0x218968 -> 0x229138(view, view)): the view's slot is asked to refresh.
  if (selection.refreshesViewer && selection.viewer >= 0 && selection.handedToCarPass[static_cast<std::size_t>(selection.viewer)]) {
    if (data.carBodies[static_cast<std::size_t>(selection.viewer)].player != static_cast<std::uint32_t>(view)) throw SimFault("light trails: the viewer's status slot is not the view's, which the draw's refresh names");
    next.rings[static_cast<std::size_t>(view)].resetPending = true;
  }
  const Projection projection = projectionOf(camera, draw.cull.projectionYScale, draw.cull.projectionDepthMax);
  const float pull = trailPull(projection, draw.cull.trailDepthBias);
  next.cars = {};
  for (std::int32_t k = 0; k < selection.handedOrder.count; ++k) {
    const auto car = static_cast<std::size_t>(selection.handedOrder.cars[static_cast<std::size_t>(k)]);
    const std::uint32_t slotNumber = data.carBodies[car].player;
    if (slotNumber >= static_cast<std::uint32_t>(listed)) throw SimFault("light trails: a car the draw hands over has no listed status slot");
    const std::size_t slot = slotNumber;
    TrailRing& ring = next.rings[slot];
    TrailLevels& bank = levels[slot];
    // The depth the car pass gives the bank: the car's depth over the focal length, 1.0 for a car it did not draw (the cull's), and 1.0 while the camera has no pose (the intro's view is K6's).
    float depth = camera.posed ? selection.cars[car].depth : 1.0f;
    if (ring.resetPending) {
      for (auto& channel : bank.levels) channel = {};
      ring.resetPending = false;
      counter = 1;
      depth = 1.0f;
    }
    if (counter >= static_cast<std::uint32_t>(kTrailCounterLimit)) throw SimFault("light trails: the ring's counter is outside 0 to 15");
    const std::size_t newest = counter / 2;
    std::array<std::uint8_t, 3> written{};
    if (camera.posed) {
      const core::Mat4 bodyToView = core::rotateRows(camera.worldToView, frames[car].pose);
      ring.entries[newest].localToView = pulledRows(bodyToView, pull);
      ring.written = static_cast<std::uint8_t>(ring.written | (1u << newest));
      if (!(depth < 0.0f || depth >= 1.0f)) written = trailLevelsOf(state.status[slot], -bodyToView.row[2].z, depth);
    }
    for (std::size_t c = 0; c < kTrailChannels; ++c) bank.levels[c][newest] = written[c];
    next.cars[car].newest = static_cast<std::uint8_t>(newest);
    next.cars[car].drawn = camera.posed && !(bank.finished[0] != 0 && bank.finished[1] != 0 && bank.finished[2] != 0);
  }
  trails = next;
  writeTrailLevels(state, static_cast<std::size_t>(view), levels, counter);
}

}  // namespace kamata::sim
