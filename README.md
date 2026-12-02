# wildfire_simulation_propogation

Final project for CSCI 596: a C++ wildfire spread solver based on PROPAGATOR (Trucchia et al. 2020), a terrain generator, and a browser-based 3D viewer for the results.

## Live Demo
[Visit Demo]([https://example.com](https://willhu369.github.io/wildfire_simulation_propogation/))

## Repository layout

| Folder | Contents |
|---|---|
| `solver/` | C++ solver, serial and OpenMP parallel. Build and run instructions are in [`solver/README.md`](solver/README.md). |
| `visualizer/` | Python terrain generator, mock fire spread and the viewer website. |
| `inputs/examples/<name>/moisture_<percent>/` | Scenario inputs: `settings.json` plus one CSV grid per layer. Each example has a dry (`moisture_0`) and a wet (`moisture_15`) version. |
| `outputs/<source>/examples/<name>/moisture_<percent>/` | Run results, where `<source>` is `serial`, `parallel`, `serial_ensemble`, `parallel_ensemble` or `mocks`. |
| `docs/` | [`INPUTS_OUTPUTS.md`](docs/INPUTS_OUTPUTS.md) is the agreed file format between all parts. |

`mocks` runs come from a simple stand-in spread model used to test the viewer. They are not PROPAGATOR results.

## Viewer setup

Needs Python 3.12. Run everything from the repository root.

```sh
py -3.12 -m venv .venv
.venv/Scripts/python -m pip install -r visualizer/requirements.txt
```

On macOS or Linux, use `python3.12` and `.venv/bin/python` instead.

## Run the viewer

```sh
.venv/Scripts/python -m visualizer.web
```

Open <http://127.0.0.1:5000>. Pick a scenario, an output source (serial, parallel or mocks) and whether to show a single run or the ensemble. The sidebar colours the ground by vegetation, elevation, arrival time or, for ensembles, burn probability. Sources without a run for that scenario are greyed out, and the page then shows the terrain only. Use `--port 5001` if port 5000 is busy. The look of the page is defined in [`visualizer/STYLE.md`](visualizer/STYLE.md); change the tokens there rather than adding new values.

## Publish on GitHub Pages

The viewer can run as a plain static site, because every run is pre-computed:

```sh
.venv/Scripts/python -m visualizer.export site
```

This writes the page plus `api/scenarios.json` and one gzip-compressed `api/runs/<source>/<name>.bin` per run (about 22 MB); scenarios with no runs at all also get an `api/terrain/<name>.bin`. The Flask server serves the same URLs and the same compressed data, so the page behaves the same either way.

The workflow in `.github/workflows/pages.yml` runs this export and deploys it on every push to `main`. To turn it on, open the repository's **Settings → Pages** and set **Source** to **GitHub Actions**. The site is then published at `https://<owner>.github.io/<repository>/`. GitHub Pages needs a public repository unless the account has a paid plan.

## Generate scenarios

```sh
.venv/Scripts/python -m visualizer.generator --name demo --rows 200 --cols 200 --seed 0 --ignitions 2
.venv/Scripts/python -m visualizer.examples
```

The first command writes `inputs/demo/` and a mock run in `outputs/mocks/demo/`. The second regenerates every committed example in `inputs/examples/` and `outputs/mocks/examples/`. Grids use 20 m cells. `--moisture` sets the generator's fuel moisture (0 by default); the examples are written at 0% and 15%.

## Ensemble runs

The solver spreads fire by chance, so one run is a single random sample with unburned holes. An ensemble runs it over many seeds and combines them into a median arrival time and a burn probability per cell:

```sh
.venv/Scripts/python -m visualizer.ensemble --runs 50
.venv/Scripts/python -m visualizer.ensemble --source parallel --solver path/to/parallel_solver
```

This needs the solver built first (see [`solver/README.md`](solver/README.md)) and writes to `outputs/<source>_ensemble/examples/`. Seeds run in parallel on all CPU cores (`--workers` to limit it); the 512 x 512 example takes about a minute at 50 runs.

## Tests

```sh
.venv/Scripts/python -m pip install -r visualizer/requirements-dev.txt
.venv/Scripts/python -m pytest visualizer/tests
.venv/Scripts/python -m ruff check visualizer
```
