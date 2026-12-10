#!/usr/bin/env bash
# The photographed materials, from Poly Haven's CC0 sets (assets-src/CREDITS.md lists each) to what the game packs:
# games/groundswell/assets/tex/<name>_c.jpg the colour, _n.jpg the normals, _p.jpg occlusion, roughness (cwpack makes
# them KTX2). The sources are fetched into out/src/tex by assets-src/fetch.py.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
S=out/src/tex; T=games/groundswell/assets/tex
mkdir -p $T
# name, source, size, crop (of the 2048 source), colour grade
make() {
  local n=$1 s=$2 px=$3 crop=$4; shift 4
  convert $S/${s}_d.jpg -crop $crop +repage -resize ${px}x${px}! "$@" -quality 93 $T/${n}_c.jpg
  convert $S/${s}_n.jpg -crop $crop +repage -resize ${px}x${px}! -quality 94 $T/${n}_n.jpg
  convert $S/${s}_arm.jpg -crop $crop +repage -resize ${px}x${px}! -quality 92 $T/${n}_p.jpg
  for k in c n p; do printf 'texture.format = ktx2\ntexture.mode = uastc\ntexture.color = %s\ntexture.mips = true\n' "$([ $k = c ] && echo srgb || echo linear)" > $T/${n}_$k.jpg.cwimport; done
}
F=2048x2048+0+0
make clay clay_roof_tiles_03 1024 $F -modulate 118,80,99
make thatch reed_roof_03 1024 1400x1400+300+620 -modulate 118,92,99
make slate roof_slates_03 1024 2048x1870+0+178 -modulate 92,90,100
make plaster plastered_wall 1024 $F -modulate 112,100,100 -fill '#f2e2c0' -colorize 38
make rubble stone_wall 1024 $F -modulate 96,82,100
make dressed rustic_stone_wall 1024 $F -modulate 122,58,100
make timber rough_wood 1024 $F -modulate 112,70,100 -fill '#5b412a' -colorize 42
make grass leafy_grass 1024 $F
make rock rock_face_03 1024 $F -modulate 100,80,100
make soil brown_mud_02 1024 $F -modulate 125,110,100
make sand coast_sand_01 1024 $F -modulate 122,95,100
make dirt farm_soil 1024 $F -modulate 135,85,100
