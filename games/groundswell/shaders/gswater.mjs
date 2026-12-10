// Groundswell: the water. A standard material made transparent: tinted by depth (clear over the shallows, deep blue
// further out), its ripples drifting with the flow, foam at the shore and where it runs fast, the sky's light in it by
// fresnel.
//   wd (per vertex)  x depth (m), y and z the flow (tiles a tick), w its speed
//   shallow, deep    the tints
//   sun              xyz toward the sun (unit), w the time in seconds
export const name = 'gswater';
export const params = {
  shallow: 'color', deep: 'color', sun: 'vec4',
  noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  ripples: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { attribute, smoothstep, mix, vec2, vec3, vec4, float, normalize, dot, max, pow, reflect, positionView, positionWorld,
    cameraWorldMatrix, cameraViewMatrix, texture, clamp, fract, abs } = TSL;
  const wd = attribute('wd', 'vec4');
  const depth = wd.x;
  const t = p.sun.w;
  const xz = positionWorld.xz;
  // ripples: two layers drifting across each other. Running water carries its own ripples along in two overlapping
  // phases (each slides a short way, then restarts while the other shows), so the pattern never stretches
  const flow = vec2(wd.y, wd.z);
  const ph1 = fract(t.mul(0.6)), ph2 = fract(t.mul(0.6).add(0.5));
  const wph = abs(ph1.mul(2).sub(1));
  const drift = vec2(t.mul(0.010), t.mul(0.006));
  const rip = (shift) => {
    const uv1 = xz.mul(0.21).add(drift).sub(shift.mul(0.21));
    const uv2 = vec2(xz.x.mul(0.8).sub(xz.y.mul(0.6)), xz.x.mul(0.6).add(xz.y.mul(0.8))).mul(0.37).sub(drift.mul(1.3)).sub(shift.mul(0.37));
    return texture(p.ripples, uv1).xy.add(texture(p.ripples, uv2).xy).mul(2).sub(2);
  };
  const reach = float(6.0);
  const r = mix(rip(flow.mul(ph1.mul(reach))), rip(flow.mul(ph2.mul(reach))), wph).toVar();
  const fast = smoothstep(0.07, 0.22, wd.w);
  const slope = r.mul(mix(float(0.10), float(0.22), fast));
  const nW = normalize(vec3(slope.x, float(1), slope.y));
  const n = normalize(cameraViewMatrix.mul(vec4(nW, 0)).xyz).toVar();
  // the tint by depth
  const k = smoothstep(0.0, 1.1, depth);
  const tint = mix(p.shallow.rgb, p.deep.rgb, k);
  // the sky mirrored, by fresnel
  const V = normalize(positionView.negate());
  const ndv = clamp(dot(n, V), 0, 1);
  const fres = float(0.04).add(pow(float(1).sub(ndv), 4).mul(0.7));
  const R = normalize(cameraWorldMatrix.mul(vec4(reflect(V.negate(), n), 0)).xyz);
  const g = max(dot(R, p.sun.xyz), 0);
  const sky = mix(vec3(0.55, 0.70, 0.86), vec3(0.24, 0.45, 0.80), smoothstep(0.0, 0.8, R.y)).add(vec3(1.5, 1.3, 1.0).mul(pow(g, 90)));
  // foam: where it meets the land, and where it runs fast
  const fn = texture(p.noise, xz.mul(0.9).sub(flow.mul(ph1.mul(reach).mul(0.9))).add(vec2(t.mul(0.03), t.mul(0.02)))).x;
  const edge = float(1).sub(smoothstep(0.02, 0.16, depth));
  const foam = clamp(edge.mul(fn.mul(1.2).add(0.1)).add(fast.mul(fn).mul(0.35)), 0, 1).mul(smoothstep(0.0, 0.01, depth)).toVar();
  const col = mix(tint.mul(0.65).add(sky.mul(fres)), vec3(0.95, 0.97, 1.0), foam);
  const alpha = clamp(mix(smoothstep(0.0, 0.9, depth).mul(0.55).add(0.3), float(0.92), k).add(foam.mul(0.4)), 0, 0.96).mul(smoothstep(0.0, 0.02, depth));
  return {
    color: vec4(col.mul(base.color.rgb), 1),
    opacity: alpha.mul(base.opacity),
    normal: n,
    emissive: base.emissive.add(sky.mul(fres).mul(0.5)).add(tint.mul(0.12)).add(vec3(1, 1, 1).mul(foam.mul(0.25))),
    roughness: mix(base.roughness, float(0.6), foam),
  };
}
