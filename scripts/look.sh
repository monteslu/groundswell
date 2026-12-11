#!/usr/bin/env bash
# look: the cart on this machine's romdev, from its title into play, then debug commands and shots (development).
#   scripts/look.sh <out.png> [frames] [command ...]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
OUT=$1; FRAMES=${2:-600}; shift; shift || true
export RD_SESSION=${RD_SESSION:-gs-look}
R="node scripts/rd.mjs"
$R loadMedia "{\"platform\":\"wasmcart\",\"path\":\"$PWD/build/cart-wgpu/carts/${CART:-groundswell}.wasc\",\"gpuPower\":\"low-power\",\"wgpu\":${WGPU:-true},\"deterministicSeed\":1}" >/dev/null
$R input "{\"op\":\"timeline\",\"timeline\":[{\"frame\":200,\"buttons\":[\"south\"],\"holdFrames\":4},{\"frame\":240,\"buttons\":[\"west\"],\"holdFrames\":4},{\"frame\":300,\"buttons\":[\"south\"],\"holdFrames\":4}],\"untilFrame\":340}" >/dev/null
for c in "$@"; do $R wasm "{\"op\":\"command\",\"text\":\"$c\"}" | head -c 200; echo; done
$R frame "{\"op\":\"step\",\"frames\":$FRAMES}" >/dev/null
$R frame "{\"op\":\"screenshot\",\"path\":\"$(realpath -m "$OUT")\"}" >/dev/null
