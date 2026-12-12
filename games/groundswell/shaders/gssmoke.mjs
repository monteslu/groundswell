// Groundswell: smoke, steam, ash, dust and flame: one sheet of billboards, its colours laid on premultiplied so that
// flame adds its light and smoke hides what is behind it, all in one draw.
//   fx (per instance)  x how far through its life a billow is (0..15: frames of the sheet), y how much it hides,
//                      z 0 smoke, 1 flame, 2 spray, w how much fire lights it from beneath (a flame: another of its kind; over 2 an ember)
//   tint (per instance)  its own colour
//   smoke   the sheet (assets-src/smoke.mjs): red the sun on it, green the sky, blue its thickness, alpha its cover
//   noise   a tiling noise; time seconds
export const name = 'gssmoke';
export const params = {
  smoke: { texture: true, wrap: 'clamp', filter: 'linear', mipmaps: true },
  noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  time: 'float',
};

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { attribute, uv, texture, floor, fract, mod, mix, vec2, vec3, vec4, clamp, smoothstep, float, abs, pow } = TSL;
  const fx = attribute('fx', 'vec4'), tint = attribute('tint', 'vec3');
  const q = uv();
  const k = clamp(fx.x, 0, 14.99).toVar();
  const at = (n) => texture(p.smoke, vec2(mod(n, 4).add(clamp(q.x, 0.01, 0.99)).mul(0.25), floor(n.mul(0.25)).oneMinus().add(2).add(clamp(q.y, 0.01, 0.99)).mul(0.25)));
  const k0 = floor(k.add(0.0001));
  const s = mix(at(k0), at(k0.add(1)), fract(k)).toVar();
  // (as it thins, the light goes right through it: no dark creases)
  const thin = k.mul(0.0667).mul(0.8).max(smoothstep(0.50, 0.30, tint.x).mul(0.88));
  const lx = mix(s.x, float(0.74), thin), ly = mix(s.y, float(0.8), thin);
  const sun = vec3(1.0, 0.86, 0.66).mul(lx.mul(lx).mul(0.95).add(0.42)), sky = vec3(0.46, 0.54, 0.66).mul(ly.mul(0.42));
  const under = vec3(2.6, 0.62, 0.09).mul(fx.w).mul(s.y.oneMinus().mul(0.9).add(0.18)).mul(smoothstep(0.75, 0.10, q.y));
  const a = s.w.mul(fx.y).toVar();
  const smoke = base.color.rgb.mul(tint).mul(sun.add(sky)).add(under).mul(a);
  // a flame: a tongue cut out of noise that climbs it
  const t = p.time;
  const x = q.x.mul(2).sub(1), y = q.y;
  const n = texture(p.noise, vec2(q.x.mul(0.30).add(fx.w.mul(7.3)), y.mul(0.24).sub(t.mul(0.62)).add(fx.w.mul(3.1)))).x;
  const m = texture(p.noise, vec2(q.x.mul(0.75).sub(fx.w.mul(5.1)), y.mul(0.55).sub(t.mul(1.10)))).x;
  const body = float(1).sub(abs(x.add(n.sub(0.5).mul(y).mul(0.9))).mul(mix(float(1.35), float(2.6), y))).mul(smoothstep(0.0, 0.16, y)).mul(smoothstep(1.0, 0.45, y));
  const heat = clamp(body.mul(1.25).add(n.mul(0.9).add(m.mul(0.55)).sub(0.95).mul(1.15)), 0, 1).mul(smoothstep(0.02, 0.24, y)).mul(smoothstep(1.0, 0.62, y)).mul(smoothstep(1.0, 0.55, abs(x))).toVar(); // (nothing at its frame's edges)
  const flame = mix(mix(vec3(0.50, 0.028, 0.002), vec3(1.35, 0.27, 0.012), smoothstep(0.08, 0.5, heat)), vec3(2.7, 1.35, 0.22), smoothstep(0.45, 1.0, heat)).mul(smoothstep(0.02, 0.35, heat)).mul(fx.y).mul(tint);
  // an ember: a bead of light
  const bead = smoothstep(0.5, 0.0, q.sub(0.5).length()).toVar();
  const isBead = fx.w.greaterThan(2);
  const lit = isBead.select(vec4(mix(vec3(1.6, 0.30, 0.03), vec3(3.4, 1.7, 0.5), bead).mul(bead.mul(bead)).mul(fx.y), bead.mul(0.3)), vec4(flame, smoothstep(0.02, 0.4, heat).mul(fx.y.min(1)).mul(0.82)));
  // spray: drops, more at its heart and fewer as they come down, in a thin mist: no edge to it and no body
  const c2 = q.sub(0.5), rad = c2.length().mul(2).toVar();
  const fade = smoothstep(1.0, 0.15, rad).toVar();
  const d1 = texture(p.noise, q.mul(3.1).add(vec2(fx.w.mul(17.3), fx.w.mul(5.7)))).x, d2 = texture(p.noise, q.mul(6.1).add(vec2(fx.w.mul(3.1), fx.w.mul(11.9)))).x;
  const soft = texture(p.noise, q.mul(0.45).add(vec2(fx.w.mul(9.1), fx.w.mul(2.3)))).x;
  // (fine drops, few, soft at the edge, and lit as the smoke is: sun on one side, sky in the other; never a white grit)
  const drops = smoothstep(0.64, 0.76, d1.mul(0.55).add(d2.mul(0.45)).add(fade.mul(0.10)).sub(k.mul(0.006))).mul(smoothstep(0.0, 0.5, fade)).toVar();
  const wet = clamp(drops.mul(0.30).add(fade.mul(fade).mul(soft).mul(0.42)), 0, 1).mul(fx.y).toVar();
  const lightK = vec3(1.0, 0.92, 0.80).mul(s.x.mul(0.35).add(0.62)).add(vec3(0.10, 0.13, 0.16).mul(s.y));
  const spray = vec4(base.color.rgb.mul(tint).mul(lightK).mul(wet), wet);
  return { output: fx.z.greaterThan(1.5).select(spray, mix(vec4(smoke, a), lit, fx.z.min(1))) };
}
