// Groundswell: what the wind moves: the trees' crowns, the flags' cloths. A vertex leans with a gust that travels over
// the world, more the further it is from what holds it (its foot for a tree, its pole for a cloth).
//   wind   x how far it leans (m), y gusts a second, z the share its height counts, w the share its length (x) counts
//   time   seconds
//   at, eye  the ghosting: below
export const name = 'gssway';
export const params = { wind: 'vec4', time: 'float', at: 'vec4', eye: 'vec4' };

// what stands between the eye and the cursor opens: at is the cursor's place and how wide round it, eye the way to the
// eye and how far it is open (0: shut). How deep in the opening a place is: below 0 it is drawn
const opening = (TSL, at, eye) => {
  const { dot, smoothstep, positionWorld } = TSL;
  const d = positionWorld.sub(at.xyz);
  const near = dot(d, eye.xyz).toVar();
  return at.w.mul(eye.w).mul(smoothstep(0.7, 1.1, near)).sub(d.sub(eye.xyz.mul(near)).length()).toVar();
};

export function surface({ TSL, p, base, toLocal, worldPosition, caster }) {
  const { vec3, sin, positionGeometry, clamp } = TSL;
  const free = clamp(positionGeometry.y.mul(p.wind.z).add(positionGeometry.x.mul(p.wind.w)), 0, 1.4);
  const phase = worldPosition.x.mul(0.55).add(worldPosition.z.mul(0.40));
  const run = positionGeometry.x.mul(p.wind.w).mul(5.0);
  const push = sin(p.time.mul(p.wind.y).mul(6.2832).sub(phase).sub(run)).add(sin(p.time.mul(p.wind.y).mul(15.3).add(phase.mul(2.3)).sub(run)).mul(0.35)).mul(p.wind.x).mul(free.mul(free));
  const position = base.position.add(toLocal(vec3(push, push.mul(0.12).mul(p.wind.w), push.mul(0.7))));
  // (the sun through a leaf, and the sky all round it)
  return caster ? { position } : { position, emissive: base.emissive.add(base.color.rgb.mul(TSL.vec3(0.60, 0.66, 0.30)).mul(p.wind.z)), mask: opening(TSL, p.at, p.eye).lessThan(0) };
}
