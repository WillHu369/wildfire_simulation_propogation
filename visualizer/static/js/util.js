export const $ = (id) => document.getElementById(id);

export const nextFrame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve)));

export function formatTime(s) {
  const m = Math.floor(s / 60);
  return `${String(m).padStart(2, "0")}:${String(Math.floor(s % 60)).padStart(2, "0")}`;
}

export function prettyName(name) {
  return name.split("/").pop().replaceAll("_", " ").replace(/\b0+(\d)/g, "$1");
}
