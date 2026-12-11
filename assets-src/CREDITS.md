# Where the pictures come from

All of it is CC0 (public domain), from [Poly Haven](https://polyhaven.com).

| In the game | Poly Haven asset |
|---|---|
| tex/clay (roof tiles) | clay_roof_tiles_03 |
| tex/thatch | reed_roof_03 |
| tex/slate | roof_slates_03 |
| tex/plaster | plastered_wall |
| tex/rubble | stone_wall |
| tex/dressed (cut stone) | rustic_stone_wall |
| tex/timber | rough_wood |
| tex/grass | leafy_grass |
| tex/rock | rock_face_03 |
| tex/soil | brown_mud_02 |
| tex/sand | coast_sand_01 |
| tex/dirt | farm_soil |
| tex/leaf (leaves, grasses, bark) | island_tree_01, fir_tree_01, shrub_01, shrub_04, weed_plant_02, grass_bermuda_01, bark_brown_02 |

The files under `games/groundswell/assets/tex` are made from these by `textures.sh` and `foliage.py`. The homes under
`games/groundswell/assets/models` are this game's own, built by `homes.py`; the people, the beasts and the trees are
its own too, built in code (`games/groundswell/src/models.c`).

The sounds under `games/groundswell/assets/sound` are the game's own: `sounds.py` makes every one of them, the tune too.

The smoke's sheet (`tex/smoke.png`) is made by `smoke.mjs` alone: the game's own.
