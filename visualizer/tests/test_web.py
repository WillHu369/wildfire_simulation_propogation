import gzip

import numpy as np
import pytest

from visualizer import common
from visualizer.generator import make_scenario
from visualizer.mock_spread import run
from visualizer.web import create_app, find_scenarios, unpack


@pytest.fixture
def client(tmp_path):
    terrain, settings = make_scenario(16, 20, seed=1)
    scenario = tmp_path / "inputs" / "examples" / "small"
    common.save_scenario(scenario, terrain, settings)
    mock = run(scenario, tmp_path / "outputs" / "mocks" / "examples" / "small")
    common.save_run(
        tmp_path / "outputs" / "serial" / "examples" / "small",
        {"ignition_time_s": mock["ignition_time_s"]},
    )
    common.save_run(
        tmp_path / "outputs" / "serial_ensemble" / "examples" / "small",
        {"ignition_time_s": mock["ignition_time_s"], "burn_probability": np.ones((16, 20))},
    )
    common.save_scenario(tmp_path / "inputs" / "no_run", terrain, settings)
    return create_app(tmp_path).test_client()


def test_lists_every_input_folder_with_its_sources(client):
    data = client.get("/api/scenarios.json").get_json()
    assert data["sources"] == [
        "serial",
        "parallel",
        "mocks",
        "serial_ensemble",
        "parallel_ensemble",
    ]
    assert data["scenarios"] == [
        {"name": "examples/small", "sources": ["serial", "mocks", "serial_ensemble"]},
        {"name": "no_run", "sources": []},
    ]


def test_lists_smaller_grids_first_then_by_name(tmp_path):
    for name, size in [("size_1024", 24), ("size_128", 12), ("barriers", 12), ("size_32", 8)]:
        terrain, settings = make_scenario(size, size, seed=1)
        common.save_scenario(tmp_path / "inputs" / name, terrain, settings)
    names = [s["name"] for s in find_scenarios(tmp_path)]
    assert names == ["size_32", "barriers", "size_128", "size_1024"]


def get_run(client, url):
    response = client.get(url)
    assert response.status_code == 200
    return unpack(gzip.decompress(response.data))


def test_returns_run_data_as_binary(client):
    header, arrays = get_run(client, "/api/runs/mocks/examples/small.bin")
    assert header["has_run"]
    assert (header["rows"], header["cols"]) == (16, 20)
    assert "NOT PROPAGATOR" in header["model"]
    assert "fuel_moisture" not in arrays
    for name in ["elevation_m", "ignition_time_s", "burn_duration_s", "terrain_type"]:
        assert arrays[name].size == 16 * 20
    assert arrays["elevation_m"].dtype == np.float32
    assert arrays["terrain_type"].dtype == np.uint8


def test_binary_matches_files(client, tmp_path):
    terrain, _ = common.load_scenario(tmp_path / "inputs" / "examples" / "small")
    _, arrays = get_run(client, "/api/runs/mocks/examples/small.bin")
    np.testing.assert_array_equal(arrays["elevation_m"], terrain["elevation_m"].ravel())
    np.testing.assert_array_equal(arrays["water_mask"], terrain["water_mask"].ravel())


def test_data_is_gzipped_for_the_page_to_unpack(client):
    response = client.get("/api/runs/mocks/examples/small.bin", headers={"Accept-Encoding": "gzip"})
    assert "Content-Encoding" not in response.headers
    assert response.data[:2] == bytes([0x1F, 0x8B])


def test_missing_run_returns_terrain_only(client):
    header, arrays = get_run(client, "/api/terrain/examples/small.bin")
    assert not header["has_run"]
    assert set(arrays["ignition_time_s"].tolist()) == {common.NEVER_IGNITED}
    assert arrays["elevation_m"].size == 16 * 20


@pytest.mark.parametrize(
    "url",
    [
        "/api/runs/mocks/missing.bin",
        "/api/runs/other/examples/small.bin",
        "/api/runs/parallel/examples/small.bin",
        "/api/terrain/missing.bin",
    ],
)
def test_unknown_scenario_or_source_is_404(client, url):
    assert client.get(url).status_code == 404


def test_serves_viewer_page_and_terrain_colors(client):
    assert b"app.js" in client.get("/").data
    assert client.get("/static/vendor/three.module.min.js").status_code == 200
    header, _ = get_run(client, "/api/runs/mocks/examples/small.bin")
    assert all(t["color"].startswith("#") for t in header["terrain_types"].values())


def test_burn_durations_come_from_settings_and_terrain(client, tmp_path):
    terrain, settings = common.load_scenario(tmp_path / "inputs" / "examples" / "small")
    expected = common.burn_durations(terrain["terrain_type"], settings, common.load_terrain_table())
    for source in ["serial", "mocks"]:
        _, arrays = get_run(client, f"/api/runs/{source}/examples/small.bin")
        np.testing.assert_allclose(arrays["burn_duration_s"], expected.ravel())


def test_ensemble_run_includes_burn_probability(client):
    header, arrays = get_run(client, "/api/runs/serial_ensemble/examples/small.bin")
    assert header["has_run"]
    assert set(arrays["burn_probability"].tolist()) == {1.0}
