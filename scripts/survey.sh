#!/usr/bin/env bash
# The program survey (development): every material the game draws into programs/groundswell.txt. Runs the dual cart
# (which must be built: TARGETS=cart-wgpu scripts/build.sh) through romdev, on the staged scene that shows every kind
# of thing at once, on GL and WebGPU; then the cart is rebuilt with the new table. ROMDEV_URL picks the server.
# Arguments go to programs.mjs (while iterating: --presets high --no-switch --no-rungs, a tenth of the runs).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
node deps/cartwheel-sdk/linux-x64/tools/programs.mjs --carts groundswell_auto --frames 300 --scene GROUNDSWELL_STAGE=show "$@"
echo "survey done"
