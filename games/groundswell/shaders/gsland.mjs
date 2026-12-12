// Groundswell: the land, from photographs (assets/tex, CC0): meadow on the terraces, earth and rock where the ground
// breaks into a bank, sand by the sea, and round the homes wheat at its different growths, ploughed strips and rows of
// vegetables, hay meadow, paths worn from door to door. From world position and normal (no uv layout).
//   gs (per vertex)  z the smooth field of levels the terraces are cut from (view.c), x and w the way it climbs (levels a
//                    metre, along x and along z), y how open to the sky (less four times how deep in a tear it is, levels)
//   noise            a tiling noise (red); reach: the world seen from above, red the player's reach
//   lay              a window on the world, 128 tiles wide and wrapping: red paths, green wheat (how ripe), blue tilled
//                    ground, alpha hay
//   unit             x a level's height (m), y how bright the reach's line is (0..1), z how much the reach shows, w seconds
//   turf             a world's own ground (look.c): its colour, and how much of that there is; cover: x snow, y dry, z mist,
//                    w meadow (the grass runs down to the water: no beach of sand on low ground above the sea)
//   grassc, grassn ... the photographs: colour (sRGB) and normals
export const name = 'gsland';
const photo = (srgb) => ({ texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true, ...(srgb ? { srgb: true } : {}) });
export const params = {
  noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  reach: { texture: true, wrap: 'clamp', filter: 'linear' },
  lay: { texture: true, wrap: 'repeat', filter: 'linear' },
  unit: 'vec4', turf: 'vec4', cover: 'vec4',
  grassc: photo(true), grassn: photo(false), rockc: photo(true), rockn: photo(false), soilc: photo(true), sandc: photo(true),
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { positionWorld, normalWorld, attribute, texture, mix, smoothstep, vec2, vec3, vec4, float, sin, clamp, abs, max, min, length, step, normalize, cameraViewMatrix, dot } = TSL;
  const P = positionWorld;
  const gs = attribute('gs', 'vec4');
  // where on a step this is: the share of the way from one level to the next (a bank's foot at 0.32, its lip at 0.66), the
  // way the bank faces, and how steep it is here, worked out to the pixel
  const climb = vec2(gs.x, gs.w).toVar();
  const rate = max(length(climb), 0.001).toVar();
  const face = climb.div(rate).negate().toVar();
  const way_ = gs.z.fract().toVar();
  const u = clamp(way_.sub(0.32).div(0.34), 0, 1).toVar();
  const tilt = u.mul(float(1).sub(u)).mul(17.6).mul(rate).mul(p.unit.x).toVar();
  const nG = normalize(vec3(face.x.mul(tilt), 1, face.y.mul(tilt))).toVar();
  const up = nG.y;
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
  lush = mix(lush, vec3(0.065, 0.200, 0.048), smoothstep(0.60, 0.36, nB.mul(0.55).add(nA.mul(0.45))).mul(0.55)); // clover in the hollows
  const green = mix(ga.mul(vec3(0.62, 0.80, 0.34)), lush.mul(gl.mul(1.25).add(0.42)), 0.72);
  // (another world's: its own colour, in the same lights and darks, patchy as the green is)
  const own = p.turf.rgb.mul(gl.mul(1.25).add(0.42)).mul(smoothstep(0.30, 0.75, nA).mul(0.45).add(0.78)).mul(mix(vec3(1.10, 0.96, 0.90), vec3(0.94, 1.04, 1.06), smoothstep(0.35, 0.65, nB)));
  const turf = mix(green, own, p.turf.w);
  // the banks: earth and stone laid bare, the dark topsoil under the turf's lip, and the turf hanging ragged over it. The
  // photograph goes on from the side the bank faces
  const sx = smoothstep(0.35, 0.65, face.x.mul(face.x)).toVar();
  const uvX = vec2(P.z, P.y).mul(0.62), uvZ = vec2(P.x.add(0.37), P.y).mul(0.62);
  const wall = mix(texture(p.rockc, uvZ).rgb, texture(p.rockc, uvX).rgb, sx).toVar();
  const along = mix(P.x, P.z, step(0.5, sx)).toVar();
  const strand = texture(p.noise, vec2(along.mul(4.3), P.y.mul(0.9))).x.toVar();
  const soil = texture(p.soilc, P.xz.mul(0.62)).rgb.toVar();
  const h = u.toVar(); // up the face, 0 to 1
  const lipAt = float(0.86).sub(strand.sub(0.35).mul(0.36)).sub(smoothstep(0.50, 0.75, nB).mul(0.30)).toVar();
  const footAt = float(0.14).add(nC.sub(0.5).mul(0.26)).add(smoothstep(0.50, 0.25, nB).mul(0.18)).toVar();
  const steep = smoothstep(0.35, 0.75, rate).mul(smoothstep(0.30, 0.55, L)).toVar(); // (none of it under the sea)
  const deep = gs.z.add(nB.sub(0.5).mul(0.6)).toVar(); // (the sea's bed shows as one soft slope, not its steps)
  const bare = smoothstep(footAt.sub(0.05), footAt.add(0.07), h).mul(float(1).sub(smoothstep(lipAt.sub(0.025), lipAt.add(0.045), h))).mul(steep).toVar();
  const bank = smoothstep(0.02, 0.2, h).mul(float(1).sub(smoothstep(0.80, 0.98, h))).mul(steep).toVar();
  const wl = luma(wall).toVar();
  const stony = smoothstep(0.10, 0.22, wl.add(nB.sub(0.5).mul(0.30))).toVar();
  const clay = mix(vec3(0.150, 0.082, 0.040), vec3(0.265, 0.160, 0.085), smoothstep(0.1, 0.35, wl).mul(0.7).add(nC.mul(0.4)));
  let rock = mix(clay, wall.mul(vec3(1.85, 1.70, 1.45)), stony);
  rock = mix(rock, vec3(0.070, 0.044, 0.026).mul(strand.mul(1.1).add(0.6)), smoothstep(0.24, 0.0, lipAt.sub(h)).mul(0.62)); // (topsoil, in the lip's shade)
  rock = rock.mul(mix(float(0.50), float(1.0), smoothstep(-0.05, 0.40, h)));
  rock = mix(soil.mul(vec3(0.62, 0.60, 0.52)), rock, smoothstep(0.10, 0.34, h)); // (crumbled, where it runs out flat)
  // the turf: in shade at a bank's foot, its lip in the light (the step, at a glance)
  let sward = turf.mul(float(1).sub(smoothstep(-0.30, 0.02, way_.sub(0.32)).mul(steep).mul(0.30).mul(float(1).sub(smoothstep(0.30, 0.75, h)))));
  const lip = smoothstep(0.62, 0.90, h).mul(float(1).sub(smoothstep(0.66, 0.86, way_))).mul(steep).toVar();
  sward = sward.mul(lip.mul(0.28).add(1)).add(vec3(0.050, 0.050, 0.008).mul(lip));
  sward = sward.mul(mix(float(1), strand.mul(0.9).add(0.45), bank.mul(0.7))); // (blades, where it hangs)
  let col = mix(sward, rock, bare);
  // the shore
  const sand = texture(p.sandc, P.xz.mul(0.40)).rgb.mul(vec3(1.18, 1.06, 0.86));
  const shore = smoothstep(mix(float(1.02), float(0.62), p.cover.w), mix(float(0.70), float(0.44), p.cover.w), L.add(nB.sub(0.5).mul(0.7))).toVar();
  col = mix(col, sand.mul(mix(float(0.55), float(1.0), smoothstep(0.42, 0.70, deep))), shore.mul(float(1).sub(bare.mul(0.75)))); // (wet by the water)
  col = mix(col, vec3(0.80, 0.83, 0.88), smoothstep(8.6, 9.6, L.add(nB.sub(0.5))).mul(smoothstep(0.6, 0.85, up)).mul(p.cover.y.oneMinus())); // (no snow on a dry land's heights)
  // what is grown
  const lay = texture(p.lay, P.xz.mul(0.0078125)).toVar();
  const open = float(1).sub(bank);
  const rag = nC.sub(0.5).mul(0.45).add(nB.sub(0.5).mul(0.35)).toVar();
  const hayk = smoothstep(0.26, 0.50, lay.w.add(rag.mul(0.6))).mul(open);
  const bales = sin(P.x.mul(0.5).add(P.z.mul(3.1)).add(nB.mul(2.2))).mul(0.5).add(0.5);
  col = mix(col, mix(vec3(0.420, 0.370, 0.100), vec3(0.560, 0.480, 0.180), bales.mul(0.6).add(nC.mul(0.4))).mul(gl.mul(0.7).add(0.65)), hayk.mul(0.82));
  const tillk = smoothstep(0.20, 0.42, lay.z.add(rag.mul(0.6))).mul(open);
  // (the furrows run one way here, another there)
  const way = smoothstep(0.47, 0.53, nA).toVar();
  const rows = sin(mix(P.x.mul(2.2).sub(P.z.mul(9.0)), P.x.mul(8.6).add(P.z.mul(3.4)), way).add(nB.mul(1.6))).mul(0.5).add(0.5);
  const leaf = smoothstep(0.55, 0.85, rows.add(nC.sub(0.5).mul(0.9))).mul(smoothstep(0.55, 0.85, lay.z)); // the riper ones are in leaf
  let till = soil.mul(mix(float(0.62), float(1.15), rows)).mul(vec3(0.92, 0.84, 0.74));
  till = mix(till, mix(vec3(0.080, 0.160, 0.028), vec3(0.150, 0.240, 0.050), nC), leaf.mul(0.9));
  col = mix(col, till, tillk.mul(0.92));
  const wheatk = smoothstep(0.16, 0.36, lay.y.add(rag.mul(0.5))).mul(open);
  const ripe = smoothstep(0.45, 0.95, lay.y);
  const ear = nC;
  const drill = sin(mix(P.x.sub(P.z.mul(0.72)), P.x.mul(0.3).add(P.z.mul(1.1)), way).mul(11.0).add(nB.mul(2.4))).mul(0.5).add(0.5);
  const wheat = mix(vec3(0.180, 0.300, 0.045), vec3(0.720, 0.490, 0.110), ripe).mul(ear.mul(0.75).add(nC.mul(0.35)).add(0.42)).mul(drill.mul(0.34).add(0.76));
  col = mix(col, wheat, wheatk.mul(0.95));
  // paths, yards and trodden corners
  const worn = smoothstep(0.30, 0.60, lay.x.add(rag.mul(0.8))).mul(smoothstep(0.6, 0.9, L)).toVar();
  col = mix(col, mix(soil.mul(vec3(1.75, 1.45, 1.10)), clay.mul(1.15), bank), worn.mul(0.86));
  // dry ground: cracked and stony between the tufts
  const bareK = smoothstep(0.50, 0.70, nB.mul(0.6).add(nC.mul(0.4))).mul(p.cover.y).mul(smoothstep(0.6, 0.9, L)).toVar();
  col = mix(col, soil.mul(vec3(2.05, 1.55, 1.02)), bareK.mul(0.55).mul(float(1).sub(bank)));
  // snow: on all that lies open to the sky, thin on the paths and where the wind takes it
  const snowK = p.cover.x.mul(float(1).sub(smoothstep(0.04, 0.42, bare))).mul(smoothstep(0.40, 0.72, up.add(strand.sub(0.5).mul(0.35)))).mul(smoothstep(0.62, 0.95, L)).mul(float(1).sub(worn.mul(0.55))).mul(smoothstep(0.14, 0.42, nB.mul(0.5).add(nC.mul(0.5))).mul(0.16).add(0.84)).toVar();
  col = mix(col, vec3(0.70, 0.74, 0.82).mul(nC.mul(0.16).add(0.90)), snowK);
  // under the sea
  const web = texture(p.noise, P.xz.mul(0.31).add(vec2(t.mul(0.021), t.mul(0.013)))).x.sub(nB.mul(0.5).add(nC.mul(0.5)));
  const under = smoothstep(0.50, 0.25, L);
  col = mix(col, sand.mul(0.62), smoothstep(0.50, 0.30, L).mul(0.85));
  col = col.add(vec3(0.30, 0.30, 0.22).mul(smoothstep(0.10, 0.0, abs(web))).mul(under).mul(smoothstep(-2.6, 0.2, deep)).mul(0.5));
  col = mix(col, vec3(0.055, 0.105, 0.105), smoothstep(0.4, -2.2, deep).mul(0.85));
  // mist on the low ground, drifting
  const mistK = smoothstep(2.6, 0.5, L.sub(web.mul(1.4))).mul(smoothstep(0.28, 0.62, nA.mul(0.55).add(nB.mul(0.45)).add(web.mul(0.5)))).mul(p.cover.z).mul(smoothstep(0.2, 0.7, L)).mul(0.42);
  col = mix(col, col.mul(0.55).add(vec3(0.21, 0.23, 0.21)), mistK); // (a veil over the ground's own colour: never a white rime)
  // the light the ground sees of the sky
  col = col.mul(mix(float(1), clamp(gs.y, 0.60, 1.18), smoothstep(0.30, 0.55, L)));
  // the reach
  const rt = texture(p.reach, P.xz.mul(0.00390625).add(0.5)).toVar();
  // scorched ground and cooled lava (rt.z); a bog (rt.w): black glass of water, mud heaved up round it, scum
  const ash = smoothstep(0.22, 0.60, rt.z.add(rag.mul(0.5).mul(rt.z.mul(6).min(1)))).toVar();
  const slag = smoothstep(0.75, 0.95, rt.z).toVar();
  col = mix(col, mix(soil.mul(vec3(0.16, 0.14, 0.13)), wall.mul(vec3(0.34, 0.30, 0.28)).mul(nC.mul(1.0).add(0.35)).mul(nB.mul(0.8).add(0.6)).add(vec3(0.055, 0.050, 0.048).mul(smoothstep(0.75, 0.95, normalWorld.y))), slag), ash.mul(0.94));
  const bogk = rt.w.add(rag.mul(0.55).mul(rt.w.mul(6).min(1))).toVar();
  const bog = smoothstep(0.34, 0.56, bogk).toVar();
  // wet mud, shelving broadly down into still black pools with the sky in them: soft, slow shapes, nothing small to them
  const slow = texture(p.noise, P.xz.mul(0.052).add(vec2(0.13, 0.71))).x;
  const low = bogk.mul(0.75).add(slow.mul(0.42)).add(nB.sub(0.5).mul(0.16)).toVar();
  const pool = smoothstep(0.80, 0.90, low).mul(bog).toVar();
  const mud = soil.mul(mix(vec3(0.62, 0.46, 0.30), vec3(0.20, 0.145, 0.095), smoothstep(0.45, 0.82, low)));
  const ripple = texture(p.noise, P.xz.mul(0.21).add(vec2(t.mul(0.012), t.mul(-0.009)))).x;
  const peat = mix(vec3(0.020, 0.019, 0.014), vec3(0.105, 0.135, 0.150), smoothstep(0.30, 0.95, ripple).mul(0.8));
  col = mix(col, mix(mud, peat, pool), bog.mul(0.98));
  // down in a tear: raw earth, then dark
  const rift = smoothstep(-0.25, -1.4, gs.y).toVar();
  col = mix(col, wall.mul(vec3(0.95, 0.78, 0.60)).mul(mix(float(1.0), float(0.06), smoothstep(-0.8, -6.0, gs.y))), rift);
  const far = smoothstep(0.52, 0.44, rt.x).mul(p.unit.z).mul(p.unit.y);
  col = mix(col, vec3(luma(col)).mul(vec3(0.62, 0.70, 0.82)), far.mul(0.35));
  const ashore = smoothstep(0.45, 0.65, L).mul(smoothstep(-0.10, 0.10, sin(P.x.mul(3.3)).mul(sin(P.z.mul(3.3)))));
  const line = float(1).sub(smoothstep(0.0, 0.011, abs(rt.x.sub(0.502)))).mul(p.unit.y).mul(0.8);
  // the grain of it: turf's blades and the rock's faces, from the photographs' normals
  const gn = texture(p.grassn, P.xz.mul(0.43)).xy.mul(2).sub(1);
  const rn = texture(p.rockn, mix(uvZ, uvX, step(0.5, sx))).xy.mul(2).sub(1);
  const flatN = vec3(gn.x, float(0), gn.y).mul(mix(float(0.55), float(0.25), max(worn, shore))).mul(pool.mul(0.85).oneMinus());
  const sideN = vec3(face.y.mul(rn.x), rn.y, face.x.negate().mul(rn.x)).mul(0.95);
  const nW = normalize(mix(mix(vec3(0, 1, 0), nG, smoothstep(0.25, 0.50, L)), normalWorld, max(slag, rift)).add(mix(flatN, sideN, max(bare, max(slag, rift)))));
  return {
    color: vec4(col.mul(base.color.rgb), 1),
    normal: normalize(cameraViewMatrix.mul(vec4(nW, 0)).xyz),
    emissive: base.emissive.add(vec3(0.22, 0.62, 1.30).mul(line.mul(ashore))),
    roughness: mix(base.roughness.mul(1.01), mix(smoothstep(0.45, 0.80, low).mul(-0.28).add(0.50), float(0.05), pool), bog),
  };
}
