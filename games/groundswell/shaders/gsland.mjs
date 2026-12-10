// Groundswell: the land. From world position and normal (no uv layout): terraces, each level a colour of its own from
// the lush low meadows to the bare heights, the banks between them bare earth in strata with the turf hanging over
// the lip; sand by the sea, snow on the peaks, the sea bed (with the sun's web of light on it) under the water; crops
// in rows on a settlement's fields. Beyond the god's reach the colour drains, and a line of light marks where.
//   gs (per vertex)  x crop (0..1), y how open to the sky, z flat, w whose field (0 the player's people, 1 the rival's)
//   noise            a tiling noise (red); reach: the world seen from above, red the player's reach, green the rival's
//   unit             x a level's height (m), y how bright the reach's line is (0..1), z how much the reach shows (0..1), w seconds
export const name = 'gsland';
export const params = {
  noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  reach: { texture: true, wrap: 'clamp', filter: 'linear' },
  paths: { texture: true, wrap: 'clamp', filter: 'linear' },
  unit: 'vec4',
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { positionWorld, normalWorld, attribute, texture, mix, smoothstep, vec2, vec3, vec4, float, sin, clamp, step, abs, max, fract } = TSL;
  const P = positionWorld;
  const up = normalWorld.y;
  const gs = attribute('gs', 'vec4');
  const t = p.unit.w;
  const nA = texture(p.noise, P.xz.mul(0.035)).x.toVar();
  const nB = texture(p.noise, P.xz.mul(0.16).add(vec2(0.31, 0.17))).x.toVar();
  const nC = texture(p.noise, P.xz.mul(1.3)).x.toVar();
  const L = P.y.div(p.unit.x).toVar(); // the height in levels
  const lv = L.add(0.35).toVar();
  // a terrace's turf: greener low, golden, then russet and bare as it climbs; neighbours differ a little more, odd from even
  let grass = mix(vec3(0.150, 0.270, 0.060), vec3(0.175, 0.300, 0.062), smoothstep(1.6, 2.4, lv));
  grass = mix(grass, vec3(0.215, 0.315, 0.070), smoothstep(2.6, 3.4, lv));
  grass = mix(grass, vec3(0.280, 0.320, 0.085), smoothstep(3.6, 4.4, lv));
  grass = mix(grass, vec3(0.350, 0.300, 0.110), smoothstep(4.6, 5.4, lv));
  grass = mix(grass, vec3(0.420, 0.280, 0.140), smoothstep(5.6, 6.4, lv));
  grass = mix(grass, vec3(0.360, 0.310, 0.250), smoothstep(6.6, 7.4, lv));
  const odd = abs(fract(L.mul(0.5)).sub(0.5)).mul(2.0);
  grass = grass.mul(mix(float(0.90), float(1.10), odd));
  grass = grass.mul(mix(float(0.74), float(1.18), smoothstep(0.25, 0.75, nA)));
  grass = mix(grass, vec3(0.34, 0.30, 0.07), smoothstep(0.62, 0.85, nB).mul(0.35));
  // flock: the short nap of a model's grass
  const nap = texture(p.noise, P.xz.mul(5.3)).x;
  grass = grass.mul(nC.mul(0.40).add(0.78)).mul(nap.mul(0.70).add(0.66));
  // the banks: cut like a model's, in clean layers: turf folded over the lip, dark soil, clay, and coursed stone below
  const fr = fract(L.sub(0.02)).add(nB.sub(0.5).mul(0.10)).toVar();
  const along = P.x.sub(P.z).mul(0.7071).add(P.x.add(P.z).mul(0.7071));
  const course = smoothstep(0.02, 0.06, abs(fract(fr.mul(6.2)).sub(0.5)).sub(0.40).mul(-1.0).add(0.06));
  const joint = smoothstep(0.0, 0.05, abs(fract(along.mul(1.6).add(step(0.5, fract(fr.mul(3.1))).mul(0.5))).sub(0.5)));
  const stone = vec3(0.520, 0.440, 0.340).mul(texture(p.noise, P.xz.mul(0.7).add(P.y.mul(0.5))).x.mul(0.7).add(0.65)).mul(course.mul(0.28).add(0.72)).mul(joint.mul(0.18).add(0.82));
  const clay = vec3(0.600, 0.350, 0.160).mul(nC.mul(0.45).add(0.78));
  const soil = vec3(0.250, 0.135, 0.065);
  let rock = mix(stone, clay, smoothstep(0.36, 0.40, fr));
  rock = mix(rock, soil, smoothstep(0.64, 0.67, fr));
  const bank = float(1).sub(smoothstep(0.83, 0.89, up));
  const hang = smoothstep(0.77, 0.80, fr.add(nC.sub(0.5).mul(0.16)));
  let col = mix(grass, rock, bank.mul(float(1).sub(hang)));
  // the lip of a terrace catches the light
  col = col.mul(float(1).add(bank.mul(hang).mul(0.45)));
  // the shore: sand
  const sand = vec3(0.640, 0.490, 0.260).mul(nC.mul(0.35).add(0.80));
  col = mix(col, sand, smoothstep(0.98, 0.72, L.add(nB.sub(0.5).mul(0.5))));
  // peaks: snow on what is not too steep
  col = mix(col, vec3(0.86, 0.90, 0.97), smoothstep(7.6, 8.6, L.add(nB.sub(0.5))).mul(smoothstep(0.6, 0.85, up)));
  // fields: crop rows, turned by the owner's side so two peoples' fields read apart: wheat, and a red grain
  const rival = step(0.5, gs.w);
  const rowc = mix(P.x.add(P.z), P.x.sub(P.z), rival);
  // (soft drills of it, each plant a speck, the light and dark of them drifting over the field)
  const row = sin(rowc.mul(15.7)).mul(0.5).add(0.5);
  const plant = smoothstep(0.35, 0.75, nC.mul(0.5).add(texture(p.noise, P.xz.mul(3.7)).x.mul(0.5)).add(row.mul(0.35)).sub(0.12));
  const ripe = mix(vec3(0.560, 0.440, 0.105), vec3(0.480, 0.220, 0.100), rival);
  const green = mix(vec3(0.300, 0.360, 0.070), vec3(0.330, 0.200, 0.080), rival);
  const crop = mix(green, ripe, plant.mul(0.62).add(nA.mul(0.35))).mul(row.mul(0.20).add(0.84));
  col = mix(col, crop, smoothstep(0.35, 0.65, gs.x).mul(float(1).sub(bank)).mul(0.85));
  // paths worn by feet from home to home, steps where they climb a bank
  const worn = smoothstep(0.30, 0.62, texture(p.paths, P.xz.mul(0.0078125).add(0.5)).x.add(nC.sub(0.5).mul(0.35)));
  const dirt = vec3(0.560, 0.410, 0.230).mul(nC.mul(0.35).add(0.72));
  col = mix(col, dirt, worn.mul(smoothstep(0.6, 0.9, L)).mul(0.85));
  // under the sea: paler, bluer, and the sun's web on it
  const web = texture(p.noise, P.xz.mul(0.31).add(vec2(t.mul(0.021), t.mul(0.013)))).x.sub(texture(p.noise, P.xz.mul(0.27).sub(vec2(t.mul(0.017), t.mul(-0.019)))).x);
  const under = smoothstep(0.50, 0.25, L);
  col = col.add(vec3(0.50, 0.46, 0.30).mul(smoothstep(0.10, 0.0, abs(web))).mul(under).mul(smoothstep(-2.6, 0.2, L)).mul(0.55));
  col = mix(col, vec3(0.10, 0.17, 0.16), smoothstep(0.2, -3.0, L).mul(0.7));
  // how open the ground is to the sky: the foot of a bank lies in shade
  col = col.mul(clamp(gs.y, 0.66, 1.22));
  // the shadows of clouds, drifting
  const cloud = texture(p.noise, P.xz.mul(0.0085).add(vec2(t.mul(0.0016), t.mul(0.0010)))).x;
  col = col.mul(mix(float(1.0), float(0.74), smoothstep(0.50, 0.70, cloud)));
  // the reach
  const rt = texture(p.reach, P.xz.mul(0.0078125).add(0.5)).toVar();
  const far = smoothstep(0.52, 0.44, rt.x).mul(p.unit.z).mul(p.unit.y);
  const grey = col.x.mul(0.3).add(col.y.mul(0.55)).add(col.z.mul(0.15));
  col = mix(col, vec3(grey.mul(0.52), grey.mul(0.60), grey.mul(0.74)), far.mul(0.30));
  const ashore = smoothstep(0.45, 0.65, L).mul(smoothstep(-0.10, 0.10, sin(P.x.mul(3.3)).mul(sin(P.z.mul(3.3)))));
  const line = float(1).sub(smoothstep(0.0, 0.011, abs(rt.x.sub(0.502)))).mul(p.unit.y).mul(0.8);
  const line2 = float(1).sub(smoothstep(0.0, 0.010, abs(rt.y.sub(0.502)))).mul(p.unit.y);
  return {
    color: vec4(col.mul(base.color.rgb), 1),
    emissive: base.emissive.add(vec3(0.22, 0.62, 1.30).mul(line.mul(ashore))).add(vec3(0.95, 0.14, 0.06).mul(line2.mul(0.7).mul(ashore))),
    roughness: base.roughness.mul(1.01),
  };
}
