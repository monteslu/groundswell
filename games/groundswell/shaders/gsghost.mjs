// Groundswell: the homes: a standard material, thinned to a ghost where it hides the cursor (as gssway.mjs's trees).
export const name = 'gsghost';
export const params = { at: 'vec4', eye: 'vec4' };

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

export function surface({ TSL, p, base, caster }) {
  if (caster) return { mask: casts(TSL, p.at, p.eye) };
  const o = opening(TSL, p.at, p.eye);
  // (its rim is lit, so it reads as the god's own lens and not as a hole in the roof)
  return { mask: o.lessThan(0), emissive: base.emissive.add(TSL.vec3(0.9, 0.8, 0.55).mul(TSL.smoothstep(-0.07, -0.02, o)).mul(p.eye.w)) };
}
