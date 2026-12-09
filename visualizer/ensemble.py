import argparse
import json
import os
import shutil
import subprocess
import tempfile
import warnings
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

from . import common
from .generator import REPO_ROOT

DEFAULT_SOLVER = REPO_ROOT / "solver" / "build" / "wildfire_solver"


def combine(times):
    burned = times >= 0
    probability = burned.mean(axis=0)
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", RuntimeWarning)
        median = np.nanmedian(np.where(burned, times, np.nan), axis=0)
    arrival = np.where(probability >= 0.5, median, common.NEVER_IGNITED)
    return {"ignition_time_s": arrival, "burn_probability": probability}


def run_one(solver, work, settings, seed, threads=None):
    settings_file = work / f"settings_{seed}.json"
    settings_file.write_text(json.dumps({**settings, "seed": seed}))
    out = work.parent / f"run_{seed}"
    done = subprocess.run(
        [str(solver), str(settings_file), str(out)] + (["--threads", str(threads)] if threads else []),
        capture_output=True,
        text=True,
    )
    if done.returncode != 0:
        raise RuntimeError(f"{work.name} seed {seed}: {done.stderr.strip()}")
    return common.load_run(out)["ignition_time_s"]


def run_ensemble(solver, scenario, output, runs, source, workers=None, threads=None):
    scenario, output = Path(scenario), Path(output)
    settings = json.loads((scenario / "settings.json").read_text())
    seeds = range(settings["seed"], settings["seed"] + runs)
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp) / scenario.name
        shutil.copytree(scenario, work)
        with ThreadPoolExecutor(workers or os.cpu_count()) as pool:
            times = list(pool.map(lambda seed: run_one(solver, work, settings, seed, threads), seeds))

    result = combine(np.stack(times))
    common.save_run(output, result)
    arrival = result["ignition_time_s"]
    metadata = {
        "model": f"PROPAGATOR ensemble ({source}, {runs} runs)",
        "scenario": scenario.name,
        "runs": runs,
        "seeds": [settings["seed"], settings["seed"] + runs - 1],
        "grid": {"rows": arrival.shape[0], "cols": arrival.shape[1]},
        "cell_size_m": settings["cell_size_m"],
        "end_time_s": float(arrival.max()),
        "never_ignited": common.NEVER_IGNITED,
        "settings": settings,
    }
    (output / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n")
    return result


def main():
    parser = argparse.ArgumentParser(description="Run the solver over many seeds and combine.")
    parser.add_argument("scenarios", nargs="*", help="scenario folders; default inputs/examples/*")
    parser.add_argument("--solver", type=Path, default=DEFAULT_SOLVER)
    parser.add_argument("--source", choices=["serial", "parallel"], default="serial")
    parser.add_argument("--runs", type=int, default=50)
    parser.add_argument("--workers", type=int, help="parallel solver runs; default all CPUs")
    parser.add_argument("--threads", type=int, default=1, help="OpenMP threads per parallel run")
    args = parser.parse_args()

    inputs = (REPO_ROOT / "inputs").resolve()
    scenarios = [Path(s).resolve() for s in args.scenarios] or sorted(
        p.parent for p in (inputs / "examples").rglob("settings.json")
    )
    for scenario in scenarios:
        relative = scenario.relative_to(inputs)
        output = REPO_ROOT / "outputs" / f"{args.source}_ensemble" / relative
        threads = args.threads if args.source == "parallel" else None
        result = run_ensemble(
            args.solver, scenario, output, args.runs, args.source, args.workers, threads
        )
        burned = int(np.sum(result["ignition_time_s"] >= 0))
        print(f"{relative.as_posix()}: {args.runs} runs, {burned} cells burn in at least half")


if __name__ == "__main__":
    main()
