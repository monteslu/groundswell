// Groundswell: the water. A standard material made transparent: clear and green over the shallows, deep blue further
// out, its ripples drifting with the flow, swells rolling in and breaking along the shore, foam where it runs fast,
// the sky's light in it by fresnel, and the line of the god's reach across it.
//   wd (per vertex)  x depth (m), y and z the flow (tiles a tick), w the depth smoothed over a wide round (m). A tide's
//                    wave (fx.c) has x 50 (clear) to 60 (broken white) and w its thickness there (m), and its own normal
//   shallow, deep    the tints (shallow's alpha: how clear it is)
//   sun              xyz toward the sun (unit), w the time in seconds
//   sea              two fields of soft noise (red, green) whose lattices are turned every way (view.c), read at two scales
//                    and slants of no common measure: no grid and no repeat to it
//   air              the sky's light in it (rgb), and the mist on it (w)
//   reach, unit: as the land's (gsland.mjs), but unit's w: how far a tide is in, 0..1
export const name = 'gswater';
export const params = {
  shallow: 'color', deep: 'color', sun: 'vec4',
  sea: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  ripples: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  reach: { texture: true, wrap: 'clamp', filter: 'linear' },
  unit: 'vec4',
  air: 'vec4',
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { attribute, smoothstep, mix, vec2, vec3, vec4, float, normalize, dot, max, pow, reflect, positionView, positionWorld,
    cameraWorldMatrix, cameraViewMatrix, texture, clamp, fract, abs, sin, normalView } = TSL;
  const wd = attribute('wd', 'vec4');
  const wave = smoothstep(8.0, 46.0, wd.x).toVar(); // (the tide's wave, not the sea's sheet)
  const depth = wd.x.min(2.4).toVar(); // (the world's bed lies shallower than the open sea's: from here down they look alike)
  const t = p.sun.w;
  const xz = positionWorld.xz;
  // what it all wanders by: soft noise at two scales, slanted apart, the one bending the other
  const turned = (ang, k) => vec2(xz.x.mul(Math.cos(ang) * k).sub(xz.y.mul(Math.sin(ang) * k)), xz.x.mul(Math.sin(ang) * k).add(xz.y.mul(Math.cos(ang) * k)));
  const nA = texture(p.sea, turned(0.6155, 0.0117).add(vec2(t.mul(0.0011), t.mul(-0.0007)))).xy.toVar();
  const nB = texture(p.sea, turned(2.2137, 0.0233).add(nA.mul(0.11)).add(vec2(t.mul(-0.0016), t.mul(0.0021)))).xy.toVar();
  const bend = vec2(nB.x.add(nA.y), nB.y.add(nA.x)).sub(1).toVar();
  // ripples: two layers drifting across each other. Running water carries its own ripples along in two overlapping
  // phases (each slides a short way, then restarts while the other shows), so the pattern never stretches
  const flow = vec2(wd.y, wd.z);
  const ph1 = fract(t.mul(0.6)), ph2 = fract(t.mul(0.6).add(0.5));
  const wph = abs(ph1.mul(2).sub(1));
  const drift = vec2(t.mul(0.014), t.mul(0.009));
  const fine = texture(p.ripples, turned(0.93, 0.283).sub(drift.mul(1.4)).add(bend.mul(0.55))).xy.toVar(); // (the finer layer only drifts)
  const rip = (shift) => {
    const uv1 = turned(2.67, 0.119).add(drift).add(bend.mul(0.40)).sub(shift.mul(0.13));
    return texture(p.ripples, uv1).xy.add(fine).mul(2).sub(2);
  };
  const reachF = float(6.0);
  const gust = smoothstep(0.30, 0.70, nB.x.mul(0.6).add(nA.y.mul(0.4))).toVar(); // (rough under a gust, slick between)
  const r = mix(rip(flow.mul(ph1.mul(reachF))), rip(flow.mul(ph2.mul(reachF))), wph).mul(gust.mul(0.7).add(0.65)).toVar();
  const fast = smoothstep(0.05, 0.20, flow.length());
  // the sea's own waves: trains that all run more or less down the wind, no two of a length or quite of a way, their
  // fronts bent, each coming in sets of its own
  let heave = float(0), sl = vec2(0, 0);
  const TRAINS = [[0.31, 9.7, 0.34], [1.27, 6.1, 0.27], [0.78, 4.03, 0.22], [1.69, 2.83, 0.13], [0.07, 2.11, 0.10], [1.02, 1.47, 0.06]]; // way, length (m), height
  const SETS = [nA.x, nB.y, nB.x, nA.y, nA.x, nB.x];
  TRAINS.forEach(([ang, len, amp], i) => {
    const k = (2 * Math.PI) / len, kx = Math.cos(ang) * k, kz = Math.sin(ang) * k;
    const ph = xz.x.mul(kx).add(xz.y.mul(kz)).add(t.mul(0.42 * Math.sqrt(9.8 * k))).add(bend.x.mul(i & 1 ? 9 : -7)).add(bend.y.mul(i & 2 ? 6 : -8)).toVar();
    const h = SETS[i].sub(0.22).mul(2.0).max(0).mul(amp).toVar();
    heave = heave.add(sin(ph).mul(h));
    sl = sl.add(vec2(kx, kz).mul(sin(ph.add(Math.PI / 2)).mul(h)));
  });
  heave = heave.toVar();
  const slope = r.mul(mix(float(0.17), float(0.30), fast)).add(sl.mul(0.055));
  const nW = normalize(vec3(slope.x, float(1), slope.y));
  // (the wave stands up out of the sheet: it is lit by its own face, the ripples running over it)
  const nWave = normalize(normalView.add(cameraViewMatrix.mul(vec4(slope.x.mul(1.6), 0, slope.y.mul(1.6), 0)).xyz));
  const n = normalize(mix(cameraViewMatrix.mul(vec4(nW, 0)).xyz, nWave, wave)).toVar();
  // the tint by depth: the bed's broad lie, with a wander to it (its tiles and steps never show)
  const lie = wd.w.min(2.4).add(nB.x.add(nA.y).sub(1).mul(1.1).mul(smoothstep(0.15, 0.9, wd.w))).max(0).toVar();
  const k = float(1).sub(pow(float(2.718), lie.mul(-0.95)));
  // its colour drifts, broad and slow; each swell a little darker in its trough and clearer along its back
  const drifts = nA.x.mul(0.65).add(nB.y.mul(0.35)).toVar();
  // (a tide's water is the sea's, silted with the land it runs over: deep or shallow, it is brown, never the open sea's blue)
  const deeper = mix(p.deep.rgb, p.shallow.rgb.mul(0.62), p.unit.w.mul(p.shallow.a.oneMinus()).mul(0.75)).mul(mix(vec3(0.58, 0.68, 0.80), vec3(1.16, 1.20, 1.12), smoothstep(0.25, 0.75, drifts)));
  const swell = heave.mul(0.55).add(1);
  const tint = mix(p.shallow.rgb, deeper, k).mul(r.x.add(r.y).mul(0.22).add(1)).mul(mix(float(1), swell, k.mul(0.8).add(0.1)));
  // the sky mirrored, by fresnel
  const V = normalize(positionView.negate());
  const ndv = clamp(dot(n, V), 0, 1);
  const fres = float(0.03).add(pow(float(1).sub(ndv), 4).mul(0.40));
  const R = normalize(cameraWorldMatrix.mul(vec4(reflect(V.negate(), n), 0)).xyz);
  const g = max(dot(R, p.sun.xyz), 0);
  const sky = mix(vec3(0.40, 0.52, 0.60), vec3(0.14, 0.28, 0.44), smoothstep(0.0, 0.8, R.y)).mul(p.air.rgb);
  const road = smoothstep(0.47, 0.66, nA.y).mul(smoothstep(0.30, 0.60, drifts)).toVar(); // (where the sun lies on it: in patches)
  const ridge = smoothstep(0.10, 0.42, heave).mul(road.mul(0.85).add(0.15)).toVar(); // (along the backs of the waves there)
  const glint = vec3(1.0, 0.88, 0.66).mul(p.air.rgb).mul(pow(g, 48).mul(0.35).add(pow(g, 260).mul(1.3)).mul(ridge));
  // the swell rolling in: crests that run up toward the shore, a line of foam on each, and the wash at the edge
  // (its lace wanders by the same soft noise as all the rest: no tile of it shows, however broad the foam)
  const fn = texture(p.sea, turned(1.13, 0.315).sub(flow.mul(ph1.mul(reachF).mul(0.3))).add(bend.mul(0.85)).add(vec2(t.mul(0.02), t.mul(0.015)))).x.mul(0.66).add(nB.y.mul(0.34)).toVar();
  const fm = texture(p.sea, xz.mul(0.07)).x;
  const roll = sin(depth.mul(11.0).add(t.mul(1.15)).add(fm.mul(8.0)));
  const near = smoothstep(0.62, 0.12, depth);
  const lace = smoothstep(0.40, 0.62, fn.add(fine.x.sub(0.5).mul(0.55))).toVar(); // (foam's own holes)
  const crest = smoothstep(0.55, 1.0, roll).mul(near).mul(lace).mul(smoothstep(0.06, 0.42, wd.w));
  const run_ = depth.add(sin(t.mul(0.9).add(fm.mul(12.0))).mul(0.045)).add(fn.sub(0.5).mul(0.16)).toVar();
  // (the surf is the sea's: a pool or a film of water over flat low ground, with no sea under it to roll in, lies still
  // and dark with the sky in it. Its edge is wet ground, never a white lace that reads as frost)
  const open = smoothstep(0.06, 0.42, wd.w).max(fast).toVar();
  const wash = float(1).sub(smoothstep(0.0, 0.09, run_)).add(float(1).sub(smoothstep(0.05, 0.26, run_)).mul(lace).mul(0.75)).min(1).mul(open.mul(0.85).add(0.15));
  // (a tide over the land is a sheet of brown water running in, not a field of foam: over its shallows the crests, the
  // wash and the white of its running fall nearly away, leaving a thin ragged hem where it runs out over the ground. The
  // wave at its front (fx.c, deeper than any of that) keeps its white. Nothing to read as snow, nothing that tiles)
  const flood = p.unit.w.mul(smoothstep(0.75, 0.45, depth)).toVar();
  const running = p.unit.w.mul(float(1).sub(smoothstep(40.0, 45.0, wd.x))).toVar(); // (the sea running in under a tide, not its wave: fx.c marks the wave)
  const hemFoam = float(1).sub(smoothstep(0.0, 0.05, run_)).mul(lace).mul(flood).mul(0.55);
  const foam = clamp(crest.mul(0.38).add(wash.mul(fn.mul(0.5).add(0.45))).mul(flood.mul(-0.9).add(1)).add(fast.mul(smoothstep(0.38, 0.62, fn)).mul(0.8).mul(running.mul(-0.92).add(1))).add(hemFoam), 0, 1).mul(smoothstep(0.0, 0.01, depth)).toVar();
  // the sun's sparkle: specks that come and go
  const spark = texture(p.ripples, vec2(xz.x.add(xz.y).mul(0.28), xz.x.sub(xz.y).mul(0.95)).add(vec2(t.mul(0.031), t.mul(0.017)))).x.add(fine.y).add(texture(p.ripples, turned(1.31, 1.9).add(vec2(t.mul(-0.05), t.mul(0.04)))).x.sub(0.5).mul(1.1));
  // (in a broad swathe down the water where the sun lies on it, and in patches; nowhere else)
  const glitter = smoothstep(1.16, 1.62, spark.add(heave.mul(0.10))).mul(smoothstep(0.15, 0.8, depth)).mul(ridge);
  // the wave: a body of water. Thin at its lip and curl, where the light comes through it green (or brown with silt);
  // darker where it is thick; white only where it breaks, and that broken into lace
  const thick = smoothstep(0.25, 1.25, wd.w).toVar();
  const white = clamp(wd.x.sub(50).div(10), 0, 1).toVar();
  const through = p.shallow.rgb.mul(vec3(0.80, 1.05, 0.92)).add(vec3(0.006, 0.020, 0.014)).mul(p.air.rgb.min(1.2)).toVar();
  const body = mix(through, mix(p.shallow.rgb.mul(0.45), deeper, 0.6).mul(0.85), thick).mul(r.x.add(r.y).mul(0.22).add(1));
  const lw = smoothstep(0.34, 0.66, fn.add(fine.x.sub(0.5).mul(0.7)).add(fine.y.sub(0.5).mul(0.35))).toVar();
  const breaks = smoothstep(0.42, 0.95, white.mul(0.72).add(lw.mul(0.50)).sub(0.22)).mul(white).add(smoothstep(0.66, 0.86, fn).mul(white.oneMinus()).mul(0.18)).min(1).mul(wave).toVar();
  const surf = mix(foam, breaks, wave).toVar();
  let col = mix(mix(tint, body, wave).add(sky.mul(fres).mul(wave.mul(-0.45).add(1))), mix(vec3(0.88, 0.94, 0.97), vec3(0.72, 0.68, 0.58), flood).mul(p.air.rgb.min(1).mul(0.6).add(0.4)), surf);
  col = mix(col, vec3(0.33, 0.37, 0.34), smoothstep(0.35, 0.65, nA.x.mul(0.5).add(nB.y.mul(0.5))).mul(p.air.w).mul(0.22));
  const rt = texture(p.reach, xz.mul(0.00390625).add(0.5)).toVar();
  const far = smoothstep(0.52, 0.44, rt.x).mul(p.unit.z).mul(p.unit.y);
  col = mix(col, col.mul(0.75).add(vec3(0.012, 0.016, 0.026)), far.mul(0.5));
  const line = float(1).sub(smoothstep(0.0, 0.011, abs(rt.x.sub(0.502)))).mul(p.unit.y).mul(smoothstep(-0.10, 0.10, sin(xz.x.mul(3.3)).mul(sin(xz.y.mul(3.3))))).mul(0.8);
  // (a tide's edge, as it runs over the land: a ragged hem of foam, no line)
  const hem = mix(float(1), smoothstep(0.0, 0.13, depth.add(fn.mul(0.6).add(fine.x.mul(0.4)).sub(0.5).mul(0.42)).sub(0.04)), p.unit.w);
  const sheet = clamp(mix(smoothstep(0.0, 1.2, lie).mul(0.46).add(0.28), float(0.94), k).add(foam.mul(0.4)).add(line).max(p.shallow.a.oneMinus().mul(smoothstep(0.0, 0.35, depth)).mul(0.90)), 0, 0.97);
  const waveA = mix(float(0.50), float(0.86), thick).add(breaks.mul(0.45)).add(fres.mul(0.5)).min(0.96);
  const alpha = mix(sheet, waveA, wave).mul(smoothstep(0.0, 0.02, depth)).mul(hem);
  return {
    color: vec4(col.mul(base.color.rgb), 1),
    opacity: alpha.mul(base.opacity),
    normal: n,
    emissive: base.emissive.add(sky.mul(fres).mul(0.15)).add(glint.mul(wave.oneMinus())).add(vec3(1.0, 0.95, 0.85).mul(p.air.rgb).mul(glitter.mul(0.9))).add(tint.mul(0.06)).add(surf.mul(0.10)).add(vec3(0.16, 0.50, 1.10).mul(line))
      .add(through.mul(thick.oneMinus()).mul(breaks.oneMinus()).mul(wave).mul(0.30)), // (the light through the thin of the wave)
    roughness: mix(base.roughness, float(0.7), surf),
  };
}
