#pragma once

#include "config.hpp"
#include "grid.hpp"
#include "simulation.hpp"

namespace wildfire {

// In:  grid (Grid), cfg (SimConfig): as for run_simulation
//      threads (int, >= 1): number of OpenMP threads
// Out: SimResult, identical to run_simulation(grid, cfg) for any number of
//      threads (same ignition times, same counters)
// Why: the OpenMP version of the simulation, for single-machine speedup.
//   Every timestep has the same phases as run_simulation:
//   1. Activate cells whose ignition time has arrived (one thread).
//   2. Each newly ignited cell tries its neighbours: split across threads,
//      since nearly all the math is here. Each thread collects its
//      successful spreads in its own list.
//   3. One thread merges the lists into the schedule.
//   Splitting phase 2 is safe because it only reads the state from the
//   start of the step (cells ignite only in phase 1), each random draw
//   depends only on (seed, source cell, target cell), and the earliest
//   arrival wins no matter in which order the arrivals are merged.
// Throws std::invalid_argument for the same inputs as run_simulation, if
// threads < 1, or if threads > 1 in a build without OpenMP.
SimResult run_simulation_parallel(const Grid& grid, const SimConfig& cfg,
                                  int threads);

// Out: bool, true if this build was compiled with OpenMP (otherwise
//      run_simulation_parallel only accepts threads = 1)
bool openmp_enabled();

}  // namespace wildfire
