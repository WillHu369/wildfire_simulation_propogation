#include "simulation_common.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

#include "probability.hpp"
#include "rng.hpp"
#include "travel_time.hpp"

namespace wildfire {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Moore neighborhood, in order N, NE, E, SE, S, SW, W, NW.
// Row 0 is north, so "north" is row - 1.
constexpr int kDRow[kNeighbors] = {-1, -1, 0, 1, 1, 1, 0, -1};
constexpr int kDCol[kNeighbors] = {0, 1, 1, 1, 0, -1, -1, -1};

// Bearing of a neighbor offset, degrees clockwise from north.
double bearing_deg(int d_row, int d_col) {
  return std::atan2(static_cast<double>(d_col), static_cast<double>(-d_row)) *
         180.0 / kPi;
}

}  // namespace

SpreadAttempt try_spread(const Grid& grid,
                         const std::vector<double>& ignition_time_s,
                         std::uint64_t seed, int src, int k) {
  SpreadAttempt attempt;
  const int row = src / grid.cols;
  const int col = src % grid.cols;
  const int nrow = row + kDRow[k];
  const int ncol = col + kDCol[k];
  if (!grid.in_bounds(nrow, ncol)) return attempt;
  const int tgt = grid.index(nrow, ncol);
  const Terrain src_terrain = grid.terrain[src];
  const Terrain tgt_terrain = grid.terrain[tgt];
  // Burning or burned-out cells are not targets. Cells with only a pending
  // ignition are, and may receive an earlier arrival.
  if (!is_burnable(tgt_terrain)) return attempt;
  if (ignition_time_s[tgt] != kNeverIgnited) return attempt;

  attempt.attempted = true;
  attempt.target = tgt;

  // Slope from source to target: rise over horizontal run, + uphill.
  const bool diagonal = kDRow[k] != 0 && kDCol[k] != 0;
  const double run_m = grid.cell_size_m * (diagonal ? std::sqrt(2.0) : 1.0);
  const double rise_m = grid.elevation_m[tgt] - grid.elevation_m[src];
  const double tan_phi = rise_m / run_m;
  // Wind at the SOURCE cell, as in the CIMA reference code [REF].
  const double wind_speed = grid.wind_speed_m_s[src];
  const double wind_toward = grid.wind_direction_deg[src];
  const double bearing = bearing_deg(kDRow[k], kDCol[k]);

  // Eq. 1-2: alpha_wh = alpha_w * alpha_h; e_m from the TARGET cell's fuel
  // moisture, the fuel that has to catch.
  SpreadModifiers mods;
  mods.alpha_w = wind_probability_factor(wind_speed, wind_toward, bearing);
  mods.alpha_h = slope_probability_factor(tan_phi);
  mods.e_m = moisture_probability_factor(grid.moisture[tgt]);
  const double p = spread_probability(src_terrain, tgt_terrain, mods);
  const double r = spread_draw(seed, static_cast<std::uint64_t>(src),
                               static_cast<std::uint64_t>(tgt));
  if (!spread_succeeds(p, r)) return attempt;

  attempt.succeeded = true;
  const double wind_along =
      wind_component_along(wind_speed, wind_toward, bearing);
  // The fire travels along the ground, including the climb [REF].
  const double distance = std::hypot(run_m, rise_m);
  // Moisture of the TARGET cell, as in the CIMA reference code [REF].
  attempt.delay_s = travel_time_seconds(
      distance, nominal_speed_m_per_min(src_terrain),
      wind_speed_factor(wind_along), slope_speed_factor(tan_phi),
      moisture_speed_factor(grid.moisture[tgt]));
  return attempt;
}

long long delay_to_steps(double delay_s, double dt) {
  const long long steps = std::llround(delay_s / dt);
  return steps < 1 ? 1 : steps;
}

std::vector<StartIgnition> start_ignitions(const Grid& grid,
                                           const SimConfig& cfg) {
  if (!(cfg.timestep_s > 0.0)) {
    throw std::invalid_argument("timestep_s must be > 0");
  }
  if (cfg.max_duration_s < 0.0) {
    throw std::invalid_argument("max_duration_s must be >= 0");
  }

  std::vector<StartIgnition> starts;
  for (const Ignition& ig : cfg.ignitions) {
    const std::string where =
        "ignition (row " + std::to_string(ig.row) + ", col " +
        std::to_string(ig.col) + ")";
    if (!grid.in_bounds(ig.row, ig.col)) {
      throw std::invalid_argument(
          where + " is outside the " + std::to_string(grid.rows) + " x " +
          std::to_string(grid.cols) + " grid (rows/cols start at 0)");
    }
    const int cell = grid.index(ig.row, ig.col);
    if (!is_burnable(grid.terrain[cell])) {
      throw std::invalid_argument(
          where + " is on " + terrain_name(grid.terrain[cell]) +
          " terrain, which cannot burn");
    }
    if (ig.time_s < 0.0) {
      throw std::invalid_argument(where + " has a negative start time");
    }
    starts.push_back({cell, std::llround(ig.time_s / cfg.timestep_s)});
  }
  return starts;
}

long long last_step(const SimConfig& cfg) {
  return static_cast<long long>(
      std::floor(cfg.max_duration_s / cfg.timestep_s + 1e-9));
}

void finish_result(SimResult& res, long long step, long long max_step,
                   double dt) {
  res.hit_max_duration = step > max_step;
  if (res.hit_max_duration) step = max_step;
  res.steps = step + 1;
  res.end_time_s = static_cast<double>(step) * dt;
}

}  // namespace wildfire
