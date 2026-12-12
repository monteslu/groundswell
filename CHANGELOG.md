# Changelog

## 0.8.1 (patch)

- Where a home of yours has just fallen you can make its ground level again: your reach holds there for two minutes
  after, though none of your people stand by it. Before, the game said to level it and the Level tool refused when
  your people were away (a rival's Landbreak on homes whose people had gone to war). The same holds for the rival.
  `tests/groundswell-rules.mjs` strikes homes down while their people are away and checks that their ground is still
  in reach (and that without the rule it is not).
- With the small map and this together, every scene of the frame cost check is under 8.33 ms on a Radeon 780M at
  1080p: the dearest, a full world from the wide view, 8.03 ms on WebGPU and 7.64 ms on GL.

## 0.8.0

- A small map of the whole world, always in view while you play: in the corner at the top right, under the controls. It
  lies the way the view looks (so the stick's right is its right), a little flattened as the view flattens the
  ground, and the world shows through its sea. It shows the land and the sea as you shape them, whose ground is whose,
  your homes and people in blue and the rival's in red, your rally flag, the hill once it is called (a gold ring), and a
  white frame round what the view sees now.
- It is the quick way to anywhere. X goes round the three places the focus can be, the land, the bar and the small
  map; with the focus on it the map grows by half and its rim turns gold, the world stays in view and slows as it does
  for the bar, the cursor starts where the view is, and a gold frame shows what you will see from there. A takes the
  view there at once and gives you the land again; B or X goes back. That press shapes nothing where it lands.
- Its cursor is fast: from one corner of the world to the other in a second and a quarter (before, the big map's took
  2.3 seconds to cross the world from side to side and 3.1 from corner to corner), and a short push is still a short
  way. A whole jump over 160 tiles, X, X, the stick, A, takes one second from the first press (three presses); on
  0.7.0's map the same took about 1.9.
- A tap or a click on the small map takes the view there at once, from the land or the bar.
- The big map in the middle of the screen is gone: the small one does its work without hiding the world, and two maps
  were one too many. Select does nothing now: the way to the map is X, like the bar.
- The small map is not drawn over the round's panel, the voyage's map, the ending or the pause menu, and it steps
  aside while a banner has the middle of the screen. In the last battle it stays: it covers nothing of the battle's.
- What it costs: one texture (384 by 300), a few rows of it made again each frame and sent to the GPU about twice a
  second, drawn as one quad with a frame and a ring over it. Timed with it and without it, turn
  about, in a town, in a full world from the wide view and in the last battle: about a hundredth of a millisecond a
  frame on a Radeon RX 7600 on WebGPU and on GL alike (0.006 to 0.010 ms in the town and the full world; in the battle
  the difference is lost in the fight's own changes), which is two or three hundredths on a Radeon 780M.
- `tests/groundswell-pad.mjs` goes round the three, checks that the map's cursor starts at the view and covers over a
  hundred tiles in three quarters of a second, times a whole jump (it must land where the cursor was, on the land,
  within a second and a half of the first press), checks that the press that jumps raises nothing (and that the same
  press on the land does), that a tap on the small map goes to that tile, and that select is no second way in.
  `tests/groundswell-perf.mjs --minimap` times scenes with and without it, turn about.
- New README pictures.

## 0.7.1 (patch)

- Faster frames, with the same picture. On a Radeon 780M at 1080p a full world seen from the wide view, the dearest
  scene, went from 9.05 to 8.06 ms a frame on WebGPU and from 8.43 to 7.58 ms on GL; a town from the normal view from
  7.79 to 7.24 ms and from 7.01 to 6.69 ms; the last battle from 8.79 to 8.00 ms and from 7.98 to 7.60 ms. Every scene
  measured is now under 8.33 ms on both.
  - The miniature blur is laid over the sharp picture where it is out of focus, and the band in focus is left alone:
    before, the whole picture was read and written once more to change its top and its bottom.
  - On WebGPU the people and the small things are no longer drawn twice (once for depth alone, once for the picture):
    they hide little, and drawing them once is cheaper there. The land, what grows on it and the homes still are.
  - A home is a mesh for each of its materials, and each was a draw of its own into the sun's shadow map, where the
    material is nothing: a home now casts its shadow in one draw.
  - In the wide view, where a person is ten pixels tall, bodies and limbs have half the facets they have from the
    normal view (heads and hair the same): a thousand people there were nearly as many triangles as the picture has
    pixels.
  - Pictures taken before and after in twelve scenes, on GL and on WebGPU: from the close and the normal view at most
    three pixels in a thousand differ, by one or two steps of 255 in a channel; from the wide view the people's
    outlines differ by a pixel here and there (one or two pixels in a thousand plainly).
- The fair rival uses its powers a little more often (85 seconds between two, from 110). A player who plays well now
  wins about three matches in four against it (70 of 96, from 77 of 96; 38 of the 48 the gate plays, from 40); a
  newcomer's matches are as they were (gentle 44 of 48, fair 17 of 48, fierce 3 of 48), and so is the fierce rival (24
  of 48 against one who plays well). A match against it lasts a little longer for one who plays well: the middle one
  eighteen minutes, from sixteen; nine in ten are over by twenty-one, and none passes twenty-three.
- `tests/groundswell-matches.mjs` holds the skilled player against the fair rival to 70 to 80 in a hundred;
  `tests/groundswell-perf.mjs --passes` prints each render pass's GPU time on WebGPU, and its last scene times the last
  battle while it is being fought.

## 0.7.0

- No more clock. The last battle comes only when a god casts The Call: a minute later the hill rises, and everyone
  fights for it. Until somebody calls it there is no countdown; the bar at the top says what share of the world's
  people are yours instead.
- The rival casts The Call itself when it judges it would win, and when a match has gone on long with neither people
  able to finish the other. A gentle rival waits long and wants to be far ahead; a fierce one calls as soon as it is
  ahead. In every world of the voyage its god can call the last battle, whatever powers it has there.
- The hints say when to cast The Call (when your people are the stronger, and the mana nearly there), the round's
  panel and each world's panel say how a match ends, and the banner says who called it.
- The last battle has no clock either: it ends when one people is a tenth of the other. Two hosts standing at their
  flags apart, neither coming to the other, are drawn together once the muster is over, and bands hunting the last of
  the other host go round a home or a bank in their way instead of standing against it.
- X now goes round: the bar, then the map of the whole world, then the land again (B goes back from either). On the
  map the stick moves its cursor fast and A takes the view there; select still opens it, and a tap on it still jumps.
- The map is a panel the world shows through, with a soft edge: your homes and people, the rival's, where the hill will
  rise, and a frame round what you see now.
- New README pictures.

## 0.6.4

- The Great Tide's wave is water: clear and green where it is thin, darker where it is thick, white only where it
  breaks, and broken into lace there. Its spray is a fine mist lit by the sun, not a field of white grit.
- No more long straight lines across the water after a tide: each piece of the water is drawn again when its
  neighbours' water moves while a tide is in, and when the tide changes, so the two sides of an edge always agree.
- Low Country is a low green country by the sea: wet meadow and marsh grass under a soft sea light, grass down to the
  water, and the sea's own water in its dykes. It no longer looks frosted.
- A film of still water over flat low ground lies dark with the sky in it, with no surf: Sallow Fen's banks and Low
  Country's hollows no longer read as rime. Mist on low ground veils the grass instead of whitening it.
- A tide's water is silted brown all through, not blue where it is deep.
- New README pictures.

## 0.6.3

- Built on cartwheel-engine 0.127.1.
- Land raised fast out of the sea no longer turns a strait white from one frame to the next: the foam of water pushed
  aside swells and fades.
- The Great Tide over flat land is a sheet of brown water with a ragged hem, not a white pattern that read as snow; the
  back of its wave is water, its lip white.
- The sea where the hill will rise churns in thin streaks instead of white blots.
- The countdown before the last battle reads 1:09, not 0:69.
- The families' stones stand off the fields, yards and paths, on level ground: nobody hoes round a grave, and a stone
  a home grows over is set again nearby.

## 0.6.2

- The hint over the bar no longer flickers. In a world that brings a power, once it had been cast (or after ten
  minutes), the hint that another power could be cast came and went every frame while there was mana for it. A hint
  now changes at most once a second.

## 0.6.1

- On GL, people and trees seen from the normal view and further off are whole again: half of each person was missing.
- On narrow dry ground in the last battle a big host's numbers do count for less now; before, they hardly did. The top
  of the screen says when the ground is too narrow for all of a people, and the hints how to make it so. Nobody wades
  into the sea to get round, and whoever stands in it strikes softer still.
- People have elbows: they hold spears, hoes, pails and each other's hands with bent arms.
- Clothes are matte, with folds that take the light.
- The Great Tide runs in over the land with a ragged hem of foam, and its crest sinks away at a bank or a wall.
- The last battle takes less work to draw.
- The fair rival fights the last battle a little better, and high ground is worth a little less.
- The Dry Steps is easier, in step with the voyage.

## 0.6.0

- The last battle is fought, and what you do in it matters. The two peoples draw up in ranks on either side of the hill,
  and meet. Whoever stands higher strikes harder, whoever stands in water hardly strikes at all, and on narrow dry
  ground a big host cannot bring all its people to bear: so shape the land under them. Plant the flag and your people
  stand there; choose Fight and they go for the rival. Landbreak, Mire, Champion and Firemount can still be cast. The
  rival does all of it too.
- The hints say what to do in it, and the top of the screen who has the higher ground.
- Those who fall lie where they fell, and their own kneel by them.
- People have knees: they stride, dig, fight and flinch with their feet on the ground.
- Faces have brows, cheeks and lips, and hair lies in locks, seen close.
- The Great Tide throws up spray, drops and mist, and its edge runs over the land in a smooth line.
- Raiders and armies march in file, round a corner as round a corner.
- Low Country is easier, Winter Wall harder, in step with the voyage.

## 0.5.1

- People stand on the ground: nobody's feet leave it when they are startled, or in a fight.

## 0.5.0

- Every power is worth its price. The Mire and the Firemount reach further and leave fewer alive; the Great Tide leaves
  wreckage on the fields it takes; the champion goes faster. The champion costs 400, the Firemount 500, the Great Tide
  600 and the Call 800.
- A champion goes home when a people has three homes left, and the Call gives a minute and a half's warning.
- The six worlds that bring a power need it: a smaller island of your own on three of them, the rival's homes down in a
  bowl, or on land hardly above the sea, or far out of reach. The game tells you when to save for the power, and when
  you have it.
- The voyage climbs smoothly, from worlds that are all but sure to the Old Country, the hardest.
- Fair and fierce set further apart. The rival weighs what each power would do before it casts one.
- The people remember. What is said as a world begins and ends answers what happened: who was lost, where, to whose
  people, and what took the world the last time.
- A home of the families that is taken back is theirs again.
- The sea and the pools are each world's own colour: peat water in the fens, cold blue by the snow.
- Less work for the processor when the sea is nearly still.

## 0.4.0

- The voyage: a campaign of twenty worlds, on a map of the sea. Win one and the next opens; a world lost can be tried
  again at once. What has been won is kept.
- Each world its own land: islands, a ring, a causeway, cliffs, deep woods, a fen, a long valley, a mountain wall; each
  its own look, by day, dusk or moonlight, in autumn or under snow; and rivals who raid, or save for the storm, or leave
  you be until you strike.
- Six families sail from world to world. Their homes are known by name, and whoever does not come out of one has a stone
  that goes where the others do.
- The rally flag, the modes and the six powers come one at a time.
- An ending. The single match is a press away from the map.
- Willows hang in leaf, not in threads.

## 0.3.0

- Six powers, cast from the bar with mana and aimed with the cursor: Landbreak tears the ground open, Mire lays a bog,
  Champion sends your leader out to burn the rival's homes, Firemount heaves up a mountain that pours out lava, Great
  Tide raises the sea over the low land, and the Call brings the Groundswell at once.
- The rival casts them too, more of them the harder it is. A ring on the ground and a mark on the screen warn you, and
  shaping the land answers every one.
- People run from what they see coming, stare at what is further off, and mourn what was lost.
- The view draws back when trouble comes to a home nearby. Homes burn from their windows and roofs and are mended.
- People in grown proportions, with hands that meet in the dance; trees and sheep make way for a new home.
- The shore's foam follows the water's edge.
- The hill of the last battle sheds its water as it rises, with no white sheets on it, and boats clear it.
- A player who has chosen Fight is told the way to the rival, not to choose Settle.

## 0.2.1

- The sea is water: no checkerboard in it, deep blue offshore, soft shallows, and sunlight in streaks.
- The opening that shows your cursor behind a home is clear; it could be solid black.
- The steps in the land are banks of earth and stone with the turf hanging over them, in clean lines.
- Grass, hedges, bushes, ferns and flowers remade, and the trees throw leafy shadows.
- The people have faces, gowns, beards and folds in their clothes, and their washing hangs and blows on the line.
- The bar's captions fit their boxes, a long hint no longer covers what is under the cursor, and the last battle's
  counts say when the homes are empty.

## 0.2.0

- Taking homes pays: everyone at a home's walls fights together, and some of a taken home's people join its taker.
- People march nearly twice as far before they tire.
- Gentle, fair and fierce set further apart.
- A last battle always ends: after four minutes the smaller people lose.
- People grip their tools with both hands.

## 0.1.0

The first release: one whole match against a rival god.

- Raise and lower the land. Your people find the flat ground, settle it, till it and spread; nobody takes orders.
- Homes grow with their fields, from a camp to a citadel.
- The rally flag, the Level tool and what your people should do, all on the bottom bar.
- A rival god across the sea, gentle, fair or fierce, playing by the same rules as you.
- The Groundswell: after sixteen minutes, one last battle for the hill in the middle of the world.
- Village life that turns to alarm when the rival comes, and music that turns with it.
- Played on a pad: the d-pad or left stick, four face buttons and the shoulders.
- One cart, `groundswell.wasc`, for WebGPU and GL.

The levels are still being tuned: fair and fierce are hard on a newcomer.
