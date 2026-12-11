// Groundswell: what the wind moves: the trees' crowns, the flags' cloths. A vertex leans with a gust that travels over
// the world, more the further it is from what holds it (its foot for a tree, its pole for a cloth).
//   wind   x how far it leans (m), y gusts a second, z the share its height counts, w the share its length (x) counts
//   time   seconds
//   at, eye  the ghosting: below
//   wind.z under 0: cloth that hangs, swinging the more the lower it is; every cloth is shaded by its own ripples
//   frost  how much snow lies on them, 0..1
//   leaf   the leaves' picture, for the shape of their shadow (a cloth's is solid)
export const name = 'gssway';
export const params = { wind: 'vec4', time: 'float', at: 'vec4', eye: 'vec4', frost: 'float', leaf: { texture: true, wrap: 'clamp', filter: 'linear', mipmaps: true } };

// what stands between the eye and the cursor opens: at is the cursor's place and how wide round it, eye the way to the
// eye and how far it is open (0: shut). How deep in the opening a place is: below 0 it is drawn
const opening = (TSL, at, eye) => {
  const { dot, smoothstep, positionWorld } = TSL;
  const d = positionWorld.sub(at.xyz);
  const near = dot(d, eye.xyz).toVar();
  return at.w.mul(eye.w).mul(smoothstep(0.7, 1.1, near)).sub(d.sub(eye.xyz.mul(near)).length()).toVar();
};

// the caster's program draws two things: the sun's shadow map (its camera orthographic), where all of it counts, and the
// view's own depth before the picture, where what is opened must be left out, or nothing behind it is drawn and the
// opening is black
const casts = (TSL, at, eye) => TSL.cameraProjectionMatrix.element(2).w.greaterThan(-0.5).or(opening(TSL, at, eye).lessThan(0));

export function surface({ TSL, p, base, toLocal, worldPosition, caster }) {
  const { vec3, sin, positionGeometry, clamp } = TSL;
  const free = clamp(positionGeometry.y.mul(p.wind.z).add(positionGeometry.x.mul(p.wind.w)), 0, 1.4);
  const phase = worldPosition.x.mul(0.55).add(worldPosition.z.mul(0.40));
  const run = positionGeometry.x.mul(p.wind.w).mul(5.0);
  const push = sin(p.time.mul(p.wind.y).mul(6.2832).sub(phase).sub(run)).add(sin(p.time.mul(p.wind.y).mul(15.3).add(phase.mul(2.3)).sub(run)).mul(0.35)).mul(p.wind.x).mul(free.mul(free));
  const position = base.position.add(toLocal(vec3(push, push.mul(0.12).mul(p.wind.w), push.mul(0.7))));
  // (a cloth's ripples, in light and shade: its normals stay as they hang)
  const cloth = TSL.clamp(p.wind.w.add(p.wind.z.negate()), 0, 1);
  const ripple = sin(p.time.mul(p.wind.y).mul(6.2832).sub(phase).sub(run).add(positionGeometry.y.mul(p.wind.w).mul(2.5)).add(0.9)).mul(0.22).mul(free.min(1)).add(0.94);
  // (the sun through a leaf, and the sky all round it: the picture times the leaf's own colour, which the base's leaves out)
  if (caster) return { position, mask: TSL.texture(p.leaf, TSL.uv()).a.greaterThan(0.36).and(casts(TSL, p.at, p.eye)) };
  return { position, emissive: base.emissive.add(base.color.rgb.mul(p.frost.mul(0.8).oneMinus()).mul(TSL.attribute('color', 'vec3')).mul(TSL.vec3(0.60, 0.66, 0.30)).mul(p.wind.z.max(0))), color: TSL.mix(base.color, TSL.vec4(0.74, 0.78, 0.86, base.color.a), p.frost.mul(0.85).mul(p.wind.z.max(0).mul(3).min(1)).mul(TSL.smoothstep(0.30, 0.75, TSL.normalWorld.y)).mul(TSL.smoothstep(0.06, 0.34, positionGeometry.y))).mul(TSL.vec4(vec3(TSL.mix(TSL.float(1), ripple, cloth)), 1)), mask: opening(TSL, p.at, p.eye).lessThan(0).and(TSL.texture(p.leaf, TSL.uv()).a.greaterThan(0.02)) };
}
