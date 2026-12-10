// Groundswell: the land, from photographs (assets/tex, CC0): meadow on the terraces, earth and rock where the ground
// breaks into a bank, sand by the sea, and round the homes wheat at its different growths, ploughed strips and rows of
// vegetables, hay meadow, paths worn from door to door. From world position and normal (no uv layout).
//   gs (per vertex)  x a field's tile (0..1), y how open to the sky, z unused, w whose field
//   noise            a tiling noise (red); reach: the world seen from above, red the player's reach
//   lay              a window on the world, 128 tiles wide and wrapping: red paths, green wheat (how ripe), blue tilled
//                    ground, alpha hay
//   unit             x a level's height (m), y how bright the reach's line is (0..1), z how much the reach shows, w seconds
//   grassc, grassn ... the photographs: colour (sRGB) and normals
export const name = 'gsland';
const photo = (srgb) => ({ texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true, ...(srgb ? { srgb: true } : {}) });
export const params = {
  noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  reach: { texture: true, wrap: 'clamp', filter: 'linear' },
  lay: { texture: true, wrap: 'repeat', filter: 'linear' },
  unit: 'vec4',
  grassc: photo(true), grassn: photo(false), rockc: photo(true), rockn: photo(false), soilc: photo(true), sandc: photo(true),
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { positionWorld, normalWorld, attribute, texture, mix, smoothstep, vec2, vec3, vec4, float, sin, clamp, abs, max, normalize, cameraViewMatrix, dot } = TSL;
  const P = positionWorld;
  const up = normalWorld.y;
  const gs = attribute('gs', 'vec4');
  const t = p.unit.w;
  const nA = texture(p.noise, P.xz.mul(0.031)).x.toVar();
  const nB = texture(p.noise, P.xz.mul(0.13).add(vec2(0.31, 0.17))).x.toVar();
  const nC = texture(p.noise, P.xz.mul(1.1)).x.toVar();
  const L = P.y.div(p.unit.x).toVar(); // the height in levels
  const lv = L.add(0.35).toVar();
  const luma = (c) => dot(c, vec3(0.3, 0.55, 0.15));
  // turf: the photograph at two scales, so no tile of it shows, its colour drifting from lush to dry over the land
  const ga = texture(p.grassc, P.xz.mul(0.43)).rgb, gb = texture(p.grassc, vec2(P.x.mul(0.8).sub(P.z.mul(0.6)), P.x.mul(0.6).add(P.z.mul(0.8))).mul(0.117)).rgb;
  const gl = luma(ga).mul(luma(gb)).mul(5.2).toVar(); // light and dark of it
  let lush = mix(vec3(0.092, 0.235, 0.040), vec3(0.175, 0.315, 0.066), smoothstep(0.30, 0.70, nA));
  lush = mix(lush, vec3(0.290, 0.330, 0.105), smoothstep(0.58, 0.82, nB).mul(0.40));
  // higher ground is drier: each step up a little more so (height at a glance)
  lush = mix(lush, vec3(0.260, 0.320, 0.075), smoothstep(2.4, 3.6, lv).mul(0.55));
  lush = mix(lush, vec3(0.290, 0.265, 0.095), smoothstep(4.4, 5.6, lv).mul(0.75));
  lush = mix(lush, vec3(0.300, 0.245, 0.135), smoothstep(6.4, 7.6, lv));
  lush = mix(lush, vec3(0.065, 0.200, 0.048), smoothstep(0.60, 0.36, texture(p.noise, P.xz.mul(0.062).add(vec2(0.4, 0.8))).x).mul(0.55)); // clover in the hollows
  const turf = mix(ga.mul(vec3(0.62, 0.80, 0.34)), lush.mul(gl.mul(1.25).add(0.42)), 0.72);
  // the banks: rock where it is steep, earth over and between, turf hanging over the lip
  const side = vec2(P.x.add(P.z).mul(0.7071), P.y);
  const wall = mix(texture(p.rockc, vec2(P.x, P.y).mul(0.52)).rgb, texture(p.rockc, vec2(P.z, P.y).mul(0.52)).rgb, smoothstep(0.35, 0.65, abs(normalWorld.x).div(abs(normalWorld.x).add(abs(normalWorld.z)).add(0.001))));
  const earth = texture(p.soilc, side.mul(0.7)).rgb;
  const fr = L.sub(0.02).fract().add(nB.sub(0.5).mul(0.26)).add(nC.sub(0.5).mul(0.28)).toVar();
  let rock = mix(wall.mul(vec3(1.45, 1.30, 1.10)), earth.mul(vec3(1.45, 1.18, 0.88)), smoothstep(0.42, 0.66, fr));
  rock = rock.mul(mix(float(0.62), float(1.06), smoothstep(0.0, 0.40, fr)));
  // here and there the bank has slumped, and the turf has grown down over it
  const slump = smoothstep(0.54, 0.70, texture(p.noise, P.xz.mul(0.085).add(vec2(0.13, 0.57))).x).mul(0.72).toVar();
  const bank = float(1).sub(smoothstep(0.80, 0.90, up.add(nC.sub(0.5).mul(0.06)))).toVar();
  const hang = smoothstep(float(0.66).sub(slump), float(0.84).sub(slump), fr);
  const bare = bank.mul(float(1).sub(hang)).toVar();
  let col = mix(turf, rock, bare);
  // each step is plain at a glance, grown over or not: the face in shade, the lip of it in the light
  const lip = smoothstep(0.70, 0.86, L.sub(0.02).fract().add(nC.sub(0.5).mul(0.10))).toVar();
  col = col.mul(mix(float(1), mix(float(0.66), float(1.0), lip), bank));
  col = col.add(vec3(0.16, 0.17, 0.055).mul(bank.mul(lip)));
  // the shore
  const sand = texture(p.sandc, P.xz.mul(0.40)).rgb.mul(vec3(1.18, 1.06, 0.86));
  const shore = smoothstep(1.02, 0.70, L.add(nB.sub(0.5).mul(0.7))).toVar();
  col = mix(col, sand.mul(mix(float(0.55), float(1.0), smoothstep(0.42, 0.70, L))), shore); // (wet by the water)
  col = mix(col, vec3(0.80, 0.83, 0.88), smoothstep(8.6, 9.6, L.add(nB.sub(0.5))).mul(smoothstep(0.6, 0.85, up)));
  // what is grown
  const lay = texture(p.lay, P.xz.mul(0.0078125)).toVar();
  const open = float(1).sub(bank);
  const rag = nC.sub(0.5).mul(0.45).add(nB.sub(0.5).mul(0.35)).toVar();
  const soil = texture(p.soilc, P.xz.mul(0.62)).rgb.toVar();
  const hayk = smoothstep(0.26, 0.50, lay.w.add(rag.mul(0.6))).mul(open);
  const bales = sin(P.x.mul(0.5).add(P.z.mul(3.1)).add(nB.mul(2.2))).mul(0.5).add(0.5);
  col = mix(col, mix(vec3(0.420, 0.370, 0.100), vec3(0.560, 0.480, 0.180), bales.mul(0.6).add(nC.mul(0.4))).mul(gl.mul(0.7).add(0.65)), hayk.mul(0.82));
  const tillk = smoothstep(0.20, 0.42, lay.z.add(rag.mul(0.6))).mul(open);
  // (the furrows run one way here, another there)
  const way = smoothstep(0.47, 0.53, texture(p.noise, P.xz.mul(0.017).add(vec2(0.7, 0.2))).x).toVar();
  const rows = sin(mix(P.x.mul(2.2).sub(P.z.mul(9.0)), P.x.mul(8.6).add(P.z.mul(3.4)), way).add(nB.mul(1.6))).mul(0.5).add(0.5);
  const leaf = smoothstep(0.55, 0.85, rows.add(nC.sub(0.5).mul(0.9))).mul(smoothstep(0.55, 0.85, lay.z)); // the riper ones are in leaf
  let till = soil.mul(mix(float(0.62), float(1.15), rows)).mul(vec3(0.92, 0.84, 0.74));
  till = mix(till, mix(vec3(0.080, 0.160, 0.028), vec3(0.150, 0.240, 0.050), nC), leaf.mul(0.9));
  col = mix(col, till, tillk.mul(0.92));
  const wheatk = smoothstep(0.16, 0.36, lay.y.add(rag.mul(0.5))).mul(open);
  const ripe = smoothstep(0.45, 0.95, lay.y);
  const ear = texture(p.noise, vec2(P.x.add(P.z).mul(0.7), P.x.sub(P.z).mul(3.4))).x;
  const drill = sin(mix(P.x.sub(P.z.mul(0.72)), P.x.mul(0.3).add(P.z.mul(1.1)), way).mul(11.0).add(nB.mul(2.4))).mul(0.5).add(0.5);
  const wheat = mix(vec3(0.180, 0.300, 0.045), vec3(0.720, 0.490, 0.110), ripe).mul(ear.mul(0.75).add(nC.mul(0.35)).add(0.42)).mul(drill.mul(0.34).add(0.76));
  col = mix(col, wheat, wheatk.mul(0.95));
  // paths, yards and trodden corners
  const worn = smoothstep(0.30, 0.60, lay.x.add(rag.mul(0.8))).mul(smoothstep(0.6, 0.9, L)).toVar();
  col = mix(col, soil.mul(vec3(1.75, 1.45, 1.10)), worn.mul(0.86));
  // under the sea
  const web = texture(p.noise, P.xz.mul(0.31).add(vec2(t.mul(0.021), t.mul(0.013)))).x.sub(texture(p.noise, P.xz.mul(0.27).sub(vec2(t.mul(0.017), t.mul(-0.019)))).x);
  const under = smoothstep(0.50, 0.25, L);
  col = col.add(vec3(0.30, 0.30, 0.22).mul(smoothstep(0.10, 0.0, abs(web))).mul(under).mul(smoothstep(-2.6, 0.2, L)).mul(0.5));
  col = mix(col, vec3(0.055, 0.105, 0.105), smoothstep(0.4, -2.6, L).mul(0.8));
  // the light the ground sees of the sky, and clouds' shadows drifting
  col = col.mul(clamp(gs.y, 0.60, 1.18));
  const cloud = texture(p.noise, P.xz.mul(0.0085).add(vec2(t.mul(0.0016), t.mul(0.0010)))).x;
  col = col.mul(mix(float(1.0), float(0.86), smoothstep(0.50, 0.70, cloud)));
  // the reach
  const rt = texture(p.reach, P.xz.mul(0.00390625).add(0.5)).toVar();
  const far = smoothstep(0.52, 0.44, rt.x).mul(p.unit.z).mul(p.unit.y);
  col = mix(col, vec3(luma(col)).mul(vec3(0.62, 0.70, 0.82)), far.mul(0.35));
  const ashore = smoothstep(0.45, 0.65, L).mul(smoothstep(-0.10, 0.10, sin(P.x.mul(3.3)).mul(sin(P.z.mul(3.3)))));
  const line = float(1).sub(smoothstep(0.0, 0.011, abs(rt.x.sub(0.502)))).mul(p.unit.y).mul(0.8);
  // the grain of it: turf's blades and the rock's faces, from the photographs' normals
  const gn = texture(p.grassn, P.xz.mul(0.43)).xy.mul(2).sub(1);
  const rn = texture(p.rockn, side.mul(0.52)).xy.mul(2).sub(1);
  const flatN = vec3(gn.x, float(0), gn.y).mul(mix(float(0.55), float(0.25), max(worn, shore)));
  const sideN = vec3(rn.x.mul(0.7), rn.y, rn.x.mul(-0.7)).mul(0.9);
  const nW = normalize(normalWorld.add(mix(flatN, sideN, bare)));
  return {
    color: vec4(col.mul(base.color.rgb), 1),
    normal: normalize(cameraViewMatrix.mul(vec4(nW, 0)).xyz),
    emissive: base.emissive.add(vec3(0.22, 0.62, 1.30).mul(line.mul(ashore))),
    roughness: base.roughness.mul(1.01),
  };
}
