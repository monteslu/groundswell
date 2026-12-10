#!/usr/bin/env bash
# Groundswell's launcher art and README shots from the cart itself, through romdev (scripts/burst.mjs): the bot's play
# (groundswell_auto) with the HUD for the shots, without it for the background, title, cover and icon.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
A=games/groundswell/art
T=out/art
mkdir -p "$T" "$A"
B="node scripts/burst.mjs"
$B art-grow --app groundswell_auto --pre 0 --settle 0 --pad "" --frames 4200 --every 4200 >/dev/null
$B art-flag --app groundswell_auto --pre 0 --settle 0 --pad "" --frames 9600 --every 9600 >/dev/null
$B art-channel --cmd "seed 1" --cmd "mana 900" --cmd "goto 8.6 64" --pre 30 --settle 60 --pad "10*east@24;right,down@9" --pad "@90" --frames 1 --every 420 >/dev/null
$B art-clean --app groundswell_auto --env GROUNDSWELL_NO_HUD=1 --pre 0 --settle 0 --pad "" --frames 4200 --every 4200 >/dev/null
$B art-map --pre 1200 --pad "select@4;@16" --frames 1 --every 20 >/dev/null
pick() { ls out/burst/"$1"/*.png | tail -1; }
convert "$(pick art-grow)" -quality 90 "$A/shot-1.jpg"
convert "$(pick art-channel)" -quality 90 "$A/shot-2.jpg"
convert "$(pick art-flag)" -quality 90 "$A/shot-3.jpg"
convert "$(pick art-map)" -quality 90 "$A/shot-4.jpg"
convert "$(pick art-clean)" -quality 90 "$A/background.jpg"
FONT=games/groundswell/assets/fonts/Cinzel.ttf
convert -size 1800x420 xc:none -font "$FONT" -pointsize 220 -gravity center -fill '#2b2417' -stroke '#2b2417' -strokewidth 10 -annotate 0 'Groundswell' -fill '#ffe2a6' -stroke '#ffe2a6' -strokewidth 2 -annotate 0 'Groundswell' -trim +repage -bordercolor none -border 40 -resize 1600x "$A/logo.png"
convert "$(pick art-clean)" \( "$A/logo.png" -resize 1100x \) -gravity north -geometry +0+60 -composite -quality 90 "$A/title.jpg"
convert -size 1200x1800 gradient:'#3a4a5c'-'#131a24' \( "$(pick art-clean)" -resize 1200x \) -gravity center -geometry +0+80 -composite \( "$A/logo.png" -resize 1000x \) -gravity north -geometry +0+220 -composite -quality 90 "$A/cover.jpg"
convert "$(pick art-clean)" -gravity center -crop 620x620+0+0 +repage -resize 512x512 "$A/icon.png"
cat > "$A/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "The land levelled round the first homes: fields in rows, a hall with its towers, the bottom bar with the mana" },
    { "path": "shot-2.jpg", "label": "A channel dug in from the shore, the sea run up it" },
    { "path": "shot-3.jpg", "label": "The rally flag planted: the people come to it" },
    { "path": "shot-4.jpg", "label": "The overview map of the world" }
  ]
}
JSON
echo "art written to $A"
