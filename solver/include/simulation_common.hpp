#pragma once

#include <cstdint>
#include <vector>

#include "config.hpp"
#include "grid.hpp"
#include "simulation.hpp"

namespace wildfire {

// Pieces shared by the serial (run_simulation) and OpenMP
// (run_simulation_parallel) loops, so both compute exactly the same thing
// and differ only in how the work of a timestep is divided up.

// Each cell tries its 8 neighbours (Moore neighbourhood).
constexpr int kNeighbors = 8;

// One spread attempt from a burning cell toward one neighbour.
struct SpreadAttempt {
  bool attempted = false;  // the neighbour exists, can burn, not yet ignited
  bool succeeded = false;  // the random draw passed (PPR Eq. 1)
  int target = -1;         // neighbour's flat index (set if attempted)
  double delay_s = 0.0;    // travel time to it, s (PPR Eq. 3-6), if succeeded
};

// In:  grid (Grid): static environment
//      ignition_time_s (vector<double>): ignition time so far per cell,
//        kNeverIgnited if not yet ignited
//      seed (uint64): run seed
//      src (int): flat index of the newly ignited cell
//      k (int, 0-7): neighbour N, NE, E, SE, S, SW, W, NW
// Out: SpreadAttempt; attempted = false if the neighbour is off the grid,
//      can't burn, or has already ignited
// Why: the physics of one spread attempt: slope, wind (SOURCE cell) and
//      moisture (TARGET cell) modify Table 1's probability (Eq. 1-2), a
//      random draw decides it, and the travel time follows (Eq. 3-6).
//      Only reads its inputs, so threads can call it at the same time.
SpreadAttempt try_spread(const Grid& grid,
                         const std::vector<double>& ignition_time_s,
                         std::uint64_t seed, int src, int k);

// In:  delay_s (double, s): travel time; dt (double, s): timestep
// Out: long long, whole timesteps: rounded to nearest, at least 1 [OURS],
//      so fire never crosses a cell within the step it ignited
long long delay_to_steps(double delay_s, double dt);

// A cell that ignites at the start of the run, and the step it ignites at.
struct StartIgnition {
  int cell = 0;
  long long step = 0;
};

// In:  grid (Grid); cfg (SimConfig)
// Out: vector<StartIgnition>, one per cfg.ignitions entry, in order
// Why: checks the run settings and the ignition points before any
//      simulation starts.
// Throws std::invalid_argument if timestep_s <= 0, max_duration_s < 0, or an
// ignition is outside the grid, on non-burnable terrain, or at a negative
// time.
std::vector<StartIgnition> start_ignitions(const Grid& grid,
                                           const SimConfig& cfg);

// In:  cfg (SimConfig)
// Out: long long, the last step the run may reach (max_duration_s / dt)
long long last_step(const SimConfig& cfg);

// In:  res (SimResult, filled in by the loop); step (long long): step the
//      loop stopped at; max_step (long long): last_step(cfg); dt (double, s)
// Out: none; sets res.hit_max_duration, res.steps and res.end_time_s
void finish_result(SimResult& res, long long step, long long max_step,
                   double dt);

}  // namespace wildfire
