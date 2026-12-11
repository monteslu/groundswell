#!/usr/bin/env bash
# Groundswell's launcher art and README shots from the cart itself, through romdev (scripts/burst.mjs): the town by the
# shore (the showcase command) with the HUD for the shots, without it for the background, title, cover and icon; close
# and wide; the last battle of a match; the overview map. ROMDEV_URL picks the server.
#   scripts/make-art.sh <set>     the README shots are named for the set (art/<set>-1.jpg ...): a new one each time, as
#                                 browsers keep the old pictures; the last set goes, and the README names the new one
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
SET=${1:?the name of the new set of README shots}
A=games/groundswell/art
T=out/art
mkdir -p "$T" "$A"
B="node scripts/burst.mjs"
$B art-town --pre 10 --cmd showcase --settle 760 --frames 2 --every 2 >/dev/null
$B art-clean --env GROUNDSWELL_NO_HUD=1 --pre 10 --cmd showcase --settle 760 --frames 2 --every 2 >/dev/null
$B art-close --env GROUNDSWELL_NO_HUD=1 --pre 10 --cmd "showcase few" --cmd "goto 72.2 127.2" --cmd "step 0" --settle 2560 --frames 2 --every 2 >/dev/null
$B art-wide --env GROUNDSWELL_NO_HUD=1 --pre 10 --cmd showcase --cmd "step 2" --settle 760 --frames 2 --every 2 >/dev/null
$B art-battle --pre 10 --cmd "seed 2" --cmd "rival 1" --cmd "warp 150" --cmd "warp 150" --cmd "warp 150" --cmd "warp 150" --cmd "warp 150" --cmd "warp 150" --cmd "warp 70" --cmd "goto 128 128" --settle 1500 --frames 2 --every 2 >/dev/null
$B art-map --pre 10 --cmd "seed 2" --cmd "rival 1" --cmd "warp 150" --cmd "warp 150" --cmd "warp 60" --settle 30 --pad "select@4;@20" --frames 1 --every 24 >/dev/null
P() { n=$1; shift; $B art-$n --env GROUNDSWELL_NO_HUD=1 --pre 10 --cmd showcase --settle 200 "$@" --every "${@: -1}" >/dev/null; }
P quake --then "power 0 66 130 1" --frames 300
P mire --then "power 1 66 130 1" --frames 700
P mount --then "power 3 66 130 1" --frames 1180
P tide --then "power 4 66 130 1" --frames 520
P hero --then "hero -1.5 1.5" --frames 80
$B art-call --env GROUNDSWELL_NO_HUD=1 --pre 10 --cmd "seed 2" --cmd "rival 1" --cmd "warp 150" --cmd "warp 150" --cmd "warp 120" --cmd "goto 128 128" --cmd "power 5 128 128 0" --settle 2160 --frames 2 --every 2 >/dev/null
pick() { ls out/burst/"$1"/*.png | tail -1; }
convert "$(pick art-town)" -quality 90 "$A/$SET-1.jpg"
convert "$(pick art-close)" -quality 90 "$A/$SET-2.jpg"
convert "$(pick art-wide)" -quality 90 "$A/$SET-3.jpg"
convert "$(pick art-battle)" -quality 90 "$A/$SET-4.jpg"
convert "$(pick art-map)" -quality 90 "$A/$SET-5.jpg"
convert "$(pick art-quake)" -quality 90 "$A/$SET-power-1.jpg"
convert "$(pick art-mire)" -quality 90 "$A/$SET-power-2.jpg"
convert "$(pick art-mount)" -quality 90 "$A/$SET-power-3.jpg"
convert "$(pick art-tide)" -quality 90 "$A/$SET-power-4.jpg"
convert "$(pick art-hero)" -quality 90 "$A/$SET-power-5.jpg"
convert "$(pick art-call)" -quality 90 "$A/$SET-power-6.jpg"
C="$(pick art-clean)"
convert "$C" -quality 90 "$A/background.jpg"
FONT=games/groundswell/assets/fonts/Cinzel.ttf
convert -size 1800x420 xc:none -font "$FONT" -pointsize 220 -gravity center -fill '#2b2417' -stroke '#2b2417' -strokewidth 10 -annotate 0 'Groundswell' -fill '#ffe2a6' -stroke '#ffe2a6' -strokewidth 2 -annotate 0 'Groundswell' -trim +repage -bordercolor none -border 40 -resize 1600x "$A/logo.png"
shade() { convert -size "$1" gradient:'rgba(8,16,28,0.62)'-'rgba(8,16,28,0)' "$T/shade.png"; }
shade 1920x420
convert "$C" "$T/shade.png" -gravity north -composite \( "$A/logo.png" -resize 1100x \) -gravity north -geometry +0+60 -composite -quality 90 "$A/title.jpg"
# the cover: the whole height of the picture, cut to its shape
shade 1200x620
convert "$C" -gravity center -crop 720x1080+60+0 +repage -resize 1200x1800 "$T/shade.png" -gravity north -composite \( "$A/logo.png" -resize 1060x \) -gravity north -geometry +0+150 -composite -quality 90 "$A/cover.jpg"
convert "$C" -gravity center -crop 560x560-20-30 +repage -resize 512x512 "$A/icon.png"
cat > "$A/art.json" <<JSON
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "$SET-1.jpg", "label": "A town by the shore: castles, tiled houses and the people at work in their fields" },
    { "path": "$SET-2.jpg", "label": "Close: the people of a homestead in a ring on their green, the wash on the line" },
    { "path": "$SET-4.jpg", "label": "The Groundswell: a hill heaved up out of the sea, and everyone left in the world fighting for it" },
    { "path": "$SET-power-3.jpg", "label": "The Firemount: a mountain heaves up under a town and lava runs down it to the sea" },
    { "path": "$SET-power-4.jpg", "label": "The Great Tide: the sea over the low land" },
    { "path": "$SET-power-1.jpg", "label": "The Landbreak: the ground torn open under a town" }
  ]
}
JSON
for old in $(grep -oE 'art/[a-z0-9]+-(power-)?[1-6]\.jpg' README.md | sort -u); do case "$old" in art/$SET-*) ;; *) rm -f "games/groundswell/$old" ;; esac; done
sed -i -E "s#art/[a-z0-9]+-(power-)?([1-6])\.jpg#art/$SET-\1\2.jpg#g" README.md
rm -rf out/burst/art-* out/art-*.gif "$T"
echo "art written to $A"
