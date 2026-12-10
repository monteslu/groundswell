# Working in Groundswell

One game on [cartwheel-engine](https://github.com/monteslu/cartwheel-engine), built against the prebuilt engine SDKs
pinned in `scripts/deps.lock`, shipped as one dual GL + WebGPU cart (`build/cart-wgpu/carts/groundswell.wasc`).

| Path | What |
|---|---|
| `games/groundswell/src/sim.c` | the rules (no engine calls): the land lattice and its slope rule, the water's flow, walkers, settlements and their fields, mana, the rally flag and the modes |
| `games/groundswell/src/god.c` | a god that is not the player: the newcomer bot (the hints on the screen and nothing else), the hints, and the rival god of the next step (off: `GS_MATCH` in `sim.h`) |
| `games/groundswell/src/models.c` | the people, homes, trees and flags, built in code |
| `games/groundswell/src/miniature.c` | the miniature blur: a pass of the engine's post chain |
| `games/groundswell/src/soak.c` | `groundswell_soak`: the rules with no window (native), what `tests/groundswell-rules.mjs` runs |
| `games/groundswell/src/view.c` | the 3D view: the land's chunks easing to the lattice, the water, people, homes, trees, the cursor, the settle preview, the walkers' ways |
| `games/groundswell/src/hud.c` | the bottom bar, the counts, the hints, the tooltip, the overview map |
| `games/groundswell/src/main.c` | the app: controls, the bar and the map, the bot through the pad (`groundswell_auto`), debug fields and commands |
| `games/groundswell/shaders/` | `gsland.mjs` the ground, `gswater.mjs` the water, `gssway.mjs` what the wind moves |
| `games/groundswell/programs/groundswell.txt` | the program table; `scripts/survey.sh` refreshes it |

Rules for changes:

- Pad only, and only these: the d-pad and the left stick alike, A, B, X, Y, the shoulders, select and start. No
  triggers, no right stick, no chords. Prompts through `cartwheel/prompt.h`; no key names, no `key:` bindings
  (`tests/check-no-keys.mjs`).
- Indirect control only: no selecting a person, no order to one. What the people do and why must show on screen.
- The look is a miniature, a model town photographed on a table: a long lens, a warm low sun, chunky people and
  homes, cut terraces, soft focus far from the cursor. Faction colour is on clothes, flags and trim; roofs stay natural.
  `showcase` (a debug command) sets the town the look is judged on.
- No screen shake (the pad rumbles and the land moves); no strobe (every flash swells and fades).
- Everything stands on the shown ground (`gv_ground`), never on the lattice's own height.
- The rules are deterministic and run at 60 ticks a second; the view interpolates.
- Perf bar 8.33 ms a frame on the Radeon 890M at 1080p.
- All text in plain words and no em-dashes.
