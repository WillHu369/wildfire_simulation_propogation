import gzip
import json

import pytest

from visualizer import common
from visualizer.export import MARKER, export
from visualizer.generator import make_scenario
from visualizer.mock_spread import run
from visualizer.web import unpack


@pytest.fixture
def root(tmp_path):
    terrain, settings = make_scenario(16, 20, seed=1)
    inputs = tmp_path / "repo" / "inputs" / "examples"
    common.save_scenario(inputs / "small", terrain, settings)
    common.save_scenario(inputs / "no_run", terrain, settings)
    run(inputs / "small", tmp_path / "repo" / "outputs" / "mocks" / "examples" / "small")
    return tmp_path / "repo"


def read(path):
    return unpack(gzip.decompress(path.read_bytes()))


def test_export_writes_page_list_and_runs(root, tmp_path):
    site = tmp_path / "site"
    export(site, root)
    assert (site / "index.html").exists()
    assert (site / "static" / "app.js").exists()
    listing = json.loads((site / "api" / "scenarios.json").read_text())
    assert {"name": "examples/small", "sources": ["mocks"]} in listing["scenarios"]

    header, arrays = read(site / "api" / "runs" / "mocks" / "examples" / "small.bin")
    assert header["has_run"] and arrays["ignition_time_s"].size == 16 * 20


def test_terrain_files_only_for_scenarios_without_runs(root, tmp_path):
    site = tmp_path / "site"
    export(site, root)
    assert not (site / "api" / "terrain" / "examples" / "small.bin").exists()
    header, _ = read(site / "api" / "terrain" / "examples" / "no_run.bin")
    assert not header["has_run"]


def test_export_replaces_previous_or_empty_folders(root, tmp_path):
    empty = tmp_path / "empty"
    empty.mkdir()
    export(empty, root)
    (empty / "api" / "scenarios.json").unlink()
    export(empty, root)
    assert (empty / MARKER).exists()


def test_export_refuses_to_replace_other_folders(root, tmp_path):
    other = tmp_path / "important"
    other.mkdir()
    (other / "notes.txt").write_text("keep me")
    with pytest.raises(SystemExit):
        export(other, root)
    assert (other / "notes.txt").exists()
