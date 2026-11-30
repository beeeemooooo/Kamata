#pragma once
// The bodies of the cars of a race (`SimData::carBodies`, simstate.md 7.14): what the original's set-up writes into each car's record once, made from the
// race's line-up, the specifications and the car models the loader has read. The kernels are `sim/car_body.h`'s, the same the V1 thunks of the original's
// functions call.
#include "core/status.h"
#include "load/grid_order.h"
#include "load/race_selection.h"
#include "sim/sim_data.h"

namespace kamata::load {

// Fills `data.carBodies` for the cars of `selection`: the players' (the specification of their own record, their gearbox choice), the computer cars' (the class the
// mode's plan names, the line-up's catch-up limits in two modes), then the roles. The line-up is the one `sim::setup` makes from the same words (`sim::lineUp`),
// so the cars are numbered, and sit in the pool, as its lists have them. `data` already holds the specifications, the car models, the line-up table and the
// class count; `entries` are the cars' entries (their model numbers are the bodies' classes). Fails for a selection whose players or computer cars do not
// fit the mode's line-up, naming what differs.
core::Status loadCarBodies(const RaceSelection& selection, const GridEntries& entries, sim::SimData& data);

}  // namespace kamata::load
