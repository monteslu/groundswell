/* The miniature (miniature.h). */
#include "miniature.h"

#include <math.h>

#include "cartwheel/gpu.h"
#include "three.h"

#define SHARP 3.4f /* metres each side of the focus that stay sharp */
#define SOFT 6.5f  /* and over which the blur then grows to all of it */
#define BLUR 30.0f /* its radius, pixels of a 1080 line picture */

static struct { float amount, focus, size, wide; unsigned down, disc, fill, comp; } M;

void gm_miniature(bool on, float focus, float size, float wide, float dt) {
  M.wide += (wide - M.wide) * fminf(1, dt * 3);
  M.size = size;
  M.amount += ((on ? 1.0f : 0.0f) - M.amount) * fminf(1, dt * 5);
  if (!on && M.amount < 0.02f) M.amount = 0;
  if (on && M.amount > 0.98f) M.amount = 1;
  M.focus = focus;
}

#define S(...) #__VA_ARGS__
/* GLSL: how far out of focus a place is, 0 to 1 */
#define GLSL_COC S( \
  uniform sampler2D u_depth; uniform vec4 u_pz; uniform vec4 u_lens; \
  float coc(vec2 uv) { \
    float d = texture(u_depth, uv).r; \
    float ndc = d * 2.0 - 1.0; \
    float z = -(u_pz.y - ndc * u_pz.w) / (ndc * u_pz.z - u_pz.x); \
    float k = smoothstep(0.0, 1.0, clamp((abs(z - u_lens.x) - u_lens.y) / u_lens.z, 0.0, 1.0)); \
    float top = smoothstep(0.76 + 0.10 * u_lens.w, 0.97 + 0.05 * u_lens.w, uv.y); float low = 1.0 - smoothstep(0.08 - 0.04 * u_lens.w, 0.25 - 0.09 * u_lens.w, uv.y); \
    return d >= 1.0 ? 1.0 : max(top, low) * max(0.75, k) * (uv.y < 0.5 ? 0.8 : 1.0); \
  })
#define WGSL_COC S( \
  fn coc(uv: vec2f) -> f32 { \
    let z = cw_load(u_depth, uv).r; \
    let k = smoothstep(0.0, 1.0, clamp((abs(z - u.u_lens.x) - u.u_lens.y) / u.u_lens.z, 0.0, 1.0)); \
    let top = smoothstep(0.76 + 0.10 * u.u_lens.w, 0.97 + 0.05 * u.u_lens.w, uv.y); let low = 1.0 - smoothstep(0.08 - 0.04 * u.u_lens.w, 0.25 - 0.09 * u.u_lens.w, uv.y); \
    return select(max(top, low) * max(0.75, k) * select(1.0, 0.8, uv.y < 0.5), 1.0, z > 1e30); \
  })

static const char *DOWN_FS = GLSL_COC S(
  uniform sampler2D u_src; uniform vec2 u_texel; out vec4 o;
  void main() {
    vec3 c = vec3(0.0);
    for (int i = 0; i < 4; i++) c += min(texture(u_src, v_uv + (vec2(float(i & 1), float(i >> 1)) - 0.5) * u_texel).rgb, vec3(6.0));
    o = vec4(c * 0.25, coc(v_uv));
  });
static const char *DOWN_W =
  "struct U { u_lens: vec4f, u_texel: vec2f };\n@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_src: texture_2d<f32>;\n@group(0) @binding(2) var u_depth: texture_2d<f32>;\n" WGSL_COC S(
  @fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {
    var c = vec3f(0.0);
    for (var i = 0; i < 4; i++) { c += min(textureSampleLevel(u_src, cw_linear, uv + (vec2f(f32(i & 1), f32(i >> 1u)) - 0.5) * u.u_texel, 0.0).rgb, vec3f(6.0)); }
    return vec4f(c * 0.25, coc(uv));
  });
/* the disc: twenty-eight places on a spiral, as wide as the pixel is out of focus. What is sharp gives nothing to
 * what is not, so the band's edge never bleeds. A pixel in focus is itself (all twenty-eight places are its own): it is
 * written as it is, with none of them read (the band in focus is half the picture and more) */
static const char *DISC_FS = S(
  uniform sampler2D u_src; uniform vec3 u_r; out vec4 o;
  void main() {
    vec4 c0 = textureLod(u_src, v_uv, 0.0);
    vec3 acc = c0.rgb * 0.5; float w = 0.5;
    float R = c0.a * u_r.z;
    if (R <= 0.0) { o = c0; return; }
    for (int i = 0; i < 28; i++) {
      float f = float(i) + 0.5, rr = sqrt(f / 28.0) * R, a = f * 2.39996323;
      vec4 s = textureLod(u_src, v_uv + vec2(cos(a), sin(a)) * rr * u_r.xy, 0.0);
      float k = clamp(s.a * u_r.z - rr + 1.0, 0.0, 1.0);
      acc += s.rgb * k; w += k;
    }
    o = vec4(acc / w, c0.a);
  });
static const char *DISC_W =
  "struct U { u_r: vec3f };\n@group(0) @binding(0) var<uniform> u: U;\n@group(0) @binding(1) var u_src: texture_2d<f32>;\n" S(
  @fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {
    let c0 = textureSampleLevel(u_src, cw_linear, uv, 0.0);
    var acc = c0.rgb * 0.5; var w = 0.5;
    let R = c0.a * u.u_r.z;
    if (R <= 0.0) { return c0; }
    for (var i = 0; i < 28; i++) {
      let f = f32(i) + 0.5; let rr = sqrt(f / 28.0) * R; let a = f * 2.39996323;
      let s = textureSampleLevel(u_src, cw_linear, uv + vec2f(cos(a), sin(a)) * rr * u.u_r.xy, 0.0);
      let k = clamp(s.a * u.u_r.z - rr + 1.0, 0.0, 1.0);
      acc += s.rgb * k; w += k;
    }
    return vec4f(acc / w, c0.a);
  });
/* the spiral's grain smoothed away: a small ring, as wide as the spiral's places are apart */
static const char *FILL_FS = S(
  uniform sampler2D u_src; uniform vec3 u_r; out vec4 o;
  void main() {
    vec4 c0 = textureLod(u_src, v_uv, 0.0);
    vec3 acc = c0.rgb; float w = 1.0;
    float R = c0.a * u_r.z * 0.30;
    if (R <= 0.0) { o = c0; return; }
    for (int i = 0; i < 8; i++) {
      float a = float(i) * 0.785398 + 0.35;
      vec4 s = textureLod(u_src, v_uv + vec2(cos(a), sin(a)) * R * u_r.xy, 0.0);
      float k = s.a + 0.02;
      acc += s.rgb * k; w += k;
    }
    o = vec4(acc / w, c0.a);
  });
static const char *FILL_W =
  "struct U { u_r: vec3f };\n@group(0) @binding(0) var<uniform> u: U;\n@group(0) @binding(1) var u_src: texture_2d<f32>;\n" S(
  @fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {
    let c0 = textureSampleLevel(u_src, cw_linear, uv, 0.0);
    var acc = c0.rgb; var w = 1.0;
    let R = c0.a * u.u_r.z * 0.30;
    if (R <= 0.0) { return c0; }
    for (var i = 0; i < 8; i++) {
      let a = f32(i) * 0.785398 + 0.35;
      let s = textureSampleLevel(u_src, cw_linear, uv + vec2f(cos(a), sin(a)) * R * u.u_r.xy, 0.0);
      let k = s.a + 0.02;
      acc += s.rgb * k; w += k;
    }
    return vec4f(acc / w, c0.a);
  });
/* the blurred picture laid over the sharp one where it is out of focus, blended onto it in its own target: the band in
 * focus is not touched, and no pixel of the sharp picture is read or written again that stays as it is */
static const char *COMP_FS = GLSL_COC S(
  uniform sampler2D u_blur; uniform float u_on; out vec4 o;
  void main() {
    float k = smoothstep(0.04, 0.34, coc(v_uv)) * u_on;
    if (k <= 0.0) discard;
    o = vec4(textureLod(u_blur, v_uv, 0.0).rgb * k, k);
  });
static const char *COMP_W =
  "struct U { u_lens: vec4f, u_on: f32 };\n@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_depth: texture_2d<f32>;\n@group(0) @binding(2) var u_blur: texture_2d<f32>;\n" WGSL_COC S(
  @fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {
    let k = smoothstep(0.04, 0.34, coc(uv)) * u.u_on;
    if (k <= 0.0) { discard; }
    return vec4f(textureSampleLevel(u_blur, cw_linear, uv, 0.0).rgb * k, k);
  });

static unsigned program(const char *name, const char *glsl, const char *wgsl) { return (cw_gpu_backend() == CW_GPU_WEBGPU) ? cw_pass_program_wgsl(name, wgsl) : cw_pass_program(name, glsl); }
static bool active(const cw_pass_ctx *ctx, void *u) { (void)u; return M.amount > 0 && ctx->camera; }
static void lens(unsigned p, const cw_pass_ctx *ctx) {
  const float *e = ctx->camera->projection_matrix.e;
  if (!(cw_gpu_backend() == CW_GPU_WEBGPU)) cw_pass_uniform4f(p, "u_pz", e[10], e[14], e[11], e[15]);
  cw_pass_uniform4f(p, "u_lens", M.focus, SHARP, SOFT, M.wide);
}
static void execute(cw_pass_ctx *ctx, void *u) {
  (void)u;
  if (!M.down) M.down = program("mini.down", DOWN_FS, DOWN_W), M.disc = program("mini.disc", DISC_FS, DISC_W), M.fill = program("mini.fill", FILL_FS, FILL_W), M.comp = program("mini.comp", COMP_FS, COMP_W);
  if (!M.down || !M.disc || !M.fill || !M.comp) return;
  int w = (ctx->width + 1) / 2, h = (ctx->height + 1) / 2;
  cw_rt_format f = cw_pipeline_caps_get()->float_render ? CW_RT_RGBA16F : CW_RT_RGBA8;
  const cw_rt *a = cw_pass_rt(ctx, w, h, f, false), *b = cw_pass_rt(ctx, w, h, f, false);
  float r = BLUR * (float)ctx->height / 1080.0f * 0.5f * M.amount * M.size;
  cw_pass_bind_target(ctx, a);
  cw_pass_use(M.down);
  lens(M.down, ctx);
  cw_pass_uniform2f(M.down, "u_texel", 1.0f / (float)ctx->width, 1.0f / (float)ctx->height);
  cw_pass_bind_texture(0, ctx->src->tex), cw_pass_bind_texture(1, ctx->depth_tex);
  cw_pass_uniform1i(M.down, "u_src", 0), cw_pass_uniform1i(M.down, "u_depth", 1);
  cw_pass_fullscreen();
  cw_pass_bind_target(ctx, b);
  cw_pass_use(M.disc);
  cw_pass_uniform3f(M.disc, "u_r", 1.0f / (float)w, 1.0f / (float)h, r);
  cw_pass_bind_texture(0, a->tex), cw_pass_uniform1i(M.disc, "u_src", 0);
  cw_pass_fullscreen();
  cw_pass_bind_target(ctx, a);
  cw_pass_use(M.fill);
  cw_pass_uniform3f(M.fill, "u_r", 1.0f / (float)w, 1.0f / (float)h, r);
  cw_pass_bind_texture(0, b->tex), cw_pass_uniform1i(M.fill, "u_src", 0);
  cw_pass_fullscreen();
  cw_pass_bind_target(ctx, ctx->src);
  cw_pass_use(M.comp);
  lens(M.comp, ctx);
  cw_pass_uniform1f(M.comp, "u_on", M.amount);
  cw_pass_bind_texture(0, ctx->depth_tex), cw_pass_bind_texture(1, a->tex);
  cw_pass_uniform1i(M.comp, "u_depth", 0), cw_pass_uniform1i(M.comp, "u_blur", 1);
  cw_pass_set_blend(CW_PASS_BLEND_PREMUL);
  cw_pass_fullscreen();
  cw_pass_set_blend(CW_PASS_BLEND_NONE);
  ctx->result = ctx->src; /* (the picture as it came, with the blur laid on it) */
  cw_pass_rt_release(ctx, a), cw_pass_rt_release(ctx, b);
}
void gm_miniature_init(cw_pipeline *p) {
  if (cw_pipeline_has_pass(p, "miniature")) return;
  cw_pipeline_add_pass(p, &(cw_pass_desc){ .name = "miniature", .phase = CW_PHASE_POST, .order = 252, .reads = CW_RES_COLOR | CW_RES_DEPTH, .writes = CW_RES_COLOR, .active = active,
                                           .execute = execute, .webgpu = true });
}
