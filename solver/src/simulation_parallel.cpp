#include "simulation_parallel.hpp"

#include <exception>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "simulation_common.hpp"

namespace wildfire {
namespace {

constexpr long long kNoPending = std::numeric_limits<long long>::max();

#ifndef WILDFIRE_MIN_PARALLEL_FRONT
#define WILDFIRE_MIN_PARALLEL_FRONT 64
#endif
constexpr int kMinParallelFront = WILDFIRE_MIN_PARALLEL_FRONT;

// Out: int, this thread's ID within the OpenMP team (0 without OpenMP)
int thread_id() {
#ifdef _OPENMP
  return omp_get_thread_num();
#else
  return 0;
#endif
}

// A successful spread found in phase 2, waiting to be scheduled.
struct Arrival {
  int target = 0;
  double delay_s = 0.0;
};

// What one thread found in phase 2 of a timestep. Indexed by thread ID, and
// each thread only writes its own entry. Aligned to a 64-byte cache line so
// that neighbouring entries don't share one (false sharing).
struct alignas(64) ThreadWork {
  long long attempts = 0;
  std::vector<Arrival> arrivals;
  std::exception_ptr error;  // exceptions can't leave an OpenMP region
};

}  // namespace

bool openmp_enabled() {
#ifdef _OPENMP
  return true;
#else
  return false;
#endif
}

SimResult run_simulation_parallel(const Grid& grid, const SimConfig& cfg,
                                  int threads) {
  if (threads < 1) {
    throw std::invalid_argument("threads must be >= 1");
  }
  if (threads > 1 && !openmp_enabled()) {
    throw std::invalid_argument(
        "this build has no OpenMP, so it can only run 1 thread; rebuild "
        "with OpenMP to use more");
  }
  // Checks the settings and ignitions before anything runs.
  const std::vector<StartIgnition> starts = start_ignitions(grid, cfg);

  const int n = grid.size();
  const double dt = cfg.timestep_s;

  SimResult res;
  res.ignition_time_s.assign(n, kNeverIgnited);

  // Scheduling is the same as in run_simulation and stays on one thread:
  // earliest scheduled ignition step per cell, plus a min-heap of events.
  std::vector<long long> pending_step(n, kNoPending);
  using Event = std::pair<long long, int>;  // (step, cell)
  std::priority_queue<Event, std::vector<Event>, std::greater<Event>> events;
  int pending_cells = 0;

  auto schedule = [&](int cell, long long step) {
    if (step >= pending_step[cell]) return;  // keep the earlier arrival
    if (pending_step[cell] == kNoPending) ++pending_cells;
    pending_step[cell] = step;
    events.push({step, cell});
  };

  for (const StartIgnition& start : starts) schedule(start.cell, start.step);

  const long long max_step = last_step(cfg);

  std::vector<int> newly_ignited;
  std::vector<ThreadWork> work(threads);
  long long step = 0;

  for (; step <= max_step; ++step) {
    const double t = static_cast<double>(step) * dt;

    // 1. Activate cells whose scheduled ignition time has arrived (one
    //    thread, as in run_simulation).
    newly_ignited.clear();
    while (!events.empty() && events.top().first <= step) {
      const auto [event_step, cell] = events.top();
      events.pop();
      if (res.ignition_time_s[cell] != kNeverIgnited) continue;
      if (event_step != pending_step[cell]) continue;  // stale entry
      res.ignition_time_s[cell] = t;
      pending_step[cell] = kNoPending;
      --pending_cells;
      newly_ignited.push_back(cell);
    }
    res.cells_ignited += static_cast<int>(newly_ignited.size());

    // 2. Each newly ignited cell tries each eligible neighbour exactly once,
    //    with the cells split across threads. The threads only read the
    //    grid, the ignition times and newly_ignited; each writes only its
    //    own work[tid].
    for (ThreadWork& w : work) {
      w.attempts = 0;
      w.arrivals.clear();
    }
    const int front = static_cast<int>(newly_ignited.size());

#pragma omp parallel num_threads(threads) if (front >= kMinParallelFront)
    {
      const int tid = thread_id();
      ThreadWork& mine = work[tid];
      long long attempts = 0;  // local, so the hot loop doesn't touch work[]

#pragma omp for schedule(static)
      for (int i = 0; i < front; ++i) {
        try {
          const int src = newly_ignited[i];
          for (int k = 0; k < kNeighbors; ++k) {
            const SpreadAttempt attempt =
                try_spread(grid, res.ignition_time_s, cfg.seed, src, k);
            if (!attempt.attempted) continue;
            ++attempts;
            if (!attempt.succeeded) continue;
            mine.arrivals.push_back({attempt.target, attempt.delay_s});
          }
        } catch (...) {
          if (!mine.error) mine.error = std::current_exception();
        }
      }

      mine.attempts = attempts;
    }

    // 3. Merge every thread's results on one thread, in thread order. The
    //    earliest arrival wins in schedule(), so the order doesn't change
    //    the outcome, and the counters add up to the serial ones.
    for (ThreadWork& w : work) {
      if (w.error) std::rethrow_exception(w.error);
      res.spread_attempts += w.attempts;
      for (const Arrival& arrival : w.arrivals) {
        ++res.successful_spreads;
        if (res.min_travel_time_s < 0.0 ||
            arrival.delay_s < res.min_travel_time_s) {
          res.min_travel_time_s = arrival.delay_s;
        }
        if (arrival.delay_s < 2.0 * dt) ++res.short_crossings;
        schedule(arrival.target, step + delay_to_steps(arrival.delay_s, dt));
      }
    }

    // Ignited cells never retry, so with nothing scheduled the run is over.
    if (pending_cells == 0) break;
  }

  finish_result(res, step, max_step, dt);
  return res;
}

}  // namespace wildfire
