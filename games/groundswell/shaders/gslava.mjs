// Groundswell: lava. A sheet over the land, as thick as the lava lies: bright where it is hot and moving, a black crust
// that cracks over it as it cools, and at last plain rock.
//   lv (per vertex)  x how hot (0..1), y and z the way it runs, w how deep (m)
//   noise            a tiling noise (red); rockc the rock's photograph; time seconds
export const name = 'gslava';
export const params = {
  noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  rockc: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true, srgb: true },
  time: 'float',
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { attribute, positionWorld, texture, mix, vec2, vec3, vec4, fract, abs, smoothstep, clamp, float, pow, sin } = TSL;
  const lv = attribute('lv', 'vec4');
  const xz = positionWorld.xz, t = p.time;
  const f1 = fract(t.mul(0.22)), f2 = fract(t.mul(0.22).add(0.5)), w = abs(f1.mul(2).sub(1));
  const flow = vec2(lv.y, lv.z);
  const big = (f) => texture(p.noise, xz.sub(flow.mul(f)).mul(0.19)).x;
  const fine = (f) => texture(p.noise, xz.sub(flow.mul(f)).mul(vec2(0.62, 0.62)).add(0.37)).x;
  const nb = mix(big(f1), big(f2), w).toVar(), nf = mix(fine(f1), fine(f2), w).toVar();
  const h = lv.x.toVar();
  // plates of crust, with the fire in the seams between them
  const seam = float(1).sub(smoothstep(0.0, mix(float(0.030), float(0.15), h), abs(nb.sub(0.5)).min(abs(nf.sub(0.5)).mul(1.4)))).toVar();
  const open = smoothstep(0.66, 1.08, h.add(nb.sub(0.5).mul(0.85)).add(nf.sub(0.5).mul(0.3))).toVar();
  const fire = clamp(open.add(seam.mul(smoothstep(0.26, 0.55, h)).mul(0.62)), 0, 1).mul(smoothstep(0.16, 0.40, h)).toVar();
  const breath = sin(t.mul(1.1).add(nb.mul(9.0))).mul(0.10).add(0.95);
  const glow = mix(mix(vec3(0.16, 0.006, 0.0), vec3(0.95, 0.105, 0.006), smoothstep(0.05, 0.55, fire)), vec3(2.1, 0.62, 0.05), smoothstep(0.66, 1.0, fire.mul(0.72).add(nf.mul(0.42)).mul(smoothstep(0.5, 0.95, h))));
  const stone = texture(p.rockc, xz.mul(0.55)).rgb.mul(vec3(0.20, 0.175, 0.16)).mul(nf.mul(0.9).add(0.45));
  return {
    color: vec4(mix(stone, vec3(0.02, 0.008, 0.004), fire.mul(0.9)).mul(base.color.rgb), 1),
    emissive: base.emissive.add(glow.mul(fire).mul(breath)),
    roughness: base.roughness.mul(mix(float(0.96), float(0.55), fire)),
  };
}
