# Groundswell

A god game for one player, on [cartwheel-engine](https://github.com/monteslu/cartwheel-engine). You never give
anyone an order. You raise and lower the land, and your people find the flat ground you make, settle it, till its
fields, and spread. Plant the rally flag and they come to it.

![A town by the shore: castles, tiled houses and people at work in their fields](games/groundswell/art/shot-1.jpg)

| | |
|---|---|
| ![The Level tool: flat ground round a hall, which grows into a citadel](games/groundswell/art/shot-2.jpg) | ![A pit dug beside the village](games/groundswell/art/shot-3.jpg) |
| ![The town from above](games/groundswell/art/background.jpg) | ![The overview map of the world](games/groundswell/art/shot-4.jpg) |

It ships as one cart, `groundswell.wasc`: the same file runs on WebGPU where a host has it and on GL where it does
not. It is played on a pad (a touch host draws one on screen).

## Playing

| Pad | |
|---|---|
| d-pad or left stick | move the cursor (the view follows near the edges) |
| A (hold) | raise the land, faster the longer it is held |
| B (hold) | lower the land |
| X | the bottom bar: what your people should do, the rally flag, the Level tool, the map; B or X to come back |
| Y | jump to the next place that matters (the flag, your leader, a battle, your homes) |
| shoulders | turn the view a quarter |
| select | the whole world |
| start | pause |

Your people settle flat ground. The flat tiles round a home at its own height are its fields, and the more fields a
home has, the bigger it grows: a camp, a lodge, a homestead, a hall, and with a whole level square round it, a
citadel. A full home sends out a walker to settle somewhere new. Every person adds to your mana, and shaping the land
spends it. Dig a channel in from the shore and the sea runs up it; keep your homes out of the water.

This is an early build: the land, the water, the people and the rally flag are in; a rival god and its powers are
next.

## Building

```sh
scripts/fetch-deps.sh               # the pinned engine SDKs (scripts/deps.lock)
scripts/build.sh                    # this machine's build and the cart (build/cart-wgpu/carts/groundswell.wasc)
node tests/groundswell-rules.mjs    # the rules, with no GPU
```

The license is in [LICENSE](LICENSE).
