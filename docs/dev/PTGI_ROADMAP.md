# Path-traced lighting: roadmap

Where path-traced lighting stands and what is still to do, one row per feature. The item numbers and phases are fixed, so other notes can refer to them. Checked against the code on 14 December 2026.

- What was measured, taken up or set aside: [PTGI_FINDINGS.md](PTGI_FINDINGS.md).
- How each switch works and how to check it: [PTGI_ISOLATION.md](PTGI_ISOLATION.md).
- Settings and presets for players: [PTGI.md](PTGI.md#trying-it).

Status words:

- **Preset**: on for players from the preset named and in every preset above it (Performance, Balanced, Quality, Ultra).
- **Switch**: built and checked offline, off until its `mcopt.shade.ptgi.test.*` property is set.
- **Part**: some of it is in a preset, the rest is open.
- **Open**: not started.

"Lamp" in these notes means any placed block that gives light (a torch, a lantern, a glowing block), not only the redstone lamp.

## Next

A proposed order, in five stages. Each piece of work becomes an issue before it starts ([CONTRIBUTING.md](../../CONTRIBUTING.md)). A fix for a fault may change a default; new behaviour ships off, behind its own switch.

| Stage | What | Why here | Done when |
|---|---|---|---|
| 1. Lose no light, measure honestly | Fix the [known faults](PTGI_FINDINGS.md#known-faults). Give the replay cache counters for each run and the full ray flags in captures. Build the shared test world below with fixed routes: a held view, a strafe, a fast turn, a placed light switched on and off | Small, checkable offline, and everything later is judged through them | A light placed in a dark room shows in a rough metal floor within 16 frames; paired runs agree within a known noise band |
| 2. Slower Macs (item 18) | First measurements on a base M3 or M4; a default preset by GPU and memory; the frame-time spikes at Ultra | Every number so far is from one M4 Pro | Balanced holds 60 fps on the M4 Pro (1.7 ms away in a village at night); a measured target exists for a base chip |
| 3. Placed lights and visibility (items 3, 4, 5) | For placed lights (torches, lanterns, glowing blocks): keep whether a surface can see a light apart from the light it gives. Skip shadow rays to lights that full blocks hide. Answer a placed or removed light at once, by tracing the same sample with and without it | Most samples of placed lights go to hidden ones, and bounced light lingers for more than a second after one is removed | Trace time falls in scenes with many placed lights; light after a removed one settles in half the time, and walls it does not reach stay steady |
| 4. Light that stays with the world (item 2) | Two replay tests first: the trace time with the scattered ray skipped at every settled full-block receiver, and each receiver's cached light against its own converged light, by distance to a corner. Only if both pass: settled receivers take their indirect light from the light cache | The largest gain on offer, most of it while the view turns. Lamp light read from the cache saved nothing in the game, so this has to earn its place | The first test shows a saving worth the work, and the second shows corners keep their shade |
| 5. The switches, seen in a world (phases 2 and 3) | Judge shafts, lit translucents, light through leaves, refraction, caustics and light detail in play. Try full-rate glass rays only beside placed lights at Balanced | They pass their checks and have not been judged in play | Each is in a preset or set aside with a reason |

Not planned:

- Reordering rays or compacting long paths. The light cache already makes the tail of a settled path cheap.
- Code paths of their own for the six face orientations. The filter already keys on exact planes, and exact face identity moved its error by under 3%.
- Quality at 60 fps on an M4 Pro as a target. It needs 11 ms out of a 28 ms frame.

## Phase 1: make what exists dependable

Everything later is judged through the noise floor and the frame budget, so these come first.

| # | Feature | Status | On from | Still open | Detail |
|---|---|---|---|---|---|
| 1 | Timing readout and quality presets | Preset | Every preset | Times for what runs inside the trace | [Levels](PTGI_ISOLATION.md#quality-levels-and-the-frame-budget), [F3](PTGI_ISOLATION.md#where-a-frames-time-goes-f3) |
| 2 | Bounce light reused across pixels and frames | Preset | Balanced (light cache), Quality (shared bounce samples) | Samples kept between frames made the filtered image worse | [Notes](PTGI_FINDINGS.md#item-2-bounce-reuse) |
| 3 | Light memory for hidden lights | Switch | | Remembers three lights and costs a fifth to a half more trace; lamps chosen by sight may take its place | [Notes](PTGI_FINDINGS.md#item-3-light-memory) |
| 4 | Denoiser robustness | Part | Every preset (speck filter, lamp changes bounded by sight) | Light that lingers after a lamp is removed; blur while the view turns; light detail and lamp changes in the filter are switches | [Filter](PTGI_FINDINGS.md#item-4-history-and-the-filter), [detail](PTGI_FINDINGS.md#item-4-light-detail), [lamp changes](PTGI_FINDINGS.md#item-4-lamp-changes) |
| 5 | Trace cost in heavy scenes | Part | Every preset (a third cheaper), Quality (many lights) | The glass and water march; direct-light sampling, half of what remains | [Notes](PTGI_FINDINGS.md#item-5-trace-cost) |

## Phase 2: the features people notice

| # | Feature | Status | On from | Still open | Detail |
|---|---|---|---|---|---|
| 6 | Water and glass reflections, with the player in them | Preset | Balanced (glass at full detail from Quality) | Entities in the mirror; terrain beyond the traced scene; ripples | [Notes](PTGI_FINDINGS.md#item-6-reflections) |
| 7 | Highlights from the sun and lamps on smooth surfaces | Preset | Balanced | Held lights; a pack's surfaces under placed lamps | [PTGI_HIGHLIGHTS.md](PTGI_HIGHLIGHTS.md#the-highlights) |
| 8 | Blurry reflections on rough metals | Preset | Quality | Entities and moving lights in the reflection; rough non-metals | [Notes](PTGI_FINDINGS.md#item-8-rough-reflections) |
| 9 | Light shafts and lit fog | Switch | | Lamps lighting the air; tinted shafts; under water. Outdoors the mod's own shafts look the same for none of the cost | [Notes](PTGI_FINDINGS.md#item-9-light-shafts) |
| 10 | Built-in materials for vanilla blocks | Preset | Quality (highlights read the table from Balanced) | Listed in [PTGI_HIGHLIGHTS.md](PTGI_HIGHLIGHTS.md#not-done-yet) | [Materials](PTGI_HIGHLIGHTS.md#built-in-materials) |
| 11 | Light from entities and effects | Preset | Balanced | A sky-wide lightning flash; bounced light from explosions and fireworks | [Notes](PTGI_FINDINGS.md#item-11-light-from-entities-and-effects) |

## Phase 3: coverage and scale

| # | Feature | Status | On from | Still open | Detail |
|---|---|---|---|---|---|
| 12 | Seamless range beyond 64 blocks | Preset | Ultra | Lamps beyond the line keep raster light; its cost alone | [Notes](PTGI_FINDINGS.md#item-12-seamless-range) |
| 13 | Translucent things receiving traced light | Switch | | Clouds; light tinted by stained glass | [Notes](PTGI_FINDINGS.md#item-13-translucents) |
| 14 | Water refraction and caustics | Switch | | Panes and flowing water | [Notes](PTGI_FINDINGS.md#item-14-refraction-and-caustics) |
| 15 | Nether and other dimensions | Part | Every preset (the Nether's ambient light) | Lava fields as many lights, which needs items 3 and 5 | [Preview features](PTGI_ISOLATION.md#preview-features) |
| 16 | Weather and time of day | Part | Every preset (moon, dusk, dawn and storms without a history restart), Quality (cloud-dimmed sun) | A traced reflection on wet ground | [Notes](PTGI_FINDINGS.md#item-16-weather-and-time-of-day) |

## Phase 4: long horizon

| # | Feature | Status | On from | Still open | Detail |
|---|---|---|---|---|---|
| 17 | Adaptive sampling | Part | Every preset (catch-up rays where the view just changed) | More rays where the image is still noisy | [Test switches](PTGI_ISOLATION.md#test-switches) |
| 18 | Hardware tiers | Part | Four presets, Hold frame rate, ray grids from 25% to 100% | Untested below an M4 Pro; no default preset by GPU or memory | [Levels](PTGI_ISOLATION.md#quality-levels-and-the-frame-budget) |
| 19 | Reference and photo mode | Switch | | A mode a player can use for screenshots | [Notes](PTGI_FINDINGS.md#item-19-reference-image) |
| 20 | Mod and pack compatibility | Part | Balanced (real block models) | The model registry holds 65,536 faces, which a large mod pack may fill; modded emission; resource reloads | [Notes](PTGI_FINDINGS.md#item-20-the-model-registrys-limit) |

## Outside the numbered list

| Feature | Status | On from | Still open | Detail |
|---|---|---|---|---|
| The player's and mobs' shadows | Preset | Every preset (the player's sun shadow in first person), Balanced (lit ground at the feet, the player's lamp shadow), Quality (mobs') | Lamp shadows behind a walking player, judged in play | [Shadows](PTGI_ISOLATION.md#the-players-shadows-in-a-playtest) |
| Steady light on waving leaves | Preset | Every preset | A moving camera; rain | [Leaves](PTGI_ISOLATION.md#waving-leaves-going-dark) |
| Start-up: shaders prepared from the title screen and saved per machine | Preset | Every preset | The saved file's size after days of play | [Warm-up](PTGI_ISOLATION.md#warm-up) |
| Agreement with the mod's own look (sky light, lamp colours) | Preset | Every preset | Lamp reach and lamp power by the mod's curve stay switches | [Test switches](PTGI_ISOLATION.md#test-switches) |
| A shared test world | Open | | See below | |

### A shared test world

Planned: a data pack, so that it lives in the repository as text. On load it builds numbered stations in an empty flat world (a night porch, a lamp hidden behind a wall, post shadows, stained glass, water, lava, glowing blocks, a daylit room), and a function per station sets the player, the time and the weather. An unattended tour then takes a capture at each station for the offline replay. Every flicker or brightness fault found in play gets a station.
