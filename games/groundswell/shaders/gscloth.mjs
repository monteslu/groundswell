// Groundswell: wool and linen, and the coats of beasts: a standard material, matte, with the cloth's uneven dye and its
// hanging folds in it, laid over the figure's own shape (so they go with it as it walks).
//   noise   a tiling noise (red)
export const name = 'gscloth';
export const params = { noise: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true } };

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { positionGeometry, texture, vec2, vec3, vec4, smoothstep, float, pow, dot, clamp, normalize, normalView, positionView } = TSL;
  const g = positionGeometry;
  const dye = texture(p.noise, vec2(g.x.add(g.z.mul(0.7)).mul(1.3), g.y.mul(1.1))).x;
  const fold = texture(p.noise, vec2(g.x.sub(g.z).mul(3.1), g.y.mul(0.35).add(0.3))).x;
  const nap = texture(p.noise, vec2(g.x.add(g.z).mul(7.0), g.y.mul(8.0))).x;
  const k = dye.mul(0.45).add(0.78).mul(smoothstep(0.25, 0.62, fold).mul(0.34).add(0.74)).mul(nap.mul(0.4).add(0.80));
  // a rim of the low sun's light, so a small figure stands off the grass
  const rim = pow(float(1).sub(clamp(dot(normalView, normalize(positionView.negate())), 0, 1)), 2.0);
  return { color: vec4(base.color.rgb.mul(k).mul(float(1.18)), 1), emissive: base.emissive.add(base.color.rgb.mul(0.05)).add(vec3(0.13, 0.10, 0.06).mul(rim)), roughness: base.roughness.mul(1.01) };
}
