# Working in Groundswell

One game on [cartwheel-engine](https://github.com/monteslu/cartwheel-engine), built against the prebuilt engine SDKs
pinned in `scripts/deps.lock`, shipped as one dual GL + WebGPU cart (`build/cart-wgpu/carts/groundswell.wasc`).

| Path | What |
|---|---|
| `games/groundswell/src/sim.c` | the rules (no engine calls): the land lattice and its slope rule, the water's flow, walkers, settlements and their fields, mana, the rally flag and the modes |
| `games/groundswell/src/powers.c` | the six powers' rules: what each does, what it costs, its warning, what the land does about it |
| `games/groundswell/src/battle.c` | the last battle's rules: the two hosts and their ranks, how hard a band strikes and from what ground, when it ends |
| `games/groundswell/src/fx.c` | what they look like: clouds and flame (one sorted draw), falling rock, the lava's sheet, the tear in the shown ground, the ground's paint |
| `games/groundswell/src/god.c` | a god that is not the player: the newcomer bot (the hints on the screen and nothing else), the hints, and the rival god, whose levels are the table `GOD`: a hand's speed, its rests, what it looks at, when it crosses the sea, when it fights and when it casts The Call (the last battle comes no other way: there is no clock); never anything the player does not have |
| `games/groundswell/src/worlds.c` | the campaign's twenty worlds: the table (`GW`), each shape of land, who the rival is (a level of god.c, bent: `gs_manner`), and the map's islands; rules only |
| `games/groundswell/src/campaign.c` | the voyage: the six families, what is saved (`gc_save`, which only grows at its end; written by `gc_keep` and committed at once), the map, the panels, the ending, and all the words |
| `games/groundswell/src/look.c` | what a world looks like: light, ground, water, leaves, snow, lamps, as a few numbers into the same programs (`gv_season` in view.c: what grows) |
| `tests/groundswell-campaign.mjs` | every world played by the newcomer bot: each ends in 5 to 18 minutes, can be won, and is lost by doing nothing |
| `tests/groundswell-save.mjs` | the save, through a power off, on romdev (unseeded: a seeded run starts with no save) |
| `tests/groundswell-matches.mjs` | whole matches, the newcomer bot against each rival: win rates and lengths |
| `tests/groundswell-last.mjs` | the last battle alone, at set odds: what doing nothing wins, what acting well does, and what a narrow way is worth |
| `tests/groundswell-twins.mjs` | GL and WebGPU draw the same picture: people close and further off, and a wood |
| `tests/groundswell-sea.mjs` | no grid or repeat in the sea, at every zoom (its picture against itself) |
| `games/groundswell/src/models.c` | the people, beasts, trees, crops and flags, built in code |
| `assets-src/` | what makes the assets: `homes.py` the homes (Blender, headless), `textures.sh` and `foliage.py` the photographed materials, `sounds.py` the sounds, `smoke.mjs` the smoke's sheet (Node), `CREDITS.md` their sources (CC0 only) |
| `games/groundswell/src/sound.c` | what is heard: the tune's layers, the alarm, the fight |
| `games/groundswell/src/miniature.c` | the miniature blur: a pass of the engine's post chain |
| `games/groundswell/src/soak.c` | `groundswell_soak`: the rules with no window (native), what `tests/groundswell-rules.mjs` runs |
| `games/groundswell/src/view.c` | the 3D view: the land's chunks easing to the lattice, the water, people, homes, trees, the cursor, the settle preview, the walkers' ways |
| `games/groundswell/src/hud.c` | the bottom bar, the counts, the hints, the tooltip, the small map in the corner (one texture, a few rows made again a frame) |
| `games/groundswell/src/main.c` | the app: controls, the focus (the land, the bar, the small map), the bot through the pad (`groundswell_auto`), debug fields and commands |
| `games/groundswell/shaders/` | `gsland.mjs` the ground, `gswater.mjs` the water, `gssway.mjs` what the wind moves, `gsghost.mjs` the homes (and the opening in one that hides the cursor), `gscloth.mjs` the people's clothes, `gssmoke.mjs` smoke and flame, `gslava.mjs` lava |
| `games/groundswell/programs/groundswell.txt` | the program table; `scripts/survey.sh` refreshes it |

Rules for changes:

- Pad only, and only these: the d-pad and the left stick alike, A, B, X, Y, the shoulders and start. The focus is in one
  of three places, and X goes round them: the land, the bar, the small map. There is no other way to the small map. No
  triggers, no right stick, no chords. Prompts through `cartwheel/prompt.h`; no key names, no `key:` bindings
  (`tests/check-no-keys.mjs`).
- The view looks one way (compose for it) and the shoulders step it close, normal and wide about the cursor; the
  quarter turns are still there behind the `quarter` debug command.
- Indirect control only: no selecting a person, no order to one. What the people do and why must show on screen.
- The look is real, and small: photographed stone, tile, thatch, leaf and turf in late golden sun, as a miniature seen
  through a long lens with a narrow band of focus. A place to want to live in; it darkens only when trouble comes.
  Steps in the land, the cursor and the people must read at a glance, whatever it costs the realism. Faction colour is on
  clothes, flags and trim. Every picture in the README is refreshed with a change of the look (`scripts/make-art.sh <set>`, a new set name each time).
  `showcase` (a debug command) sets the town the look is judged on.
- No screen shake (the pad rumbles and the land moves); no strobe (every flash swells and fades).
- The campaign is light on words: one line where one will do, and said of a person. A win or a loss is about who lived.
- A mesh whose geometry is changed for another in play (people and trees, by the view) needs the two to differ in their
  `version`: on GL an instanced mesh is told apart by that alone (`FOLK`, `GROW_GEO` in view.c).
- Debug: `world <n>`, `chart [n worlds won]`, `ending`; `GROUNDSWELL_WORLD=<n>` starts in one.
- Everything stands on the shown ground (`gv_ground`), never on the lattice's own height.
- The rules are deterministic and run at 60 ticks a second; the view interpolates.
- Perf bar 8.33 ms a frame on the Radeon 890M at 1080p. `tests/groundswell-perf.mjs` is the measure (`--passes`: each pass's GPU time on WebGPU; `--parts`:
  a part of the picture off at a time). What it has taught: a draw costs about two microseconds on the GPU whatever
  it draws, so a thing in many small meshes is dear in every pass it is in (a home's parts cast their shadow through one
  merged geometry, `home_shadow` in view.c); on WebGPU what is small and hides little stays off the depth prepass
  (`GV_DEPTH_FIRST`, view.h); a full-screen pass that only changes part of the picture blends onto it in place
  (miniature.c).
- All text in plain words and no em-dashes.
