// Groundswell: wool and linen, and the coats of beasts: a standard material, matte, with the cloth's uneven dye, its weave,
// and its hanging folds in it, laid over the figure's own shape (so they go with it as it walks). The folds bend the
// light as well as darkening it; nothing in it shines: at a grazing look the nap of the wool takes a little of its own dye.
//   noise   a tiling noise (red)
export const name = 'gscloth';
export const params = { noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true } };

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { positionGeometry, texture, vec2, vec4, smoothstep, float, pow, dot, clamp, cross, sign, abs, normalize, dFdx, dFdy, normalView, positionView } = TSL;
  const g = positionGeometry;
  const dye = texture(p.noise, vec2(g.x.add(g.z.mul(0.7)).mul(1.3), g.y.mul(1.1))).x;
  const weave = texture(p.noise, vec2(g.x.add(g.z.mul(0.8)).mul(21), g.y.mul(17))).x;
  // the folds as a relief in the figure's own metres: those that hang, and those drawn across at a bend. Each is read at
  // a place on the noise and a step either way from it, so its slope is as smooth as it is
  const E = 0.05;
  const relief = (at, deep) => {
    const h = texture(p.noise, at).bias(2).x.toVar();
    const du = texture(p.noise, at.add(vec2(E, 0))).bias(2).x.sub(h), dv = texture(p.noise, at.add(vec2(0, E))).bias(2).x.sub(h);
    return [h, dFdx(at).mul(vec2(du, dv)), dFdy(at).mul(vec2(du, dv))].map((x, i) => (i ? x.x.add(x.y).mul(deep / E) : x));
  };
  const [fold, fx, fy] = relief(vec2(g.x.sub(g.z).mul(3.2).add(g.y.mul(0.3)), g.y.mul(0.26).add(0.3)).toVar(), 0.017);
  const [ruck, rx, ry] = relief(vec2(g.x.add(g.z).mul(2.2).add(g.y.mul(1.5)), g.y.mul(4.0).sub(g.x.mul(1.2))).toVar(), 0.006);
  const n = normalView.toVar(), sx = dFdx(positionView).toVar(), sy = dFdy(positionView).toVar();
  const r1 = cross(sy, n).toVar(), r2 = cross(n, sx), det = dot(sx, r1).toVar();
  const bent = normalize(abs(det).mul(n).sub(sign(det).mul(fx.add(rx).mul(r1).add(fy.add(ry).mul(r2)))));
  const k = dye.mul(0.22).add(0.88).mul(smoothstep(0.25, 0.65, fold).mul(0.30).add(0.74)).mul(smoothstep(0.25, 0.7, ruck).mul(0.10).add(0.92)).mul(weave.mul(0.34).add(0.83));
  const nap = pow(float(1).sub(clamp(dot(bent, normalize(positionView.negate())), 0, 1)), 2.5);
  const c = base.color.rgb.mul(k).mul(float(1.12)).toVar();
  return { color: vec4(c, 1), normal: bent, emissive: base.emissive.add(base.color.rgb.mul(0.035)).add(c.mul(nap).mul(0.30)), roughness: base.roughness };
}
