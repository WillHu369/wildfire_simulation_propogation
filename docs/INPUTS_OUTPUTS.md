# Solver Inputs and Outputs

The agreed file formats between the generator/visualizer and the solver.

## Folder layout

Each scenario is a folder under `inputs/examples/<name>/`. The examples come in two fuel moisture versions, `moisture_0/` (dry, the default) and `moisture_15/` (wet), which are identical except for `fuel_moisture.csv`, so a scenario folder is `inputs/examples/<name>/moisture_<percent>/`. Results go to the matching folder under `outputs/<source>/examples/<name>/`, where `<source>` is `serial` (C++ serial solver), `parallel` (parallel solver), `serial_ensemble` or `parallel_ensemble` (many seeds of that solver combined), or `mocks` (the visualizer's mock spread). For example, the serial solver writes `inputs/examples/size_032` → `outputs/serial/examples/size_032`. The visualizer lets you pick the source and whether to show a single run or the ensemble, and shows terrain only for a scenario that has no run in that source.

## Inputs

All grid files are CSVs with the same rows and columns as `terrain_type.csv`. Row 0 is the north edge, column 0 is the west edge, and storage is row-major.

| File | Contents | Units | Used by |
|---|---|---|---|
| `settings.json` | Run settings (below) | | solver, visualizer |
| `terrain_type.csv` | Terrain ID per cell (see below) | integer 0–6 | solver, visualizer |
| `elevation_m.csv` | Elevation | m | solver, visualizer |
| `fuel_moisture.csv` | Fuel moisture | fraction 0–1 | solver, visualizer |
| `wind_speed_kmh.csv` | Wind speed | km/h | solver, visualizer |
| `wind_from_deg.csv` | Direction the wind blows **from**, clockwise from north (meteorological convention) | degrees | solver, visualizer |
| `water_mask.csv` | 1 where the cell is water | 0/1 | visualizer only |

Water cells have terrain ID 6 (non-vegetated), so to the solver they behave like roads or bare ground. The mask only tells the visualizer to draw them as water.

### settings.json

```json
{
  "ignition_points": [[46, 21], [48, 84]],
  "timestep_s": 1.0,
  "max_duration_s": 21600.0,
  "seed": 3,
  "burn_duration_s": 600.0,
  "cell_size_m": 30.0
}
```

| Key | Meaning | Used by |
|---|---|---|
| `ignition_points` | One or more `[row, col]` cells that ignite at `t = 0`; each must be inside the grid and burnable | solver, visualizer |
| `timestep_s` | Simulation timestep, s. Keep it well below a typical cell crossing; the solver warns if more than 5 % of crossings take under two timesteps. The examples use 1 s. The visualizer can show frames at any interval regardless. | solver |
| `max_duration_s` | Hard stop, s | solver |
| `seed` | Random seed (non-negative integer); same seed + same inputs = same fire | solver |
| `cell_size_m` | Cell width, m | solver, visualizer |
| `burn_duration_s` | Base time each ignited cell is shown burning, s. The visualizer multiplies it by the cell's terrain `burn_factor` in `visualizer/config/terrain_types.json` (for example grassland 0.4, conifers 2.0) | visualizer only |

### Terrain IDs

| ID | Terrain | Burnable |
|---:|---|:---:|
| 0 | Broadleaves | yes |
| 1 | Shrubs | yes |
| 2 | Grassland | yes |
| 3 | Fire-prone conifers | yes |
| 4 | Agro-forestry | yes |
| 5 | Not fire-prone forest | yes |
| 6 | Non-vegetated (roads, water, bare ground) | no |

The model parameters (PROPAGATOR Table 1 spread probabilities, nominal spread speeds in m/min, and equation constants) are built into the solver.

## Outputs

| File | Contents |
|---|---|
| `ignition_time_s.csv` | Seconds since the start at which each cell ignited, or `-1` if it never did. Same shape and orientation as the inputs, three decimals. |
| `metadata.json` | `model`, `solver` (`serial` or `parallel`), `scenario`, `grid` (rows, cols), `cell_size_m`, `end_time_s`, `never_ignited` (-1), `run` (wall time, `threads`, steps, fastest cell crossing `min_travel_time_s`, `short_crossings`, counts) and the `settings` used. |

### Ensemble outputs

`python -m visualizer.ensemble` runs a solver over many seeds (`seed`, `seed + 1`, ...) and writes one combined result to `outputs/<solver>_ensemble/examples/<name>/`:

| File | Contents |
|---|---|
| `ignition_time_s.csv` | Median ignition time over the runs where the cell burned, or `-1` if it burned in fewer than half of the runs. |
| `burn_probability.csv` | Fraction of runs in which the cell burned, 0–1. |
| `metadata.json` | `model`, `scenario`, `runs`, `seeds` (first, last), `grid`, `cell_size_m`, `end_time_s`, `never_ignited` and the base `settings`. |

## How the visualizer uses the outputs

The visualizer draws the terrain from the input grids. For each frame time `t`, it works out each cell's state from `ignition_time_s.csv` and the cell's burn duration (`burn_duration_s` × its terrain `burn_factor`):

| Condition | State |
|---|---|
| ignition time is `-1`, or `t <` ignition time | unburned |
| ignition time `≤ t <` ignition time + burn duration | burning |
| `t ≥` ignition time + burn duration | burned out |
