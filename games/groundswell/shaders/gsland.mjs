// Groundswell: the land. From world position and normal (no uv layout): grass on the flats, a lighter, yellower green
// where the ground is level enough to settle, rock in strata on the slopes, sand by the sea, snow on the peaks, the
// sea bed under the water; crops in rows on a settlement's fields.
//   gs (per vertex)  x crop (0..1), y wet, z flat, w whose field (0 the player's people, 1 the rival's)
//   noise            a tiling noise (red)
//   time             seconds
export const name = 'gsland';
export const params = { noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true }, time: 'float' };

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { positionWorld, normalWorld, attribute, texture, mix, smoothstep, vec2, vec3, vec4, float, sin, clamp, fract, floor, step } = TSL;
  const P = positionWorld;
  const up = normalWorld.y;
  const gs = attribute('gs', 'vec4');
  const nA = texture(p.noise, P.xz.mul(0.035)).x;
  const nB = texture(p.noise, P.xz.mul(0.16).add(vec2(0.31, 0.17))).x;
  const nC = texture(p.noise, P.xz.mul(1.9)).x;
  const grain = nC.mul(0.45).add(0.75);
  // grass: meadow, with dry patches and darker hollows
  let grass = mix(vec3(0.13, 0.30, 0.07), vec3(0.30, 0.46, 0.12), smoothstep(0.30, 0.72, nA));
  grass = mix(grass, vec3(0.50, 0.46, 0.20), smoothstep(0.60, 0.85, nB).mul(0.45));
  grass = mix(grass, grass.mul(1.12).add(vec3(0.05, 0.05, 0.0)), clamp(gs.z, 0, 1).mul(0.55));
  grass = grass.mul(grain);
  // rock in strata on the slopes
  const s = P.y.mul(5.0).add(texture(p.noise, vec2(P.x.add(P.z).mul(0.05), P.y.mul(0.1))).x.mul(3.5));
  const band = sin(s).mul(0.5).add(0.5);
  let rock = mix(vec3(0.44, 0.38, 0.32), vec3(0.28, 0.27, 0.29), smoothstep(0.3, 0.7, band)).mul(nB.mul(0.5).add(0.7));
  const flatness = smoothstep(0.82, 0.95, up);
  let col = mix(rock, grass, flatness);
  // the shore: sand, wetter and darker under the water
  const sand = vec3(0.78, 0.70, 0.50).mul(nC.mul(0.2).add(0.88));
  col = mix(col, sand, smoothstep(0.75, 0.35, P.y));
  // peaks: snow on what is not too steep
  const snow = smoothstep(5.4, 6.2, P.y).mul(smoothstep(0.6, 0.8, up));
  col = mix(col, vec3(0.93, 0.95, 0.98), snow);
  // fields: crop rows, turned by the owner's side so two peoples' fields read apart
  const rowc = mix(P.x.add(P.z), P.x.sub(P.z), step(0.5, gs.w));
  const row = smoothstep(-0.3, 0.5, sin(rowc.mul(7.5)));
  const crop = mix(vec3(0.62, 0.53, 0.20), vec3(0.34, 0.44, 0.12), row).mul(nC.mul(0.35).add(0.8));
  col = mix(col, crop, clamp(gs.x, 0, 1).mul(flatness).mul(0.85));
  // wet ground
  col = mix(col, col.mul(0.55), clamp(gs.y, 0, 1));
  // the sea bed: paler and bluer with depth
  col = mix(col, vec3(0.30, 0.42, 0.42), smoothstep(0.2, -1.2, P.y));
  return { color: vec4(col.mul(base.color.rgb), 1), roughness: mix(base.roughness, float(0.55), clamp(gs.y, 0, 1).mul(0.6)) };
}
