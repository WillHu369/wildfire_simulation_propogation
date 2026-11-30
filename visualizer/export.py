import argparse
import gzip
import json
import shutil
from pathlib import Path

from .generator import REPO_ROOT
from .web import SOURCES, find_scenarios, load_for_browser

STATIC = Path(__file__).parent / "static"
MARKER = ".wildfire-export"


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def write_packed(path, body):
    write(path, gzip.compress(body, compresslevel=6))


def export(out, root=REPO_ROOT):
    out = Path(out)
    if out.exists():
        if any(out.iterdir()) and not (out / MARKER).exists():
            raise SystemExit(f"{out} exists and is not a previous export; refusing to replace it")
        shutil.rmtree(out)
    out.mkdir(parents=True)
    (out / MARKER).touch()
    shutil.copytree(STATIC, out / "static")
    shutil.copy(STATIC / "index.html", out / "index.html")

    scenarios = find_scenarios(root)
    write(
        out / "api" / "scenarios.json",
        json.dumps({"sources": SOURCES, "scenarios": scenarios}).encode(),
    )
    for scenario in scenarios:
        name = scenario["name"]
        if not scenario["sources"]:
            write_packed(out / "api" / "terrain" / f"{name}.bin", load_for_browser(root, name))
        for source in scenario["sources"]:
            body = load_for_browser(root, name, source)
            write_packed(out / "api" / "runs" / source / f"{name}.bin", body)
    return scenarios


def main():
    parser = argparse.ArgumentParser(description="Export the viewer as a static site.")
    parser.add_argument("out", type=Path, help="output folder, e.g. site")
    args = parser.parse_args()
    scenarios = export(args.out)
    runs = sum(len(s["sources"]) for s in scenarios)
    size = sum(f.stat().st_size for f in args.out.rglob("*") if f.is_file())
    print(
        f"exported {len(scenarios)} scenarios and {runs} runs to {args.out} ({size / 1e6:.0f} MB)"
    )


if __name__ == "__main__":
    main()
