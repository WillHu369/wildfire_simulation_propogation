# Simulating Wildfire Spread with PROPAGATOR

A parallel C++ solver and 3D viewer for wildfire spread. Final project for CSCI 596 (Scientific Computing and Visualization) at USC, by William Hu and Adithyashailender Umesh.

**Live demo:** <https://willhu369.github.io/wildfire_simulation_propogation/>

## Introduction

When a wildfire starts, the people fighting it need to know where it will go next and how fast it will get there, and they need that answer within minutes. Simulating the full physics of a fire (combustion, heat transfer, the air flow around the flames) takes far too long for that.

[PROPAGATOR](https://doi.org/10.3390/fire3030026) (Trucchia et al., 2020), developed at the CIMA Research Foundation in Italy, takes a simpler approach that is fast enough to run while a fire is still burning. It divides the map into a grid of square cells and treats fire spread as a chance event between neighbouring cells. A burning cell may or may not set each of its neighbours on fire, and four things decide how likely that is and how quickly the fire crosses over: the vegetation (terrain type), the slope of the ground, the wind, and how wet the fuel is. A model like this, where every cell follows the same simple rules based on its neighbours, is called a cellular automaton.

Because spread is random, every run produces a slightly different fire. A single run is one possible outcome. Running the model many times and counting how often each cell burns gives a map of how likely each area is to burn, which is more useful for planning than any single run. We implement this under the name of "ensemble" run on the visualizer.

This project implements the PROPAGATOR model and builds three tools around it:

- **A solver in C++17**, in a serial version and an OpenMP parallel version. Both produce exactly the same fire, cell for cell, on any number of threads.
- **A terrain generator in Python** that builds test maps with hills, rivers, lakes, roads, vegetation and wind, from 32 × 32 up to 2048 × 2048 cells.
- **A 3D viewer in the browser** that plays the fire back over the terrain and colours the ground by vegetation, elevation, arrival time or burn probability.

The paper's authors also publish their own Python implementation, [propagator_sim](https://github.com/CIMAFoundation/propagator_sim). Where the paper shows a relationship only as a plot, we took the formula from that code. The places where we differ from the paper are listed under [Differences from the paper](#differences-from-the-paper).

## How the model works

### Inputs

A scenario is a folder with a `settings.json` file and one CSV grid per map layer. Every grid has the same number of rows and columns and holds one value per cell, with north at the top (row 0) and west on the left (column 0). The example maps use 20 m cells, so a 512 × 512 map covers about 10 × 10 km.

| File | What it holds | How the model uses it |
|---|---|---|
| `terrain_type.csv` | Terrain type of each cell, 0–6 (table below) | Sets the base chance and base speed of spread |
| `elevation_m.csv` | Height of the ground, m | Slope between neighbouring cells: fire spreads more easily and faster uphill |
| `fuel_moisture.csv` | How wet the dead vegetation is, as a fraction (0.15 = 15 %) | Wet fuel is less likely to catch fire |
| `wind_speed_kmh.csv` | Wind speed, km/h | Fire spreads more easily and faster downwind |
| `wind_from_deg.csv` | Direction the wind blows from, degrees clockwise from north | Together with the wind speed, decides which way is downwind |
| `water_mask.csv` | 1 where the cell is water | Viewer only, to draw water. To the solver, water is terrain type 6 |

Only `terrain_type.csv` is required. A missing layer falls back to flat ground, dry fuel or no wind, and the solver prints a note saying so.

| ID | Terrain type | Can burn |
|---:|---|:---:|
| 0 | Broadleaves | yes |
| 1 | Shrubs | yes |
| 2 | Grassland | yes |
| 3 | Fire-prone conifers | yes |
| 4 | Agro-forestry | yes |
| 5 | Not fire-prone forest | yes |
| 6 | Non-vegetated: roads, water, bare rock | no |

`settings.json` says where the fire starts and how the run is set up. This one is from the `size_2048_3ignitions` example:

```json
{
  "ignition_points": [[339, 1804], [1150, 1000], [1700, 350]],
  "timestep_s": 1.0,
  "max_duration_s": 21600.0,
  "seed": 0,
  "burn_duration_s": 600.0,
  "cell_size_m": 20.0
}
```

| Key | Meaning |
|---|---|
| `ignition_points` | Cells where the fire starts at time 0, as `[row, col]` |
| `timestep_s` | Length of one simulation step, s. The examples use 1 s. |
| `max_duration_s` | Simulated time after which the run stops even if the fire is still spreading, s. The examples use 6 hours. |
| `seed` | Random seed. The same seed and inputs always give the same fire; another seed gives another possible fire. |
| `cell_size_m` | Width of one cell, m |
| `burn_duration_s` | Viewer only: how long a cell is shown burning, before it is scaled by terrain type (see [Outputs](#outputs)) |

The repository includes these example scenarios in `inputs/examples/`. Each comes in a dry (`moisture_0`) and a wet (`moisture_15`) version, except the two 2048 × 2048 maps, which are dry only.

| Scenario | Size | What it shows |
|---|---|---|
| `size_032` to `size_2048` | 32 × 32 to 2048 × 2048 | Generated landscapes of increasing size with one starting point, used for the timings |
| `size_2048_3ignitions` | 2048 × 2048 | The 2048 map with three starting points, so the fire front is larger |
| `vegetation_patches` | 128 × 128 | Flat ground split into a 4 × 4 grid of patches that cycle through the six burnable terrain types |
| `steep_terrain` | 128 × 128 | Shrubland with a 500 m hill in the middle; the fire starts at the southern edge and climbs it |
| `barriers` | 128 × 128 | Grassland with a river down the middle and a road with a gap in it; a 10 km/h wind from the south pushes the fire toward the road |
| `variable_wind` | 128 × 128 | Flat grassland with a 25 km/h wind that comes from the west at the top of the map and turns to come from the south at the bottom |
| `multiple_ignitions` | 128 × 128 | A generated landscape with four starting points |

### Outputs

Results are saved under `outputs/`, in a folder that mirrors the input's path, for example `outputs/parallel/examples/size_512/moisture_0/`. The solver writes two files:

- **`ignition_time_s.csv`**: for each cell, the time in seconds from the start at which it caught fire, or `-1` if it never burned. It has the same shape as the input grids. This one grid holds the whole fire. The viewer replays it by showing each cell as burning from its ignition time for a set burn duration, then as burned out. The burn duration is `burn_duration_s` times a factor for the cell's terrain type, from 0.4 for grassland to 2.0 for conifers.
- **`metadata.json`**: a summary of the run, including the grid size, the simulated end time, the number of cells that ignited, the settings used, and the compute time `wall_time_s`. That time covers the simulation only, not reading or writing files, and the timings under [Results](#results) are based on it.

An ensemble writes a third file, `burn_probability.csv`, described under [Ensembles](#ensembles).

### The spread model

The map is a grid of cells, and each cell has eight neighbours: four at the sides and four on the diagonals. The fire spreads by three rules:

1. When a cell catches fire, it gets exactly **one** try at each neighbour that can burn and hasn't caught fire yet. It never tries again.
2. Each try asks two questions: does the fire spread to this neighbour, and if it does, how long does it take to get there?
3. A successful try doesn't set the neighbour on fire right away. It schedules the neighbour to ignite once that travel time has passed. If fire reaches the same cell from several directions, the earliest arrival counts.

Those rules are the whole model. The rest is in how the chance and the travel time are worked out, and the same four things affect both: the terrain type, the slope, the wind and the fuel moisture.

**Worked example.** A grassland cell catches fire at t = 50 s. Directly north of it is a shrub cell, on flat ground, with no wind and dry fuel.

- *Does the fire spread?* The base chance of fire spreading from grassland into shrubs is 0.35. With no wind, slope or moisture nothing changes it, so the chance is 35 %. Suppose the random draw is 0.21: that is below 0.35, so the fire spreads.
- *How long does it take?* Fire moves through grassland at a base speed of 120 m/min, and the cells are 20 m apart, so it takes 20 / 120 min = 10 s to cross.
- *When does the neighbour ignite?* The shrub cell is scheduled to ignite at t = 60 s. Unless another fire reaches it sooner, it ignites then and makes its own tries.

### The three parts of the solver

The solver splits that work into three parts. The Fire Scheduler runs the clock and decides which cells ignite when, and for each try it asks the Probability Calculator whether the fire spreads and the Spread Calculator how long it takes. One timestep looks like this:

```mermaid
flowchart TD
    A["<b>Fire Scheduler</b><br/>ignite the cells whose arrival time has come"] --> B["Each newly ignited cell tries<br/>each of its 8 neighbours once"]
    B --> C{"<b>Probability Calculator</b><br/>does the fire spread?"}
    C -- no --> D["No spread from this cell<br/>to this neighbour, ever"]
    C -- yes --> E["<b>Spread Calculator</b><br/>how long does it take to get there?"]
    E --> F["<b>Fire Scheduler</b><br/>queue the neighbour to ignite<br/>after that travel time"]
    F -- next timestep --> A
```

#### Probability Calculator

[`probability.cpp`](solver/src/probability.cpp) works out the chance that a burning cell sets one neighbour on fire, using the paper's Eq. 1:

$$p = \left[ 1 - (1 - p_n)^{\alpha_w \alpha_h} \right] \cdot e_m$$

- $p_n$ is the base chance, from Table 1 of the paper (stored in [`terrain.cpp`](solver/src/terrain.cpp)). It depends on the terrain type of both cells, and it isn't the same in both directions: grassland spreads into shrubs with 0.35, but shrubs spread into grassland with 0.475. Fire catches most easily in grassland (0.375 to 0.475) and least easily in not fire-prone forest (0.075 to 0.275).
- $\alpha_w$ is the wind factor: 1 with no wind, higher when the neighbour is downwind and lower when it is upwind (from 2.7 straight downwind to 0.59 straight upwind, at 60 km/h or more).
- $\alpha_h$ is the slope factor: 1 on flat ground, up to 2 steeply uphill and down to 0.5 steeply downhill.
- $e_m$ is the moisture factor of the neighbour's fuel: 1 when dry, 0.70 at 15 % moisture (the wet examples) and 0 at 30 % or more, where fuel is too wet to burn.

Wind and slope act as an exponent on $1 - p_n$, the chance that the fire does *not* spread. An exponent of 2 gives the same result as two independent tries: with $p_n = 0.35$, the chance rises to $1 - 0.65^2 = 0.58$.

The solver then draws a random number $r$ between 0 and 1, and the fire spreads if $r < p$. The number doesn't come from a running random number generator, whose output would depend on the order in which cells are processed. It is computed from the seed, the burning cell and the neighbour by a hash function ([`rng.hpp`](solver/include/rng.hpp)), so the same try always gets the same number, whichever thread handles it and whenever it happens. This is what lets the parallel solver give exactly the same fire as the serial one.

#### Spread Calculator

When a try succeeds, [`travel_time.cpp`](solver/src/travel_time.cpp) works out how long the fire takes to reach the neighbour, using the paper's Eq. 3 to 6: the distance divided by the fire's speed.

$$\Delta t = \frac{d}{v_n \cdot K_w \cdot K_\phi \cdot f_m}$$

- $d$ is the distance between the two cell centres along the ground: the cell size (20 m) to a side neighbour, √2 times that to a diagonal one, and longer when the ground climbs or drops.
- $v_n$ is the base speed of the burning cell's terrain type:

  | Broadleaves | Shrubs | Grassland | Fire-prone conifers | Agro-forestry | Not fire-prone forest |
  |---:|---:|---:|---:|---:|---:|
  | 100 m/min | 140 m/min | 120 m/min | 200 m/min | 120 m/min | 60 m/min |

- $K_w = e^{0.1783\,V}$ speeds the fire up downwind and slows it upwind, where $V$ is the part of the wind (m/s) blowing in the direction of spread.
- $K_\phi = e^{3.533\,(\tan\phi)^{1.2}}$ speeds the fire up uphill and slows it downhill, where $\tan\phi$ is the slope between the two cells.
- $f_m = e^{-0.014\,M}$ slows the fire in wet fuel, where $M$ is the fuel moisture. Its effect is small (0.998 at 15 % moisture), so moisture works almost entirely through the chance of spreading.

As in the reference code, $K_w$ and $K_\phi$ are kept between 0.01 and 10, so a cliff or a gale can't make the fire cross a cell almost instantly.

#### Fire Scheduler

[`simulation.cpp`](solver/src/simulation.cpp) runs the fire forward in fixed timesteps (1 s in the examples). It keeps a queue of cells that are waiting to ignite, ordered by arrival time. Every timestep:

1. **Ignite.** Every cell whose arrival time has come is taken off the queue and marked as ignited at the current time.
2. **Try neighbours.** Each cell that just ignited tries each of its eligible neighbours once, through the Probability Calculator and, if the fire spreads, the Spread Calculator.
3. **Schedule.** Each successful try puts the neighbour on the queue at the current time plus the travel time, rounded to whole timesteps (at least one). If the neighbour is already waiting, the earlier of the two arrival times is kept, so a closer or faster fire can still reach a cell first.

Because a cell never tries again after the step in which it ignites, the fire is over once the queue is empty. The run then stops, or it stops earlier at `max_duration_s`.

### Parallel version

[`simulation_parallel.cpp`](solver/src/simulation_parallel.cpp) is the OpenMP version of the Fire Scheduler. It runs the same three phases every timestep, but splits the middle one across threads, because that is where nearly all the arithmetic happens: every try runs both calculators.

```mermaid
flowchart LR
    A["<b>1. Ignite</b><br/>1 thread"]
    subgraph P["<b>2. Try neighbours</b>"]
        T1["Thread 1"]
        T2["Thread 2"]
        T3["Thread 3"]
        TN["Thread N"]
    end
    C["<b>3. Merge and schedule</b><br/>1 thread"]
    A --> T1
    A --> T2
    A --> T3
    A --> TN
    T1 --> C
    T2 --> C
    T3 --> C
    TN --> C
```

1. **Ignite** stays on one thread, because it takes cells off the shared queue.
2. **Try neighbours** divides the cells that just ignited into equal chunks, one per thread. Each thread records its successful tries in its own list. The lists are kept on separate cache lines, so threads writing to their own list don't slow each other down (false sharing).
3. **Merge and schedule** goes back to one thread, which adds every thread's list to the queue in thread order. Then the next timestep begins.

The parallel version gives exactly the same fire as the serial one, for three reasons:

- During phase 2 the threads only read shared data (the map and the ignition times so far). Cells only ignite in phase 1, so nothing the threads read changes while they run.
- Each try's random number depends only on the seed, the burning cell and the neighbour, so it doesn't matter which thread handles which cell.
- When several tries reach the same neighbour, the earliest arrival is kept, which doesn't depend on the order in which the lists are merged.

Starting and synchronising threads has a cost, and most timesteps have only a few dozen cells to work on. So threads are only used in a step where at least 64 cells ignite; smaller steps run on one thread. How much the threads help therefore depends on the size of the fire front, not the size of the map, and phases 1 and 3 stay serial however many threads there are. [Results](#results) shows what this means in practice.

### Ensembles

One run is one random sample of the fire: some cells stay unburned only because their tries happened to fail, which leaves holes and ragged edges. An ensemble repeats the run with different seeds and combines the results. [`ensemble.py`](visualizer/ensemble.py) runs the solver with seeds `seed`, `seed + 1`, `seed + 2` and so on (50 runs by default), then computes two grids:

- **Burn probability** (`burn_probability.csv`): the fraction of runs in which the cell burned, from 0 to 1. It shows which areas are likely to burn and which are only reached in an unlucky run.
- **Arrival time** (`ignition_time_s.csv`): the median time at which the cell caught fire, over the runs in which it burned. It is kept only for cells that burned in at least half of the runs, and set to `-1` elsewhere, so the replay shows a typical fire.

The runs are independent, so the script runs them at the same time, one solver process per CPU core. This is a second level of parallelism on top of OpenMP: whole runs side by side instead of one run split across threads, and since the runs share nothing, they need no coordination at all. The combined result goes to `outputs/<source>_ensemble/`, and the viewer's ensemble mode shows it, coloured by burn probability or by arrival time.

### Differences from the paper

The solver follows the paper's equations (Eq. 1 to 6) and Table 1, with these differences:

- **Fixed timesteps.** Arrival times are rounded to whole timesteps (1 s in the examples, at least one step per crossing) instead of being kept exact. The solver prints a warning if more than 5 % of crossings take under two timesteps, the point where rounding starts to distort the speeds.
- **Wind, slope and moisture factors on the chance of spreading.** The paper gives $\alpha_w$, $\alpha_h$ and $e_m$ only as plots (Figs. 6, 7 and 9), so we use the formulas from the reference code. The slope factor matches its plot. The wind factor matches its plot up to about 20 km/h and stops growing at 60 km/h, while the plot keeps rising. The moisture factor is the reference code's default curve, which is up to 0.19 higher than Fig. 9 at medium moisture (0.78 instead of 0.62 at 8 %).
- **Combining wind and slope.** We multiply the wind and slope factors, as in the paper's Eq. 2. The reference code also scales the product down, which the paper doesn't describe.
- **Limits on the speed factors.** As in the reference code, the wind and slope speed factors are kept between 0.01 and 10, the distance is measured along the ground including the climb, and downhill slopes use Eq. 6 with a minus sign, since the paper's formula isn't defined for negative slopes.
- **Which cell's conditions count.** As in the reference code, the wind is taken at the burning cell and the fuel moisture at the neighbour.
- **Table 1 values.** The reference code differs from the paper in two places: it uses 0.1 instead of 0.25 for grassland spreading into fire-prone conifers, and it treats the base speeds as m/h instead of m/min. We use the paper's values.
- **Generated maps.** The paper's parameters were fitted to Mediterranean vegetation, and our maps are generated rather than real. The results show how the model behaves; they are not a forecast of any real fire.

## Running the project

To look at the results, nothing needs to be installed: the [live demo](https://willhu369.github.io/wildfire_simulation_propogation/) shows every example in the browser. The steps below are for running the solver and the viewer yourself. Run every command from the repository root.

### Requirements

- **For the solver:** a C++17 compiler with OpenMP, such as GCC (we used g++ 13.2 from MinGW-w64 on Windows) or MSVC, and CMake 3.16 or newer with Ninja. CMake is optional: a single `g++` command also builds the solver. On macOS, Apple's clang has no OpenMP, so install GCC or `libomp` from Homebrew, or the solver can only run 1 thread.
- **For the ensembles, the viewer and the terrain generator:** Python 3.12.

### Build and run the solver

```sh
cmake -S solver -B solver/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build solver/build
ctest --test-dir solver/build --output-on-failure
```

The last line runs the solver's tests. Without CMake, one `g++` command builds the same solver (it works in PowerShell too):

```sh
mkdir solver/build
g++ -std=c++17 -O3 -fopenmp -Isolver/include solver/src/*.cpp -o solver/build/wildfire_solver
```

Either way the solver ends up at `solver/build/wildfire_solver`, which is also where the ensemble script looks for it. These commands are the same on Windows, macOS and Linux.

**Windows with MinGW** (for example the one that comes with Strawberry Perl): when you run the solver, the compiler's `bin` folder has to come before any other MinGW on `PATH`. Otherwise the solver picks up the wrong runtime DLLs and fails to start, with exit code 127 or 0xC0000139. Git Bash, for example, puts its own MinGW first. This also applies to the ensemble script, which starts the solver:

```sh
# Windows, PowerShell
$env:PATH = "C:\Strawberry\c\bin;$env:PATH"

# Windows, Git Bash
export PATH="/c/Strawberry/c/bin:$PATH"
```

The solver takes a scenario folder and an output folder. Without `--threads` the serial version runs; with `--threads N` the OpenMP version runs on N threads:

```sh
# serial
solver/build/wildfire_solver inputs/examples/size_128/moisture_0 outputs/serial/examples/size_128/moisture_0

# OpenMP, 4 threads
solver/build/wildfire_solver inputs/examples/size_128/moisture_0 outputs/parallel/examples/size_128/moisture_0 --threads 4
```

When it finishes, it prints a summary and writes `ignition_time_s.csv` and `metadata.json` to the output folder:

```text
moisture_0: grid 128 x 128, 2042 cells ignited, simulated 1467 s in 1468 steps, compute 0.0065689 s (parallel, 4 threads)
outputs written to outputs/parallel/examples/size_128/moisture_0
```

If a layer file is missing, the solver prints a `note:` and uses the default. If an input is invalid, it stops with an `error:` that names the file (and line), before any simulation starts. It also prints a `warning:` when the timestep is too coarse for some very fast crossings, as on the smallest example.

### Set up Python

```sh
# Windows
py -3.12 -m venv .venv
.venv/Scripts/python -m pip install -r visualizer/requirements.txt

# macOS / Linux
python3.12 -m venv .venv
.venv/bin/python -m pip install -r visualizer/requirements.txt
```

### Run an ensemble

The ensemble script needs the solver built first. It runs the solver over 50 seeds by default and writes the combined result to `outputs/<source>_ensemble/`:

```sh
# Windows
.venv/Scripts/python -m visualizer.ensemble inputs/examples/size_128/moisture_0 --source parallel

# macOS / Linux
.venv/bin/python -m visualizer.ensemble inputs/examples/size_128/moisture_0 --source parallel
```

- Give one or more scenario folders. Without any, it runs every example, which takes a long time because of the 2048 × 2048 maps.
- `--source parallel` uses the OpenMP solver, with `--threads` threads per run (1 by default), and writes to `outputs/parallel_ensemble/`, which is what the viewer shows. The default, `--source serial`, writes to `outputs/serial_ensemble/`.
- `--runs` sets the number of seeds. The runs are spread over all CPU cores; `--workers` limits how many run at once.

### Start the viewer

```sh
# Windows
.venv/Scripts/python -m visualizer.web

# macOS / Linux
.venv/bin/python -m visualizer.web
```

Open <http://127.0.0.1:5000>, or use `--port 5001` if port 5000 is busy. The page is the same as the live demo, but reads the results in your `outputs/` folder:

- On the left, pick a scenario, a single run or the ensemble, the fuel moisture (0 % or 15 %), and a 3D or flat map view.
- On the right, colour the ground by vegetation, elevation, arrival time or, for ensembles, burn probability. The counters show how many cells are burning and how many the fire has reached.
- At the bottom, press **Play** to replay the fire, drag the time slider, or change the playback speed (60× to 3600× real time).

The viewer shows the `parallel` and `parallel_ensemble` results. A scenario without a run there shows the terrain only.

### Other tools

#### Generate scenarios

```sh
# Windows
.venv/Scripts/python -m visualizer.generator --name demo --rows 200 --cols 200 --seed 0 --ignitions 2
.venv/Scripts/python -m visualizer.examples

# macOS / Linux
.venv/bin/python -m visualizer.generator --name demo --rows 200 --cols 200 --seed 0 --ignitions 2
.venv/bin/python -m visualizer.examples
```

The first command writes a new scenario to `inputs/demo/`, plus a mock run in `outputs/mocks/demo/`. `--moisture` sets the fuel moisture (0 by default), and `--wind-kmh` and `--wind-from` set the wind. The second command regenerates the examples up to 512 × 512 and the five feature examples in `inputs/examples/`, at 0 % and 15 % moisture, with mock runs in `outputs/mocks/examples/`. All grids use 20 m cells.

Mock runs come from a simple stand-in spread model used to test the viewer. They are not PROPAGATOR results.

#### Publish on GitHub Pages

The viewer can also run as a plain static site, because every run is computed in advance:

```sh
# Windows
.venv/Scripts/python -m visualizer.export site

# macOS / Linux
.venv/bin/python -m visualizer.export site
```

This writes the page to `site/`, plus `api/scenarios.json` and one gzip-compressed `api/runs/<source>/<name>.bin` per run. Scenarios with no runs at all also get an `api/terrain/<name>.bin`. The Flask server serves the same URLs and the same compressed data, so the page behaves the same either way.

The workflow in `.github/workflows/pages.yml` runs this export and deploys it on every push to `main`. To turn it on, open the repository's **Settings → Pages** and set **Source** to **GitHub Actions**. The site is then published at `https://<owner>.github.io/<repository>/`. GitHub Pages needs a public repository unless the account has a paid plan.

#### Change the look of the viewer

The colours, fonts and spacing of the page are defined in [`visualizer/STYLE.md`](visualizer/STYLE.md). Change the tokens there rather than adding new values.

#### Tests

```sh
# Solver (same on every platform)
ctest --test-dir solver/build --output-on-failure

# Visualizer, Windows
.venv/Scripts/python -m pip install -r visualizer/requirements-dev.txt
.venv/Scripts/python -m pytest visualizer/tests
.venv/Scripts/python -m ruff check visualizer

# Visualizer, macOS / Linux
.venv/bin/python -m pip install -r visualizer/requirements-dev.txt
.venv/bin/python -m pytest visualizer/tests
.venv/bin/python -m ruff check visualizer
```

## Results

### How we measured

Each map (dry version, `moisture_0`) was run serially and with 2, 4 and 8 OpenMP threads, 3 times each. The runs took turns (serial, 2, 4, 8, then again) so that background load affected every mode equally, and the table shows the median. Times are simulation only (`wall_time_s` in `metadata.json`); reading and writing the CSV files is not included. Every parallel result was checked to be byte-identical to the serial one. Machine: Intel Core i7-14650HX laptop (8 performance + 8 efficiency cores), Windows 11, g++ 13.2 with `-O3 -fopenmp`.

### Timings

Median simulation time and speedup over serial:

| Map | Serial | 2 threads | 4 threads | 8 threads |
|---|---|---|---|---|
| size_032 | 0.0002 s | 0.0008 s (0.26×) | 0.0008 s (0.26×) | 0.0008 s (0.26×) |
| size_064 | 0.0017 s | 0.0052 s (0.32×) | 0.0053 s (0.32×) | 0.0051 s (0.33×) |
| size_128 | 0.0029 s | 0.0066 s (0.45×) | 0.0065 s (0.45×) | 0.0065 s (0.46×) |
| size_256 | 0.019 s | 0.024 s (0.81×) | 0.022 s (0.89×) | 0.022 s (0.86×) |
| size_512 | 0.062 s | 0.068 s (0.92×) | 0.068 s (0.92×) | 0.070 s (0.89×) |
| size_1024 | 0.197 s | 0.224 s (0.88×) | 0.218 s (0.90×) | 0.221 s (0.89×) |
| size_2048 | 1.03 s | 0.91 s (1.13×) | 0.84 s (1.22×) | 0.93 s (1.11×) |
| size_2048_3ignitions | 2.93 s | 2.19 s (1.34×) | 1.77 s (1.65×) | 1.86 s (1.58×) |

### Strong scaling

The graph shows the speedups from the table for the four largest maps. The dashed line is ideal speedup, where N threads would run N times faster than serial.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="images/strong_scaling_dark.png">
  <img src="images/strong_scaling_light.png" width="800" alt="Line chart of speedup over the serial solver at 1, 2, 4 and 8 OpenMP threads. The 2048 map with three ignition points peaks at 1.65 times at 4 threads and the single-ignition 2048 map at 1.22 times, while the 1024 and 512 maps stay just below 1 times. The ideal speedup line rises far above all of them.">
</picture>

### Why the smaller maps don't speed up

The solver moves the fire forward one 1-second step at a time, and each step only works on the cells that just caught fire. That is usually a few dozen cells at most. Splitting such a small amount of work across threads (waking them, waiting for all of them, merging their results) costs more than doing it on one thread. So the parallel version only uses multiple threads in a step where at least 64 cells catch fire, and runs smaller steps on one thread:

| Map | Cells catching fire per step (average / most) | Steps that use threads |
|---|---|---|
| size_032 to size_512 | at most 14 / 43 | none |
| size_1024 | 16 / 72 | 4 of 8,098 |
| size_2048 | 48 / 173 | 24% |
| size_2048_3ignitions | 89 / 241 | 50% |

Up to 1024 × 1024 the parallel runs are therefore the serial calculation plus a little extra bookkeeping. That is why they are slightly slower than serial and don't change with the thread count. On the 2048 maps, and most of all with three ignition points, the fire front is large enough for threads to pay off, up to 1.65× at 4 threads. Going from 4 to 8 threads doesn't help further: igniting cells, the event queue and merging the threads' results still run on one thread (Amdahl's law), and more threads add more coordination cost.

Note that reading and writing the CSV files, which these times leave out, takes most of a full run on large maps: about 45 s of a 46 s `size_2048` run.

## Repository layout

| Path | Contents |
|---|---|
| `solver/` | The C++ solver: headers in `include/`, source in `src/`, unit tests in `tests/`, and the CMake build |
| `visualizer/` | The Python tools and the viewer website (files below) |
| `inputs/examples/<name>/moisture_<percent>/` | The example scenarios, described under [Inputs](#inputs) |
| `outputs/<source>/examples/<name>/moisture_<percent>/` | Results, where `<source>` is `serial`, `parallel`, `serial_ensemble`, `parallel_ensemble` or `mocks` |
| `images/` | Figures for this README |
| `.github/workflows/pages.yml` | Builds and deploys the live demo |
| `wildfire_poster.pdf` | The project poster |
| `LICENSE` | MIT license |

The solver's source files in `solver/src/` and `solver/include/`:

| File | Contents |
|---|---|
| `terrain.*` | Terrain types and the paper's Table 1: base chance and base speed of spread |
| `probability.*` | Probability Calculator: Eq. 1 and the wind, slope and moisture factors |
| `rng.hpp` | The random draw for each try, from the seed, the burning cell and the neighbour |
| `travel_time.*` | Spread Calculator: Eq. 3 to 6 |
| `simulation_common.*` | One try from a burning cell to a neighbour, shared by the serial and parallel versions |
| `simulation.*` | Fire Scheduler, serial version |
| `simulation_parallel.*` | Fire Scheduler, OpenMP version |
| `grid.hpp` | The map layers, one value per cell |
| `config.*`, `json.*` | Reading `settings.json` |
| `io.*` | Reading the CSV layers and writing the outputs |
| `main.cpp` | Command-line entry point |

The visualizer's files in `visualizer/`:

| File | Contents |
|---|---|
| `generator.py` | Terrain generator: elevation, rivers and lakes, roads, vegetation and wind |
| `examples.py` | Builds the example scenarios in `inputs/examples/` |
| `ensemble.py` | Runs the solver over many seeds and combines the results |
| `web.py` | Local web server for the viewer |
| `export.py` | Exports the viewer as a static site for GitHub Pages |
| `mock_spread.py` | Stand-in spread model used to test the viewer |
| `common.py` | Shared code: terrain IDs, burn states, and reading and writing scenario and run files |
| `static/` | The viewer page: HTML, CSS and JavaScript, using three.js for the 3D view |
| `config/terrain_types.json` | Colour, name and burn duration factor for each terrain type |
| `tests/` | Tests for the Python tools |

## References

1. Trucchia, A., et al. (2020). PROPAGATOR: An Operational Cellular-Automata Based Wildfire Simulator. *Fire*, 3(3), 26. <https://doi.org/10.3390/fire3030026>
2. CIMA Research Foundation. *propagator_sim*, the reference implementation of PROPAGATOR. <https://github.com/CIMAFoundation/propagator_sim>
3. Steele, G. L., Lea, D., and Flood, C. H. (2014). Fast Splittable Pseudorandom Number Generators. *OOPSLA 2014*. The SplitMix64 hash used for the random draws.
4. three.js, the JavaScript 3D library used by the viewer. <https://threejs.org>
