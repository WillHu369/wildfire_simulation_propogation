import argparse
import gzip
import json
import struct
from functools import lru_cache

import numpy as np
from flask import Flask, Response, abort, jsonify

from . import common
from .generator import REPO_ROOT

SOURCES = ("serial", "parallel", "mocks", "serial_ensemble", "parallel_ensemble")
FLOAT_ARRAYS = (
    "elevation_m",
    "wind_speed_kmh",
    "wind_from_deg",
    "ignition_time_s",
    "burn_duration_s",
    "burn_probability",
)
BYTE_ARRAYS = ("terrain_type", "water_mask")


def run_folder(root, source, name):
    return root / "outputs" / source / name


def grid_cells(csv_path):
    """Number of cells in a CSV grid, counted without parsing the values."""
    with open(csv_path, "rb") as f:
        cols = f.readline().count(b",") + 1
        rows = 1 + sum(block.count(b"\n") for block in iter(lambda: f.read(1 << 20), b""))
    return rows * cols


def find_scenarios(root):
    """Every input folder and the run sources it has, smallest grid first."""
    terrains = (root / "inputs").rglob("terrain_type.csv")
    scenarios = []
    for terrain in sorted(terrains, key=lambda path: (grid_cells(path), path)):
        name = terrain.parent.relative_to(root / "inputs").as_posix()
        sources = [
            s for s in SOURCES if (run_folder(root, s, name) / "ignition_time_s.csv").exists()
        ]
        scenarios.append({"name": name, "sources": sources})
    return scenarios


def pack(header, arrays):
    """JSON header, then the arrays as raw little-endian bytes (float32 first, then uint8)."""
    layout, chunks, offset = [], [], 0
    for names, dtype in ((FLOAT_ARRAYS, "<f4"), (BYTE_ARRAYS, "u1")):
        for name in names:
            if name in arrays:
                data = np.ascontiguousarray(arrays[name], dtype=dtype).tobytes()
                layout.append({"name": name, "dtype": np.dtype(dtype).name, "offset": offset})
                chunks.append(data)
                offset += len(data)
    text = json.dumps(header | {"arrays": layout}).encode()
    text += b" " * (-len(text) % 4)
    return struct.pack("<I", len(text)) + text + b"".join(chunks)


def unpack(blob):
    (size,) = struct.unpack_from("<I", blob)
    header = json.loads(blob[4 : 4 + size])
    n = header["rows"] * header["cols"]
    start = 4 + size
    arrays = {
        a["name"]: np.frombuffer(blob, a["dtype"], n, start + a["offset"]) for a in header["arrays"]
    }
    return header, arrays


def load_for_browser(root, name, source=None):
    terrain, settings = common.load_scenario(root / "inputs" / name)
    folder = run_folder(root, source, name) if source else None
    has_run = folder is not None and (folder / "ignition_time_s.csv").exists()
    if has_run:
        ignition = common.load_run(folder)
    else:
        ignition = {"ignition_time_s": np.full(terrain["terrain_type"].shape, common.NEVER_IGNITED)}

    table = common.load_terrain_table()
    arrays = terrain | ignition
    arrays["burn_duration_s"] = common.burn_durations(terrain["terrain_type"], settings, table)
    metadata_path = folder / "metadata.json" if has_run else None
    metadata = (
        json.loads(metadata_path.read_text()) if metadata_path and metadata_path.exists() else {}
    )
    rows, cols = terrain["terrain_type"].shape
    header = {
        "scenario": name,
        "source": source,
        "has_run": has_run,
        "model": metadata.get("model"),
        "rows": rows,
        "cols": cols,
        "cell_size_m": terrain["cell_size_m"],
        "ignition_points": settings["ignition_points"],
        "never_ignited": common.NEVER_IGNITED,
        "terrain_types": table,
    }
    return pack(header, arrays)


def create_app(root=REPO_ROOT):
    app = Flask(__name__)

    @app.get("/")
    def index():
        return app.send_static_file("index.html")

    @lru_cache(maxsize=16)
    def packed(name, source=None):
        return gzip.compress(load_for_browser(root, name, source), compresslevel=1)

    def binary(body):
        return Response(body, mimetype="application/octet-stream")

    @app.get("/api/scenarios.json")
    def scenarios():
        return jsonify({"sources": SOURCES, "scenarios": find_scenarios(root)})

    @app.get("/api/runs/<source>/<path:name>.bin")
    def run(source, name):
        found = {s["name"]: s["sources"] for s in find_scenarios(root)}
        if source not in found.get(name, []):
            abort(404)
        return binary(packed(name, source))

    @app.get("/api/terrain/<path:name>.bin")
    def terrain(name):
        if name not in [s["name"] for s in find_scenarios(root)]:
            abort(404)
        return binary(packed(name))

    return app


def main():
    parser = argparse.ArgumentParser(description="Serve the wildfire visualizer website.")
    parser.add_argument("--port", type=int, default=5000)
    args = parser.parse_args()
    create_app().run(host="127.0.0.1", port=args.port)


if __name__ == "__main__":
    main()
