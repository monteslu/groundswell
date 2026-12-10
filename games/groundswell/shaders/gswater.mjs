// Groundswell: the water. A standard material made transparent: clear and green over the shallows, deep blue further
// out, its ripples drifting with the flow, swells rolling in and breaking along the shore, foam where it runs fast,
// the sky's light in it by fresnel, and the line of the god's reach across it.
//   wd (per vertex)  x depth (m), y and z the flow (tiles a tick), w its speed
//   shallow, deep    the tints
//   sun              xyz toward the sun (unit), w the time in seconds
//   noise, reach, unit: as the land's (gsland.mjs)
export const name = 'gswater';
export const params = {
  shallow: 'color', deep: 'color', sun: 'vec4',
  noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  ripples: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  reach: { texture: true, wrap: 'clamp', filter: 'linear' },
  unit: 'vec4',
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { attribute, smoothstep, mix, vec2, vec3, vec4, float, normalize, dot, max, pow, reflect, positionView, positionWorld,
    cameraWorldMatrix, cameraViewMatrix, texture, clamp, fract, abs, sin } = TSL;
  const wd = attribute('wd', 'vec4');
  const depth = wd.x;
  const t = p.sun.w;
  const xz = positionWorld.xz;
  // ripples: two layers drifting across each other. Running water carries its own ripples along in two overlapping
  // phases (each slides a short way, then restarts while the other shows), so the pattern never stretches
  const flow = vec2(wd.y, wd.z);
  const ph1 = fract(t.mul(0.6)), ph2 = fract(t.mul(0.6).add(0.5));
  const wph = abs(ph1.mul(2).sub(1));
  const drift = vec2(t.mul(0.014), t.mul(0.009));
  const rip = (shift) => {
    const uv1 = xz.mul(0.13).add(drift).sub(shift.mul(0.13));
    const uv2 = vec2(xz.x.mul(0.8).sub(xz.y.mul(0.6)), xz.x.mul(0.6).add(xz.y.mul(0.8))).mul(0.31).sub(drift.mul(1.4)).sub(shift.mul(0.31));
    return texture(p.ripples, uv1).xy.add(texture(p.ripples, uv2).xy).mul(2).sub(2);
  };
  const reachF = float(6.0);
  const r = mix(rip(flow.mul(ph1.mul(reachF))), rip(flow.mul(ph2.mul(reachF))), wph).toVar();
  const fast = smoothstep(0.05, 0.20, wd.w);
  // the swell: two long waves running in across each other, under the ripples
  const s1 = sin(xz.x.mul(0.62).add(xz.y.mul(0.95)).add(t.mul(0.9))), s2 = sin(xz.x.mul(1.35).sub(xz.y.mul(0.55)).add(t.mul(1.25)));
  const heave = s1.mul(0.6).add(s2.mul(0.4)).toVar();
  const slope = r.mul(mix(float(0.17), float(0.30), fast)).add(vec2(s1.mul(0.030).add(s2.mul(0.035)), s1.mul(0.045).sub(s2.mul(0.015))));
  const nW = normalize(vec3(slope.x, float(1), slope.y));
  const n = normalize(cameraViewMatrix.mul(vec4(nW, 0)).xyz).toVar();
  // the tint by depth
  const k = float(1).sub(pow(float(2.718), depth.mul(-0.62)));
  const tint = mix(p.shallow.rgb, p.deep.rgb, k).mul(r.x.add(r.y).mul(0.42).add(1)).mul(heave.mul(0.10).mul(k).add(1));
  // the sky mirrored, by fresnel
  const V = normalize(positionView.negate());
  const ndv = clamp(dot(n, V), 0, 1);
  const fres = float(0.03).add(pow(float(1).sub(ndv), 4).mul(0.40));
  const R = normalize(cameraWorldMatrix.mul(vec4(reflect(V.negate(), n), 0)).xyz);
  const g = max(dot(R, p.sun.xyz), 0);
  const sky = mix(vec3(0.40, 0.52, 0.60), vec3(0.14, 0.28, 0.44), smoothstep(0.0, 0.8, R.y));
  const glint = vec3(1.0, 0.88, 0.66).mul(pow(g, 48).mul(0.55).add(pow(g, 220).mul(2.0)));
  // the swell rolling in: crests that run up toward the shore, a line of foam on each, and the wash at the edge
  const fn = texture(p.noise, xz.mul(0.55).sub(flow.mul(ph1.mul(reachF).mul(0.55))).add(vec2(t.mul(0.02), t.mul(0.015)))).x.toVar();
  const fm = texture(p.noise, xz.mul(0.07)).x;
  const roll = sin(depth.mul(9.0).add(t.mul(1.15)).add(fm.mul(9.0)));
  const near = smoothstep(0.85, 0.15, depth);
  const crest = smoothstep(0.80, 0.99, roll).mul(near).mul(smoothstep(0.25, 0.6, fn));
  const wash = float(1).sub(smoothstep(0.02, 0.13, depth.add(sin(t.mul(0.9).add(fm.mul(12.0))).mul(0.035))));
  const foam = clamp(crest.mul(0.38).add(wash.mul(fn.mul(0.9).add(0.25))).add(fast.mul(smoothstep(0.35, 0.7, fn)).mul(0.8)), 0, 1).mul(smoothstep(0.0, 0.01, depth)).toVar();
  // the sun's sparkle: specks that come and go
  const spark = texture(p.ripples, vec2(xz.x.add(xz.y).mul(0.28), xz.x.sub(xz.y).mul(0.95)).add(vec2(t.mul(0.031), t.mul(0.017)))).x.add(texture(p.ripples, vec2(xz.x.add(xz.y).mul(0.24), xz.x.sub(xz.y).mul(0.82)).sub(vec2(t.mul(0.023), t.mul(-0.029)))).y);
  // (only down the sun's own road: where the mirrored way comes near the sun's, streaked along the waves)
  const road = pow(clamp(dot(normalize(cameraWorldMatrix.mul(vec4(reflect(V.negate(), normalize(cameraViewMatrix.mul(vec4(normalize(vec3(slope.x.mul(0.5), float(1), slope.y.mul(0.5))), 0)).xyz)), 0)).xyz), p.sun.xyz), 0, 1), 9);
  const glitter = smoothstep(1.02, 1.30, spark.add(heave.mul(0.06))).mul(smoothstep(0.15, 0.8, depth)).mul(smoothstep(0.25, 0.75, road));
  let col = mix(tint.add(sky.mul(fres)), vec3(0.88, 0.94, 0.97), foam);
  const rt = texture(p.reach, xz.mul(0.00390625).add(0.5)).toVar();
  const far = smoothstep(0.52, 0.44, rt.x).mul(p.unit.z).mul(p.unit.y);
  col = mix(col, col.mul(0.75).add(vec3(0.012, 0.016, 0.026)), far.mul(0.5));
  const line = float(1).sub(smoothstep(0.0, 0.011, abs(rt.x.sub(0.502)))).mul(p.unit.y).mul(smoothstep(-0.10, 0.10, sin(xz.x.mul(3.3)).mul(sin(xz.y.mul(3.3))))).mul(0.8);
  const alpha = clamp(mix(smoothstep(0.0, 0.9, depth).mul(0.40).add(0.28), float(0.94), k).add(foam.mul(0.4)).add(line), 0, 0.97).mul(smoothstep(0.0, 0.02, depth));
  return {
    color: vec4(col.mul(base.color.rgb), 1),
    opacity: alpha.mul(base.opacity),
    normal: n,
    emissive: base.emissive.add(sky.mul(fres).mul(0.15)).add(glint).add(vec3(1.0, 0.95, 0.85).mul(glitter.mul(0.9))).add(tint.mul(0.06)).add(foam.mul(0.10)).add(vec3(0.16, 0.50, 1.10).mul(line)),
    roughness: mix(base.roughness, float(0.7), foam),
  };
}
