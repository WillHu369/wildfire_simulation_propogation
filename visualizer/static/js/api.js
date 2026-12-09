const ARRAY_TYPES = { float32: Float32Array, uint8: Uint8Array };
const MOISTURE = /\/moisture_(\d+)$/;
const RECENT = 4;
const recent = new Map();

export async function fetchScenarios() {
  const response = await fetch("api/scenarios.json");
  if (!response.ok) throw new Error(`scenario list unavailable (${response.status})`);
  return response.json();
}

async function fetchPacked(url) {
  if (recent.has(url)) {
    const buffer = recent.get(url);
    recent.delete(url);
    recent.set(url, buffer);
    return buffer;
  }
  const response = await fetch(url);
  if (!response.ok) return null;
  const stream = response.body.pipeThrough(new DecompressionStream("gzip"));
  const buffer = await new Response(stream).arrayBuffer();
  recent.set(url, buffer);
  if (recent.size > RECENT) recent.delete(recent.keys().next().value);
  return buffer;
}

export async function fetchRun(folder, scenario) {
  const urls = [`api/runs/${folder}/${scenario.name}.bin`, `api/terrain/${scenario.name}.bin`];
  if (!scenario.sources.includes(folder)) urls.shift();
  let buffer = null;
  for (const url of urls) {
    buffer = await fetchPacked(url);
    if (buffer) break;
  }
  if (!buffer) throw new Error(`no data for ${scenario.name}`);

  const size = new DataView(buffer).getUint32(0, true);
  const run = JSON.parse(new TextDecoder().decode(new Uint8Array(buffer, 4, size)));
  const start = 4 + size;
  const n = run.rows * run.cols;
  run.arrays = Object.fromEntries(
    run.arrays.map((a) => [a.name, new ARRAY_TYPES[a.dtype](buffer, start + a.offset, n)]),
  );
  return run;
}

export function groupScenarios(scenarios) {
  const groups = {};
  for (const s of scenarios) {
    const match = s.name.match(MOISTURE);
    const base = match ? s.name.replace(MOISTURE, "") : s.name;
    groups[base] ??= {};
    groups[base][match ? match[1] : ""] = s;
  }
  const levels = [...new Set(scenarios.map((s) => s.name.match(MOISTURE)?.[1]).filter(Boolean))];
  levels.sort((a, b) => a - b);
  return { groups, levels };
}
