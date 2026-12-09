import * as THREE from "three";

import {
  CHARRED,
  CONTOUR_MAJOR,
  CONTOUR_MINOR,
  FIRE_RAMP,
  NON_VEGETATED,
  NOT_REACHED,
  OUTLINE,
  WATER,
  dataColor,
  rgb,
  unit,
} from "./colors.js";

const vertexShader = `
  attribute float aElevation;
  varying vec2 vUv;
  varying vec3 vNormal;
  varying float vElevation;
  void main() {
    vUv = uv;
    vNormal = normal;
    vElevation = aElevation;
    gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
  }
`;

const fragmentShader = `
  uniform sampler2D uColor;
  uniform sampler2D uFire;
  uniform float uTime;
  uniform float uContour;
  uniform float uContourStrength;
  uniform vec3 uRamp[5];
  uniform vec3 uCharred;
  uniform float uShowCharred;
  uniform vec3 uContourMinor;
  uniform vec3 uContourMajor;
  varying vec2 vUv;
  varying vec3 vNormal;
  varying float vElevation;

  vec3 ramp(float x) {
    x = clamp(x, 0.0, 1.0);
    if (x < 0.14) return mix(uRamp[0], uRamp[1], x / 0.14);
    if (x < 0.38) return mix(uRamp[1], uRamp[2], (x - 0.14) / 0.24);
    if (x < 0.67) return mix(uRamp[2], uRamp[3], (x - 0.38) / 0.29);
    return mix(uRamp[3], uRamp[4], (x - 0.67) / 0.33);
  }

  float contourLine(float h) {
    float fw = fwidth(h);
    if (fw < 0.002) return 0.0;
    return 1.0 - clamp(abs(fract(h - 0.5) - 0.5) / fw, 0.0, 1.0);
  }

  void main() {
    vec3 base = texture2D(uColor, vUv).rgb;
    vec4 fire = texture2D(uFire, vUv);
    float light = 0.75 + 0.4 * max(dot(normalize(vNormal), normalize(vec3(0.15, 1.0, 0.5))), 0.0);
    vec3 color = base * light;

    if (fire.r >= 0.0 && uTime >= fire.r) {
      float phase = (uTime - fire.r) / max(fire.g, 1.0);
      if (phase < 1.0) {
        float strength = 1.0 - abs(2.0 * phase - 1.0);
        color = ramp(strength) * (0.85 + 0.15 * light);
      } else {
        color = uShowCharred > 0.5 ? uCharred * light : color;
      }
    }

    if (uContour > 0.0) {
      float h = vElevation / uContour;
      color = mix(color, uContourMinor, min(0.3 * uContourStrength, 1.0) * contourLine(h));
      color = mix(color, uContourMajor, min(0.6 * uContourStrength, 1.0) * contourLine(h / 5.0));
    }
    gl_FragColor = vec4(color, 1.0);
  }
`;

function niceInterval(range) {
  const raw = range / 12;
  const step = 10 ** Math.floor(Math.log10(raw));
  return [1, 2, 2.5, 5, 10].map((m) => m * step).find((v) => v >= raw);
}

function makeTexture(data, cols, rows, type) {
  const texture = new THREE.DataTexture(data, cols, rows, THREE.RGBAFormat, type);
  texture.magFilter = THREE.NearestFilter;
  texture.minFilter = THREE.NearestFilter;
  texture.needsUpdate = true;
  return texture;
}

function buildGeometry(rows, cols, elevation) {
  const n = rows * cols;
  const uv = new Float32Array(n * 2);
  for (let i = 0; i < rows; i++) {
    for (let j = 0; j < cols; j++) {
      uv[(i * cols + j) * 2] = (j + 0.5) / cols;
      uv[(i * cols + j) * 2 + 1] = (i + 0.5) / rows;
    }
  }
  const index = new Uint32Array((rows - 1) * (cols - 1) * 6);
  let p = 0;
  for (let i = 0; i < rows - 1; i++) {
    for (let j = 0; j < cols - 1; j++) {
      const a = i * cols + j;
      index.set([a, a + cols, a + 1, a + 1, a + cols, a + cols + 1], p);
      p += 6;
    }
  }
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", new THREE.BufferAttribute(new Float32Array(n * 3), 3));
  geometry.setAttribute("uv", new THREE.BufferAttribute(uv, 2));
  geometry.setAttribute("aElevation", new THREE.BufferAttribute(elevation, 1));
  geometry.setIndex(new THREE.BufferAttribute(index, 1));
  return geometry;
}

function buildOutline(rows, cols, position) {
  const edge = [];
  for (let j = 0; j < cols; j++) edge.push(j);
  for (let i = 1; i < rows; i++) edge.push(i * cols + cols - 1);
  for (let j = cols - 2; j >= 0; j--) edge.push((rows - 1) * cols + j);
  for (let i = rows - 2; i > 0; i--) edge.push(i * cols);
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", position);
  geometry.setIndex(edge);
  return new THREE.LineLoop(
    geometry,
    new THREE.LineBasicMaterial({ color: OUTLINE }),
  );
}

function colorLayers(data, stats) {
  const { elevation_m: elevation, ignition_time_s: ignition, terrain_type: types } = data.arrays;
  const probability = data.arrays.burn_probability;
  const typeColors = Object.fromEntries(
    Object.entries(data.terrain_types).map(([id, t]) => [id, rgb(t.color)]),
  );
  const notReached = rgb(NOT_REACHED);
  const layers = {
    vegetation: (k) => typeColors[types[k]],
    elevation: (k) => dataColor((elevation[k] - stats.low) / (stats.high - stats.low || 1)),
    arrival: (k) =>
      ignition[k] >= 0 ? dataColor(ignition[k] / (stats.maxArrival || 1)) : notReached,
    probability: (k) => dataColor(probability[k]),
  };
  if (!probability) delete layers.probability;
  return layers;
}

export function colorTexture(run, mode) {
  if (run.textures[mode]) return run.textures[mode];
  const { rows, cols, arrays } = run.data;
  const types = arrays.terrain_type;
  const colorOf = run.layers[mode];
  const fireLayer = mode === "arrival" || mode === "probability";
  const barren = rgb(run.data.terrain_types[NON_VEGETATED].color);
  const water = rgb(WATER);
  const waterMask = arrays.water_mask;
  const pixels = new Uint8Array(rows * cols * 4);
  for (let k = 0; k < rows * cols; k++) {
    let c = colorOf(k);
    if (fireLayer && types[k] === NON_VEGETATED) c = barren;
    if (waterMask?.[k]) c = water;
    pixels[k * 4] = c[0];
    pixels[k * 4 + 1] = c[1];
    pixels[k * 4 + 2] = c[2];
    pixels[k * 4 + 3] = 255;
  }
  run.textures[mode] = makeTexture(pixels, cols, rows, THREE.UnsignedByteType);
  return run.textures[mode];
}

export function buildTerrain(data) {
  const { rows, cols, arrays } = data;
  const n = rows * cols;
  const elevation = arrays.elevation_m;
  const ignition = arrays.ignition_time_s;
  const duration = arrays.burn_duration_s;

  const fire = new Float32Array(n * 4);
  const stats = { low: Infinity, high: -Infinity, maxArrival: 0, endTime: 0 };
  for (let k = 0; k < n; k++) {
    fire[k * 4] = ignition[k];
    fire[k * 4 + 1] = duration[k];
    stats.low = Math.min(stats.low, elevation[k]);
    stats.high = Math.max(stats.high, elevation[k]);
    if (ignition[k] >= 0) {
      stats.endTime = Math.max(stats.endTime, ignition[k] + duration[k]);
      stats.maxArrival = Math.max(stats.maxArrival, ignition[k]);
    }
  }
  const contour = stats.high - stats.low > 1 ? niceInterval(stats.high - stats.low) : 0;

  const geometry = buildGeometry(rows, cols, elevation);
  const material = new THREE.ShaderMaterial({
    vertexShader,
    fragmentShader,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
    uniforms: {
      uColor: { value: null },
      uShowCharred: { value: 1 },
      uFire: { value: makeTexture(fire, cols, rows, THREE.FloatType) },
      uTime: { value: 0 },
      uContour: { value: contour },
      uContourStrength: { value: 1 },
      uRamp: { value: FIRE_RAMP.map(unit) },
      uCharred: { value: unit(CHARRED) },
      uContourMinor: { value: unit(CONTOUR_MINOR) },
      uContourMajor: { value: unit(CONTOUR_MAJOR) },
    },
  });

  return {
    data,
    rows,
    cols,
    elevation,
    ignition,
    duration,
    layers: colorLayers(data, stats),
    textures: {},
    contour,
    ...stats,
    terrain: new THREE.Mesh(geometry, material),
    outline: buildOutline(rows, cols, geometry.attributes.position),
  };
}

export function applyHeights(run, scale, contourStrength) {
  const position = run.terrain.geometry.attributes.position;
  for (let i = 0; i < run.rows; i++) {
    for (let j = 0; j < run.cols; j++) {
      const k = i * run.cols + j;
      position.setXYZ(k, j - run.cols / 2, run.elevation[k] * scale, i - run.rows / 2);
    }
  }
  position.needsUpdate = true;
  run.terrain.geometry.computeVertexNormals();
  run.terrain.geometry.computeBoundingSphere();
  run.outline.geometry.computeBoundingSphere();
  run.terrain.material.uniforms.uContourStrength.value = contourStrength;
}

export function heightAt(run, r, c) {
  const i0 = Math.min(Math.max(Math.floor(r), 0), run.rows - 1);
  const j0 = Math.min(Math.max(Math.floor(c), 0), run.cols - 1);
  const i1 = Math.min(i0 + 1, run.rows - 1);
  const j1 = Math.min(j0 + 1, run.cols - 1);
  const fr = Math.min(Math.max(r - i0, 0), 1);
  const fc = Math.min(Math.max(c - j0, 0), 1);
  const e = (i, j) => run.elevation[i * run.cols + j];
  const top = e(i0, j0) * (1 - fc) + e(i0, j1) * fc;
  const bottom = e(i1, j0) * (1 - fc) + e(i1, j1) * fc;
  return top * (1 - fr) + bottom * fr;
}

export function disposeTerrain(run) {
  run.terrain.geometry.dispose();
  run.terrain.material.uniforms.uFire.value.dispose();
  Object.values(run.textures).forEach((texture) => texture.dispose());
  run.terrain.material.dispose();
  run.outline.geometry.dispose();
}
