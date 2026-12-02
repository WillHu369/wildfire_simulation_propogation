# Wildfire Solver

This is a C++17 implementation of a simplified PROPAGATOR model (Trucchia et al. 2020), with a serial version and an OpenMP parallel version for one machine. It reads a scenario folder (a `settings.json` plus per-cell CSV layers), simulates fire spread, and writes the ignition grid described in [`docs/INPUTS_OUTPUTS.md`](../docs/INPUTS_OUTPUTS.md). Both versions give exactly the same results.

## Build and test

```sh
cd solver
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Any CMake generator works. `-G Ninja` is just what was used during development. On Windows with Strawberry Perl's MinGW, put `C:\Strawberry\c\bin` on `PATH` before running the executables, or they exit with code 127 (missing runtime DLLs).

CMake finds OpenMP automatically (GCC and MSVC have it built in). If it can't, everything still builds with a warning, but the parallel version is limited to 1 thread. Without CMake, one command builds the solver:

```sh
g++ -std=c++17 -O3 -fopenmp -Isolver/include solver/src/*.cpp -o wildfire_solver
```

## Run

The solver takes a scenario folder (or the `settings.json` inside it), an output folder, and optionally `--threads N`. Without `--threads` the serial version runs; with it, the OpenMP version runs on N threads. Outputs mirror the input layout under `outputs/serial/` or `outputs/parallel/`:

```sh
# serial
solver/build/wildfire_solver inputs/examples/size_032/moisture_0 outputs/serial/examples/size_032/moisture_0
# OpenMP, 4 threads
solver/build/wildfire_solver inputs/examples/size_032/moisture_0 outputs/parallel/examples/size_032/moisture_0 --threads 4
```

The solver writes two files to the output folder:

- `ignition_time_s.csv`: seconds since the start for each cell, or `-1` if the cell never ignited. Three decimals, same layout as the inputs.
- `metadata.json`: model name, `solver` (`serial` or `parallel`), grid size, end time, compute wall time (`wall_time_s`, the simulation only, not reading or writing files), `threads`, fastest cell crossing (`min_travel_time_s`), crossings shorter than two timesteps (`short_crossings`), summary counts, and the settings used.

How long a cell is *shown* burning is up to the visualizer; the solver does not output it.

## Scenario folder

| File | Contents | Units | Required |
|---|---|---|---|
| `settings.json` | Run settings (below) | | **yes** |
| `terrain_type.csv` | Terrain ID per cell (0–6, see below) | | **yes** |
| `elevation_m.csv` | Elevation per cell | m | no (flat) |
| `fuel_moisture.csv` | Fuel moisture per cell | fraction 0–1 | no (0, dry) |
| `wind_speed_kmh.csv` | Wind speed per cell | km/h | no (0) |
| `wind_from_deg.csv` | Direction the wind blows **from**, clockwise from north | degrees | no (0) |
| `water_mask.csv` | Visualizer only; ignored by the solver (water is terrain 6) | | no |

All CSVs have the same rows and columns as `terrain_type.csv`. Row 0 is the north edge and column 0 is the west edge. Internally the solver converts wind to m/s and to the direction it blows *toward*.

### settings.json

```json
{
  "ignition_points": [[118, 32]],
  "timestep_s": 1.0,
  "max_duration_s": 21600.0,
  "seed": 0,
  "burn_duration_s": 600.0,
  "cell_size_m": 30.0
}
```

| Key | Meaning | Default |
|---|---|---|
| `ignition_points` | List of `[row, col]` cells that ignite at `t = 0` | **required** (at least one) |
| `timestep_s` | Timestep, s. Arrival times are rounded to whole steps, so keep it well below a typical cell crossing; the solver prints a `warning:` if more than 5 % of crossings take under two timesteps | 1 |
| `max_duration_s` | Hard stop, s | 3600 |
| `seed` | Random seed (non-negative integer) | 67 |
| `cell_size_m` | Cell width, m | 20 |
| `burn_duration_s` | Visualizer only; ignored by the solver | |

**When something is missing:** an optional setting or layer file falls back to its default, and the solver prints a `note:` line for each one. An unknown key (for example, a typo) also gets a `note:` but doesn't stop the run.

**Errors.** The run stops with exit code 1 and a message naming the file (and line, where there is one) before any simulation starts, when:

- `settings.json` is missing, isn't valid JSON, or isn't a JSON object;
- `ignition_points` is missing, empty, or not a list of `[row, col]` non-negative integer pairs;
- a setting has the wrong type or is out of range (`timestep_s` and `cell_size_m` must be > 0, `max_duration_s` ≥ 0);
- `terrain_type.csv` is missing or contains an ID that isn't 0–6;
- a layer file has the wrong size, ragged rows, non-numbers, or out-of-range values (moisture outside 0–1, negative wind speed);
- an ignition point is outside the grid or on non-burnable terrain.

**Terrain IDs:**

| ID | Terrain |
|---:|---|
| 0 | Broadleaves |
| 1 | Shrubs |
| 2 | Grassland |
| 3 | Fire-prone conifers |
| 4 | Agro-forestry |
| 5 | Not fire-prone forest |
| 6 | Non-vegetated: roads, water, bare ground (never burns) |

`inputs_test/` holds the old `config.txt` starter scenario. The solver no longer reads that format.

## Code layout

Each function in the headers has a short In / Out / Why comment.

| File | Contents |
|---|---|
| `terrain.*` | Terrain enum, PPR Table 1 (`p_n`, `v_n`), stored as printed in the paper |
| `probability.*` | PPR Eq. 1 and the spread decision (`r < p`) |
| `rng.hpp` | Deterministic draw keyed by (seed, source cell, target cell). It does not depend on processing order or thread, which is what lets the serial and parallel versions agree exactly. |
| `travel_time.*` | PPR Eq. 3–6 |
| `grid.hpp` | Per-cell layers: terrain, elevation, moisture, wind speed and direction |
| `simulation_common.*` | Shared by both loops: one spread attempt's physics (`try_spread`), start-up checks, rounding to timesteps |
| `simulation.*` | Serial fixed-timestep loop: activate, spread once, stop when nothing is pending |
| `simulation_parallel.*` | OpenMP version of the loop (`--threads`), same results as the serial one |
| `json.*` | Small dependency-free JSON parser for `settings.json` |
| `config.*` | Reads `settings.json` and locates the layer files |
| `io.*` | Reads the CSV layers (with unit conversion), writes the outputs |
| `main.cpp` | Command-line entry point |

## Draft limitations

- **Slope** is implemented in both places it appears in the paper:
  - *Probability* (Fig. 6): `alpha_h = 2^tanh((3·tanφ)²·sign(tanφ))`, from the CIMA reference code, which reproduces the figure (0.5 steep downhill, 1 flat, 2 steep uphill). It enters Eq. 1 as `alpha_w · alpha_h`, as in the paper's Eq. 2 (the reference code additionally damps this product; we don't).
  - *Speed* (Eq. 6): clamped to 0.01–10×, and the travel distance runs along the ground, √(run² + rise²), both as in the reference code. Without the clamp, cliff-like cells give near-instant crossings.
- **Wind** is implemented in both places, using the burning (source) cell's wind:
  - *Probability* (Fig. 7): `alpha_w` from the CIMA reference code: an S-shaped wind-speed term (km/h, capped at 60) sets an eccentricity `a`, and `(1 + a)(1 − a²) / (1 − a·cos θ)` stretches the fire downwind (up to 2.70× downwind, down to 0.59× upwind). It matches Fig. 7 up to about 20 km/h; above that the figure keeps growing (to ~4 at 100 km/h) while the code stays capped. We follow the code.
  - *Speed* (Eq. 5): clamped to 0.01–10×, as in the reference code (binds above ~46 km/h of tailwind).
- **Moisture** is implemented in both places, using the target cell's fuel moisture (a fraction, 0.08 = 8 %):
  - *Probability* (Fig. 9): `e_m` is the reference code's default (`p_moisture_trucchia`): a 5th-degree polynomial in the ratio moisture ÷ 0.3 (the moisture of extinction), clamped to 0–1. 1 when dry, 0.78 at 8 %, ≈0 at 30 % and above. It multiplies the probability after the wind/slope exponent (Eq. 1). Fig. 9 itself is the code's optional cubic (`p_moisture_baghino`) on the same ratio, up to 0.19 lower in the middle (0.62 at 8 %); we follow the code's default, as for wind.
  - *Speed* (Eq. 4): `exp(−0.014·M)` with M as a fraction, as the project handoff reads the paper and as the reference code does (its config takes percent and divides by 100 first). That makes it ≈0.999 at 8 %, so moisture acts almost entirely through `e_m`.
- **Arrival times are rounded** to the nearest timestep, with a minimum of 1 step.
