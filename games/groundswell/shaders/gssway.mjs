// Groundswell: what the wind moves: the trees' crowns, the flags' cloths. A vertex leans with a gust that travels over
// the world, more the further it is from what holds it (its foot for a tree, its pole for a cloth).
//   wind   x how far it leans (m), y gusts a second, z the share its height counts, w the share its length (x) counts
//   time   seconds
export const name = 'gssway';
export const params = { wind: 'vec4', time: 'float' };

export function surface({ TSL, p, base, toLocal, worldPosition }) {
  const { vec3, sin, positionGeometry, clamp } = TSL;
  const free = clamp(positionGeometry.y.mul(p.wind.z).add(positionGeometry.x.mul(p.wind.w)), 0, 1.4);
  const phase = worldPosition.x.mul(0.55).add(worldPosition.z.mul(0.40));
  const run = positionGeometry.x.mul(p.wind.w).mul(5.0);
  const push = sin(p.time.mul(p.wind.y).mul(6.2832).sub(phase).sub(run)).add(sin(p.time.mul(p.wind.y).mul(15.3).add(phase.mul(2.3)).sub(run)).mul(0.35)).mul(p.wind.x).mul(free.mul(free));
  return { position: base.position.add(toLocal(vec3(push, push.mul(0.12).mul(p.wind.w), push.mul(0.7)))) };
}
