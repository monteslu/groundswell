# Groundswell

A god game for one player, on [cartwheel-engine](https://github.com/monteslu/cartwheel-engine). You never give
anyone an order. You raise and lower the land, and your people find the flat ground you make, settle it, till its
fields, and spread. Plant the rally flag and they come to it. Across the sea another god is doing the same for its own
people, and the world is not big enough for both.

![A town by the shore: castles, tiled houses and people at work in their fields](games/groundswell/art/hearth-1.jpg)

| | |
|---|---|
| ![Close: the people of a homestead dance on their green](games/groundswell/art/hearth-2.jpg) | ![Wide: the whole shore and its villages](games/groundswell/art/hearth-3.jpg) |
| ![The Groundswell: everyone left fights for the hill in the middle of the world](games/groundswell/art/hearth-4.jpg) | ![The overview map of the world: two islands](games/groundswell/art/hearth-5.jpg) |

It ships as one cart, `groundswell.wasc`: the same file runs on WebGPU where a host has it and on GL where it does
not. It is played on a pad (a touch host draws one on screen).

## Playing

| Pad | |
|---|---|
| d-pad or left stick | move the cursor (the view follows near the edges) |
| A (hold) | raise the land, up to three levels a press |
| B (hold) | lower the land |
| X | the bottom bar: what your people should do, the rally flag, the Level tool, the map; B or X to come back |
| Y | jump to the next place that matters (the flag, your leader, a battle, your homes) |
| left shoulder, right shoulder | step the view out and in: close, normal, wide |
| select | the whole world |
| start | pause |

Your people settle flat ground. The flat tiles round a home at its own height are its fields, and the more fields a
home has, the bigger it grows: a camp, a lodge, a homestead, a hall, and with a whole level square round it, a
citadel. Woods, scrub and stones are no field until you shape the ground or clear it with the Level tool. A full home
sends out a walker to settle somewhere new, if there is room for one. Every person adds to your mana, and shaping the
land spends it; land raised out of the sea costs double. You shape only where your own people are near.

### The rival

Another god has the island across the sea, and plays by the same rules: its hand moves over the map, and the panel at
the top left says what it is at. Pick it as a match begins: gentle, fair or fierce. They differ only in how quick and
how clever the hand is, never in what it is given.

| Rival | |
|---|---|
| gentle | a slow hand that rests often; crosses the sea after eight minutes and seldom fights |
| fair | a person's pace; crosses after six minutes, and fights when it is the stronger |
| fierce | a quick hand that hardly rests; builds for five and a half minutes, then crosses, and gathers its people before it strikes |

Raise a bridge of land to reach it, or wait for its own. Set your people to Fight and they storm its homes; every band at
a home's walls counts, so strike together. A home taken is yours, and some of its people with it. Leave the rival no people and you have won; lose all of yours and it has. A match cannot go on for
ever: after sixteen minutes the Groundswell comes. A hill heaves up out of the sea in the middle of the world, every
home empties, and both peoples march to one last battle.

## Building

```sh
scripts/fetch-deps.sh               # the pinned engine SDKs (scripts/deps.lock)
scripts/build.sh                    # this machine's build and the cart (build/cart-wgpu/carts/groundswell.wasc)
node tests/groundswell-rules.mjs    # the rules, with no GPU
```

## Credits

The stone, tile, timber, ground and leaf photographs are CC0, from [Poly Haven](https://polyhaven.com);
[assets-src/CREDITS.md](assets-src/CREDITS.md) lists each. The buildings, people and trees are the game's own. The
code's license is in [LICENSE](LICENSE).
