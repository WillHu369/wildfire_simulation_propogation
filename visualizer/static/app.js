import * as THREE from "three";
import { OrbitControls } from "three/addons/OrbitControls.js";

import { fetchRun, fetchScenarios, groupScenarios } from "./js/api.js";
import { BACKGROUND, COLOR_MODES } from "./js/colors.js";
import { createFlames, drawFlames, fireAt, indexFire } from "./js/fire.js";
import { moveLegendMarker, showLegend } from "./js/legend.js";
import { check, checked, setupOptions, syncUrl } from "./js/options.js";
import { applyHeights, buildTerrain, disposeTerrain } from "./js/terrain.js";
import { $, formatTime, prettyName } from "./js/util.js";
import { buildWind, createWind } from "./js/wind.js";

const canvas = $("view");
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
renderer.setPixelRatio(window.devicePixelRatio);
const scene = new THREE.Scene();
scene.background = new THREE.Color(BACKGROUND);
const camera = new THREE.PerspectiveCamera(35, 1, 0.1, 50000);
const controls = new OrbitControls(camera, canvas);
controls.enableDamping = true;
controls.maxPolarAngle = Math.PI * 0.48;
const clock = new THREE.Clock();

const MODES = ["single", "ensemble"];
const state = { run: null, time: 0, playing: false, fire: null, fireTime: null, loads: 0 };

const isMap = () => checked("view") === "map";
const heightScale = () => (isMap() ? 0 : 1 / state.run.data.cell_size_m);
const folderFor = (source) => (checked("mode") === "ensemble" ? `${source}_ensemble` : source);

function setTime(t) {
  const run = state.run;
  state.time = Math.min(Math.max(t, 0), run.endTime);
  run.terrain.material.uniforms.uTime.value = state.time;
  $("time").value = state.time;
  $("time").style.setProperty("--progress", `${(100 * state.time) / Math.max(run.endTime, 1)}%`);
  $("clock").textContent = `T + ${formatTime(state.time)}`;
  moveLegendMarker(run, state.time);
}

function setPlaying(playing) {
  state.playing = playing;
  $("play").textContent = playing ? "Pause" : "Play";
}

function resetView() {
  const size = Math.max(state.run.rows, state.run.cols);
  controls.minDistance = size * 0.15;
  controls.maxDistance = size * 3;
  if (isMap()) camera.position.set(0, size * 2, 0.001);
  else camera.position.set(size * 0.65, size * 1.15, size * 1.3);
  controls.target.set(0, 0, 0);
  controls.update();
}

function applyView() {
  controls.enableRotate = !isMap();
  controls.mouseButtons.LEFT = isMap() ? THREE.MOUSE.PAN : THREE.MOUSE.ROTATE;
  const run = state.run;
  if (!run) return;
  applyHeights(run, heightScale(), isMap() ? 1.8 : 1);
  buildWind(run, heightScale(), isMap() ? 0.5 : Math.max(run.rows, run.cols) * 0.05);
  resetView();
}

function applyColorMode() {
  const run = state.run;
  $("probability-option").hidden = !run.textures.probability;
  if (!run.textures[checked("color")]) check("color", "vegetation");
  const mode = checked("color");
  const uniforms = run.terrain.material.uniforms;
  uniforms.uColor.value = run.textures[mode];
  uniforms.uShowCharred.value = mode === "vegetation" || mode === "elevation" ? 1 : 0;
  showLegend(run, mode, state.time);
}

function updateFire(seconds) {
  const run = state.run;
  if (state.time !== state.fireTime) {
    state.fire = fireAt(run, state.time);
    state.fireTime = state.time;
    $("burning").textContent = state.fire.burning.length.toLocaleString();
    $("reached").textContent = state.fire.reached.toLocaleString();
    $("total").textContent = run.ignition.length.toLocaleString();
  }
  drawFlames(run, state.fire.burning, state.time, seconds, heightScale());
}

async function loadRun(startTime = 0) {
  const load = ++state.loads;
  let data;
  try {
    data = await fetchRun(folderFor(checked("source")), currentScenario());
  } catch (error) {
    if (load === state.loads) $("status").textContent = `Could not load: ${error.message}`;
    return;
  }
  if (load !== state.loads) return;
  $("status").textContent = "";

  if (state.run) {
    const old = state.run;
    scene.remove(old.terrain, old.outline, old.flames, old.wind);
    disposeTerrain(old);
    old.flames.dispose();
    old.wind.geometry.dispose();
  }
  const run = buildTerrain(data);
  run.fireIndex = indexFire(run.ignition, run.duration);
  run.flames = createFlames();
  run.wind = createWind();
  scene.add(run.terrain, run.outline, run.flames, run.wind);
  state.run = run;
  state.fireTime = null;

  $("time").max = run.endTime;
  $("end-time").textContent = formatTime(run.endTime);
  applyColorMode();
  applyView();
  setPlaying(false);
  setTime(startTime);
}

function resize() {
  renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
  camera.aspect = canvas.clientWidth / canvas.clientHeight;
  camera.updateProjectionMatrix();
}

function animate() {
  const dt = clock.getDelta();
  if (state.run) {
    if (state.playing) {
      setTime(state.time + dt * Number($("speed").value));
      if (state.time >= state.run.endTime) setPlaying(false);
    }
    updateFire(clock.elapsedTime);
  }
  controls.update();
  renderer.render(scene, camera);
  requestAnimationFrame(animate);
}

const params = new URLSearchParams(window.location.search);
const { sources, scenarios } = await fetchScenarios();
const { groups, levels } = groupScenarios(scenarios);
const outputs = sources.filter((s) => !s.endsWith("_ensemble"));

function currentScenario() {
  const group = groups[$("scenario").value];
  return group[checked("moisture")] ?? group[""] ?? Object.values(group)[0];
}

function limitTo(name, isAvailable) {
  const inputs = [...document.querySelectorAll(`input[name="${name}"]`)];
  for (const input of inputs) input.disabled = !isAvailable(input.value);
  if (inputs.find((input) => input.checked)?.disabled) {
    const available = inputs.find((input) => !input.disabled);
    if (available) available.checked = true;
  }
}

function showOptions() {
  const group = groups[$("scenario").value];
  limitTo("moisture", (level) => level in group);
  const runs = currentScenario().sources;
  const has = (source, mode) => runs.includes(mode === "ensemble" ? `${source}_ensemble` : source);
  limitTo("source", (source) => MODES.some((mode) => has(source, mode)));
  limitTo("mode", (mode) => has(checked("source"), mode));
}

function restart() {
  setPlaying(false);
  setTime(0);
}

function onOptionChange(name) {
  if (["scenario", "moisture", "mode"].includes(name)) {
    showOptions();
    loadRun();
  } else if (name === "source") {
    showOptions();
    loadRun();
  }
  else if (name === "view") {
    applyView();
    restart();
  } else if (name === "color") {
    applyColorMode();
    restart();
  }
  syncUrl({
    scenario: $("scenario").value,
    moisture: checked("moisture"),
    source: checked("source"),
    mode: checked("mode"),
    view: checked("view"),
    color: checked("color"),
  });
}

$("scenario").innerHTML = Object.keys(groups)
  .map((base) => `<option value="${base}">${prettyName(base)}</option>`)
  .join("");
$("scenario").value = params.get("scenario") in groups ? params.get("scenario") : Object.keys(groups)[0];
$("scenario").addEventListener("change", () => onOptionChange("scenario"));

setupOptions(
  {
    source: { container: "sources", values: outputs, default: outputs[0] },
    mode: { container: "modes", values: MODES, default: "single" },
    moisture: { container: "moistures", values: levels, default: levels[0], label: (v) => `${v}%` },
    view: { container: "views", values: ["3D", "map"], default: "3D" },
    color: {
      container: "color-modes",
      values: Object.keys(COLOR_MODES),
      default: "vegetation",
      label: (v) => COLOR_MODES[v],
      id: (v) => `${v}-option`,
    },
  },
  params,
  onOptionChange,
);
showOptions();

$("time").addEventListener("input", (e) => setTime(Number(e.target.value)));
$("play").addEventListener("click", () => {
  if (state.time >= state.run.endTime) setTime(0);
  setPlaying(!state.playing);
});
$("reset-view").addEventListener("click", () => {
  resetView();
  restart();
});
window.addEventListener("resize", resize);

resize();
await loadRun(Number(params.get("t") ?? 0));
animate();
