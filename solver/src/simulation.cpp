#include "simulation.hpp"

#include <functional>
#include <limits>
#include <queue>
#include <utility>

#include "simulation_common.hpp"

namespace wildfire {
namespace {

constexpr long long kNoPending = std::numeric_limits<long long>::max();

}  // namespace

SimResult run_simulation(const Grid& grid, const SimConfig& cfg) {
  // Checks the settings and ignitions before anything runs.
  const std::vector<StartIgnition> starts = start_ignitions(grid, cfg);

  const int n = grid.size();
  const double dt = cfg.timestep_s;

  SimResult res;
  res.ignition_time_s.assign(n, kNeverIgnited);

  // Earliest scheduled ignition step per cell, plus a min-heap of events.
  // A heap entry is stale if the cell already ignited or a newer, earlier
  // arrival replaced it; stale entries are skipped when popped.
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
  long long step = 0;

  for (; step <= max_step; ++step) {
    const double t = static_cast<double>(step) * dt;

    // 1. Activate cells whose scheduled ignition time has arrived.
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

    // 2. Each newly ignited cell tries each eligible neighbor exactly once.
    for (const int src : newly_ignited) {
      for (int k = 0; k < kNeighbors; ++k) {
        const SpreadAttempt attempt =
            try_spread(grid, res.ignition_time_s, cfg.seed, src, k);
        if (!attempt.attempted) continue;
        ++res.spread_attempts;
        if (!attempt.succeeded) continue;

        ++res.successful_spreads;
        if (res.min_travel_time_s < 0.0 ||
            attempt.delay_s < res.min_travel_time_s) {
          res.min_travel_time_s = attempt.delay_s;
        }
        if (attempt.delay_s < 2.0 * dt) ++res.short_crossings;

        schedule(attempt.target, step + delay_to_steps(attempt.delay_s, dt));
      }
    }

    // 3. Ignited cells never retry: spread is decided once, at ignition.
    // With nothing left scheduled, no further cell can ever ignite.
    if (pending_cells == 0) break;
  }

  finish_result(res, step, max_step, dt);
  return res;
}

bool timestep_too_coarse(const SimResult& result) {
  return result.successful_spreads > 0 &&
         static_cast<double>(result.short_crossings) >
             kMaxShortCrossingShare *
                 static_cast<double>(result.successful_spreads);
}

}  // namespace wildfire
