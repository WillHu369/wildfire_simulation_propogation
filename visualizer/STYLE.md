# Viewer style guide

The viewer follows Swiss minimalism in a dark slate palette: a strict grid, one typeface, sentence case, hairline borders, square corners, no shadows and no decoration. The interface itself is neutral; colour is reserved for data.

All values live as CSS custom properties in `:root` of [`static/style.css`](static/style.css). Rules must use these tokens, never new raw values. The JavaScript reads its colours from the same tokens through `token()` in [`static/js/colors.js`](static/js/colors.js), so changing a token updates the page and the 3D scene together.

## Palette: dark slate

| Token | Hex | Role | Contrast on `--ink-0` |
|---|---|---|---|
| `--ink-0` | `#0e1318` | Page, header and footer background; unavailable options | |
| `--ink-1` | `#141b22` | Card background | |
| `--ink-2` | `#1b242d` | Control card background | |
| `--ink-3` | `#26313c` | Hairlines (`--line`) | |
| `--ink-4` | `#36424f` | Control borders (`--line-strong`), timeline track | |
| `--ink-5` | `#5e5e5e` | Disabled text | 2.9 : 1 |
| `--ink-6` | `#8f8f8f` | Captions, field labels | 5.8 : 1 |
| `--ink-7` | `#bdbdbd` | Legend text | 9.9 : 1 |
| `--ink-8` | `#f2f2f2` | Primary text, selected fill, timeline progress | 16.7 : 1 |
| `--stage` | `#1d2731` | 3D scene background, lifted so the map separates from the page | |
| `--control` | `#1f2932` | Fill of anything clickable: options, buttons, selects | |
| `--control-hover` | `#2c3843` | Hover fill for controls | |
| `--accent` | `#f7822e` | Primary action only (Play); `--accent-hover` `#ff9a4d` on hover | |

Surfaces (`--ink-0` to `--ink-4`, `--stage`, `--control`) are cool blue-greys, which set off the warm greens and tans of the map; text greys (`--ink-5` to `--ink-8`) stay neutral. Pure black (`#000`) is not used. There is no interface accent colour. Every option has three states that never look alike:

- **Available:** `--control` fill, `--ink-8` text; `--control-hover` on hover.
- **Selected:** inverted, with `--ink-8` fill and bold `--ink-0` text.
- **Unavailable:** no fill (`--ink-0`), `--ink-5` struck-through text, `not-allowed` cursor. If the selected option has no data, it shows `--ink-4` fill and `--ink-7` text.

## Data colours

Data colours carry meaning and are the only saturated colours on the page.

| Token | Use |
|---|---|
| `--ramp-fire-0` … `-4` | Burning cells and flames, red (ignition, burnout) → cream (mid-burn) |
| `--ramp-data-0` … `-4` | Viridis, for elevation, arrival time and burn probability |
| `--water` | Water cells |
| `--charred` | Burned-out ground, darker than the stage |
| `--not-reached` | Cells the fire never reaches (arrival time view), lighter than the stage |
| `--wind` | Wind arrows |
| `--map-outline` | Edge of the map |
| `--contour-minor`, `--contour-major` | Contour lines (every 5th line is major) |

Vegetation colours are data too and live in [`config/terrain_types.json`](config/terrain_types.json).

## Typography

- **Inter** (`--font-sans`) for all text, at two weights only: `--weight-regular` (400) and `--weight-bold` (700).
- **JetBrains Mono** (`--font-mono`, class `num`) for numbers: clock, counts, times and legend values.
- Both are vendored in `static/vendor/fonts/` under the SIL Open Font License, so the page works offline.
- Sentence case everywhere ("Fire activity", not "FIRE ACTIVITY"). No letter-spaced capitals.

| Token | Size | Use |
|---|---|---|
| `--text-sm` | 0.75rem (12 px) | Labels, captions, controls, legend |
| `--text-md` | 0.875rem (14 px) | Body text, option lists |
| `--text-lg` | 1.5rem (24 px) | Title, clock, secondary figures |
| `--text-xl` | 2.25rem (36 px) | The main figure in a card |

Hierarchy comes from size and weight, not colour.

## Spacing and layout

- 8 px base unit with a 4 px half step: `--space-1` 4, `--space-2` 8, `--space-3` 16, `--space-4` 24, `--space-5` 32 px.
- Cards are padded with `--space-3`, and stacked cards are `--space-3` apart.
- The screen is split into a fixed header (`--header-h`, title and clock), a map area, a fixed footer (`--footer-h`, timeline), a left column (run settings card) and a right column (fire activity, ground colour and legend cards). Both columns are `--sidebar-w` wide and sit `--space-4` from the screen edge; the legend ramp shrinks with the window height so the right column fits without scrolling.

## Lines, corners and motion

- Borders are 1 px: `--line` for structure, `--line-strong` for controls.
- Corner radius is always 0, and there are no shadows or gradients in the interface.
- Transitions use `--duration` (200 ms), change only colours, and never bounce.

## Components

| Component | Rule |
|---|---|
| Card | `--ink-1` fill, `--line` border, `--space-3` padding, bold `--text-sm` title |
| Field (Run settings) | `--text-sm` caption above its control, `--space-2` between fields; option groups and selects span the card width |
| Control card (Ground colour) | `--ink-2` fill, `--line-strong` border, so it reads as an input area |
| Segmented options (Run, Moisture, View) | One `--line-strong` box divided by 1 px gaps, using the three option states above |
| Option list (Ground colour) | 12 px square boxes with `--ink-7` labels; the checked entry has a filled `--ink-8` square and a bold `--ink-8` label |
| Button, select | `--control` fill, `--line-strong` border, `--text-sm`; `--control-hover` fill and `--ink-6` border on hover. Play uses `--accent` fill with bold `--ink-0` text |
| Timeline | 2 px track, `--ink-8` progress over `--ink-4`, square 10 px handle |
| Legend | Land cover swatches, or a vertical data ramp with mono tick labels and an `--ink-8` time marker |
| Loading | Card centred on the map with a 2 px `--ink-4` track and a sliding `--ink-8` bar, shown while a run loads |

## Do and don't

- Do add a token before using a new value, and record it here.
- Do keep labels to a few words in sentence case.
- Don't add rounded corners, shadows, gradients, emoji or decorative icons.
- Don't use colour to mean "selected"; that is what inversion is for.
- Don't introduce a third font weight or a fifth text size.
