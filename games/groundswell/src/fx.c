/* The powers' looks (fx.h). */
#include "fx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/resource.h"
#include "cartwheel/surface.h"
#include "look.h"
#include "powers.h"
#include "three.h"

#define PI 3.14159265f
#define OFF (GS_W * 0.5f)
#define UNIT 0.78f
#define CLOUDS 520
#define ROCKS 150
#define LN 121 /* the lava's sheet, vertices a side: */
#define LPT 3  /* so many a tile, as the land's own */
#define MARK_V 4096
#define CRACK_V 4096

typedef struct { float x, y, z, vx, vy, vz, t, life, s0, s1, r, g, b, cover, flame, glow, seed, drag, fall, from, wind; bool spray; /* drops of water, not smoke */ } cloud;
typedef struct { float x, y, z, vx, vy, vz, rx, ry, sp, s, t, hot; bool on, plank; } stone;
static struct {
  cw_node root;
  t3_instanced_mesh *clouds, *stones, *bombs;
  t3_attribute *fxa, *tint;
  t3_mesh *wave, *lava, *marks, *cracks, *tide;
  t3_geometry *wave_geo, *lava_geo, *mark_geo, *crack_geo;
  t3_material *lava_mat;
  cloud c[CLOUDS];
  int n;
  stone st[ROCKS];
  uint32_t rng;
  float time, at[3], see;
  float LA[GS_W][GS_W], HT[GS_W][GS_W]; /* the lava as shown, eased */
  uint8_t burnt[GS_W][GS_W];            /* what has burned, fading */
  bool lava_on;
  int mv, cv;
  float sea, silt, shaft_x, shaft_z, shaft_t;
  struct { float x, z, amp, r; } hv[GS_ACTS];
  int nhv;
  float owed[16];
} F;

static float frand(void) {
  F.rng = F.rng * 1664525u + 1013904223u;
  return (float)(F.rng >> 8) / 16777216.0f;
}
static float hash2(int x, int z) {
  uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)z * 19349663u);
  h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
  return (float)(h & 0xffff) / 65535.0f;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static t3_color rgb(float r, float g, float b) { return (t3_color){ r, g, b }; }
static bool seen(float x, float z, float slack) {
  float dx = x - OFF - F.at[0], dz = z - OFF - F.at[2], r = F.see + slack;
  return dx * dx + dz * dz < r * r;
}
/* how many to make this frame of what comes at so many a second */
static int some(int slot, float rate, float dt) {
  F.owed[slot] += rate * dt;
  int n = (int)F.owed[slot];
  F.owed[slot] -= (float)n;
  return n > 24 ? 24 : n;
}

/* ── clouds ──────────────────────────────────────────────────────────── */
static cloud *add(float x, float y, float z, float vx, float vy, float vz, float life, float s0, float s1, float r, float g, float b, float cover) {
  if (F.n >= CLOUDS || !seen(x, z, 3)) return NULL;
  cloud *c = &F.c[F.n++];
  *c = (cloud){ x, y, z, vx, vy, vz, 0, life, s0, s1, r, g, b, cover, 0, 0, frand(), 0.6f, 0 };
  return c;
}
static void dust(float x, float z, float up, float out, float size, float life, float cover) {
  float a = frand() * 2 * PI, k = 0.75f + 0.35f * frand();
  cloud *c = add(x, gv_ground(x, z) + size * 0.22f, z, cosf(a) * out, up * (0.6f + 0.6f * frand()), sinf(a) * out, life * (0.7f + 0.6f * frand()), size * 0.6f, size * 2.1f, 0.50f * k, 0.385f * k, 0.265f * k, cover);
  if (c) c->drag = 1.4f;
}
void fx_smoke(float x, float y, float z, float vy, float size, float life, float grey, float cover) {
  cloud *c = add(x, y, z, 0.30f + (frand() - 0.5f) * 0.3f, vy * (0.8f + 0.4f * frand()), -0.22f + (frand() - 0.5f) * 0.3f, life * (0.8f + 0.4f * frand()), size * 0.55f, size * 1.7f, grey, grey * 0.96f, grey * 0.92f, cover);
  if (c) c->drag = 0.25f;
}
void fx_flame(float x, float y, float z, float size, float life) {
  cloud *c = add(x, y + size * 0.34f, z, (frand() - 0.5f) * 0.15f, 0.45f + 0.3f * frand(), (frand() - 0.5f) * 0.15f, life, size * 0.75f, size, 1, 1, 1, 1);
  if (c) c->flame = 1, c->drag = 0;
}
void fx_house_fire(float x, float z, float hw, float tall, float rate, float dt) {
  float g = gv_ground(x, z);
  for (float q = rate * dt; q > 0; q -= 1) {
    if (q < 1 && frand() > q) break;
    float a = (frand() - 0.5f) * 1.5f * hw, b = (frand() - 0.5f) * 1.5f * hw, pick = frand();
    if (pick < 0.5f) fx_flame(x + a * 0.8f, g + tall * (0.46f + 0.26f * frand()), z + b * 0.8f, 0.55f + 0.5f * frand(), 0.75f); /* the roof */
    else if (pick < 0.75f) fx_flame(x + hw + 0.04f, g + tall * (0.16f + 0.24f * frand()), z + b, 0.40f + 0.25f * frand(), 0.6f); /* the walls that face the eye, from their windows */
    else fx_flame(x + a, g + tall * (0.16f + 0.24f * frand()), z + hw + 0.04f, 0.40f + 0.25f * frand(), 0.6f);
  }
}
float fx_boil(const gs_world *g, float x, float z) {
  float dx = x - GS_MID, dz = z - GS_MID, d = sqrtf(dx * dx + dz * dz);
  if (g->phase == GS_OMEN && gs_seconds_left(g) < 28) { float k = 1 - (float)gs_seconds_left(g) / 28, R = 4 + 11 * k; return d < R ? (0.25f + 0.75f * k) * fminf(1, (R - d) * 0.5f) : 0; }
  if (g->phase == GS_RISING) { float R = (float)((int32_t)g->tick - g->phase_t) / (float)((GS_T_CLASH - GS_T_RISE) * GS_TPS) * 110.0f; return d < fmaxf(R, 11) + 4 && d < 40 ? fminf(1, (fmaxf(R, 11) + 4 - d) * 0.3f) * fmaxf(0, 1 - (R - d) / 45) : 0; }
  return 0;
}
static void ember(float x, float y, float z, float vx, float vy, float vz, float life, float size) {
  cloud *c = add(x, y, z, vx, vy, vz, life, size, size * 0.6f, 1.3f, 1.1f, 0.9f, 1.4f);
  if (c) c->flame = 1, c->fall = 4.5f, c->drag = 0.15f;
}
/* ── falling rock ────────────────────────────────────────────────────── */
static void fling(float x, float y, float z, float vx, float vy, float vz, float s, float hot) {
  if (!seen(x, z, 2)) return;
  int at = -1;
  float old = -1;
  for (int i = 0; i < ROCKS; i++) {
    if (!F.st[i].on) { at = i; break; }
    if (F.st[i].t > old) old = F.st[i].t, at = i;
  }
  F.st[at] = (stone){ x, y, z, vx, vy, vz, frand() * 6, frand() * 6, 3 + frand() * 7, s, 0, hot, true, false };
}
void fx_dust(float x, float z, float up, float size) {
  float k = 0.8f + 0.35f * frand();
  cloud *c = add(x, gv_ground(x, z) + 0.2f + up, z, (frand() - 0.5f) * 1.2f, 0.5f + 0.4f * frand(), (frand() - 0.5f) * 1.2f, 2.4f + frand(), size * 0.7f, size * 2.2f, 0.48f * k, 0.40f * k, 0.31f * k, 0.42f);
  if (c) c->drag = 1.1f;
}
void fx_rubble(float x, float z, float up) { fling(x, gv_ground(x, z) + up + 0.2f, z, (frand() - 0.5f) * 1.6f, 0.8f + frand(), (frand() - 0.5f) * 1.6f, 0.10f + 0.12f * frand(), 0); }
void fx_plank(float x, float z) {
  fling(x, gv_ground(x, z) + 0.6f, z, (frand() - 0.5f) * 0.5f, 0, (frand() - 0.5f) * 0.5f, 0.30f + 0.25f * frand(), 0);
  for (int i = 0; i < ROCKS; i++)
    if (F.st[i].on && F.st[i].t == 0 && F.st[i].x == x && F.st[i].z == z) F.st[i].plank = true;
}
float fx_tide(const gs_world *g) { return clampf((g->sea - GS_SEA) / (GS_TIDE_H - GS_SEA), 0, 1); }
static void put(t3_instanced_mesh *im, int i, float x, float y, float z, t3_quat q, float sx, float sy, float sz, t3_color c) {
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ x - OFF, y, z - OFF }, q, (t3_vec3){ sx, sy, sz });
  t3_instanced_mesh_set_matrix_at(im, i, &m);
  t3_instanced_mesh_set_color_at(im, i, c);
}
static void upload(t3_instanced_mesh *im) {
  if (!im->count) return;
  t3_attribute_add_update_range(im->instance_matrix, 0, im->count);
  if (im->instance_color) t3_attribute_add_update_range(im->instance_color, 0, im->count);
  im->instance_matrix->version++;
  if (im->instance_color) im->instance_color->version++;
}
static void stones(float dt) {
  int n = 0, hot = 0;
  for (int i = 0; i < ROCKS; i++) {
    stone *s = &F.st[i];
    if (!s->on) continue;
    s->t += dt;
    s->vy -= 7.5f * dt;
    s->x += s->vx * dt, s->y += s->vy * dt, s->z += s->vz * dt;
    if (s->x < 2 || s->z < 2 || s->x > GS_W - 2 || s->z > GS_W - 2) { s->on = false; continue; }
    float gy = gv_ground(s->x, s->z);
    if (s->plank) { /* afloat while the water is in */
      float top = fmaxf(gy + 0.04f, F.sea * UNIT), out = fminf(1, (30 - s->t) * 0.5f);
      s->y = top + sinf(F.time * 1.8f + s->ry * 3) * 0.025f, s->vy = 0;
      if (top <= gy + 0.05f) s->vx = s->vz = 0;
      if (out <= 0) { s->on = false; continue; }
      if (seen(s->x, s->z, 0)) put(F.stones, n++, s->x, s->y, s->z, t3_quat_from_euler((t3_euler){ 0, s->ry + F.time * 0.05f, 0.06f * sinf(F.time * 1.3f + s->ry), 0 }), s->s * 1.7f * out, s->s * 0.13f, s->s * 0.34f, rgb(0.62f, 0.42f, 0.24f));
      continue;
    }
    if (s->y < gy + s->s * 0.25f) {
      /* it bounces, and rolls off downhill */
      float e = 0.4f, hx = gv_ground(s->x + e, s->z) - gv_ground(s->x - e, s->z), hz = gv_ground(s->x, s->z + e) - gv_ground(s->x, s->z - e);
      s->y = gy + s->s * 0.25f;
      if (s->vy < 0) {
        if (s->vy < -1.6f) dust(s->x, s->z, 0.3f, 0.3f, 0.22f + s->s, 0.7f, 0.5f);
        s->vy = s->vy < -0.8f ? -s->vy * 0.32f : 0;
      }
      s->vx = s->vx * (1 - 3.0f * dt) - hx * 9.0f * dt, s->vz = s->vz * (1 - 3.0f * dt) - hz * 9.0f * dt;
      float v = fabsf(s->vx) + fabsf(s->vz);
      s->sp = v * 2.2f / (0.2f + s->s);
      if (gy < GS_SEA * UNIT && s->t > 0.3f) { s->on = false; fx_smoke(s->x, GS_SEA * UNIT, s->z, 0.6f, 0.5f, 1.0f, 0.95f, 0.7f); continue; }
    }
    s->rx += s->sp * dt, s->hot = fmaxf(0, s->hot - dt * 0.22f);
    float k = s->t > 16 ? fmaxf(0, 1 - (s->t - 16) * 0.5f) : 1; /* (then the grass has it) */
    if (k <= 0) { s->on = false; continue; }
    if (!seen(s->x, s->z, 2)) continue;
    t3_quat q = t3_quat_from_euler((t3_euler){ s->rx, s->ry, s->rx * 0.4f, 0 });
    if (s->hot > 0.05f) {
      put(F.bombs, hot++, s->x, s->y - (1 - k) * s->s, s->z, q, s->s, s->s * 0.85f, s->s, rgb(1.5f * s->hot + 0.05f, 0.42f * s->hot * s->hot + 0.04f, 0.03f * s->hot + 0.03f));
      if (s->vy != 0 && frand() < dt * 14) { cloud *c = add(s->x, s->y, s->z, 0, 0.3f, 0, 1.1f, s->s * 0.8f, s->s * 3.2f, 0.15f, 0.14f, 0.13f, 0.7f); if (c) c->glow = s->hot * 0.8f; }
    } else put(F.stones, n++, s->x, s->y - (1 - k) * s->s, s->z, q, s->s, s->s * 0.8f, s->s, rgb(1.15f, 1.0f, 0.85f));
  }
  F.stones->count = n, F.bombs->count = hot;
  upload(F.stones), upload(F.bombs);
}

/* ── marks on the ground ─────────────────────────────────────────────── */
static void quad_at(t3_geometry *geo, int *n, int cap, const float p[4][3], const float c[4][3]) {
  if (*n + 4 > cap) return;
  float *pos = t3_attribute_f32(geo->attributes[T3_ATTR_POSITION]), *col = t3_attribute_f32(geo->attributes[T3_ATTR_COLOR]);
  for (int i = 0; i < 4; i++) {
    memcpy(pos + (*n + i) * 3, p[i], sizeof(float) * 3), memcpy(col + (*n + i) * 3, c[i], sizeof(float) * 3);
    pos[(*n + i) * 3] -= OFF, pos[(*n + i) * 3 + 2] -= OFF;
  }
  *n += 4;
}
static float shown(float x, float z) { return fmaxf(gv_ground(x, z), GS_SEA * UNIT); }
/* a strip along the ground from (x0, z0) to (x1, z1), so wide at each end */
static void strip(t3_geometry *geo, int *n, int cap, float x0, float z0, float x1, float z1, float w0, float w1, float lift, t3_color a, t3_color b) {
  float dx = x1 - x0, dz = z1 - z0, l = sqrtf(dx * dx + dz * dz) + 1e-5f, ox = -dz / l, oz = dx / l;
  float p[4][3] = { { x0 - ox * w0, 0, z0 - oz * w0 }, { x0 + ox * w0, 0, z0 + oz * w0 }, { x1 - ox * w1, 0, z1 - oz * w1 }, { x1 + ox * w1, 0, z1 + oz * w1 } };
  for (int i = 0; i < 4; i++) p[i][1] = shown(p[i][0], p[i][2]) + lift;
  float c[4][3] = { { a.r, a.g, a.b }, { a.r, a.g, a.b }, { b.r, b.g, b.b }, { b.r, b.g, b.b } };
  quad_at(geo, n, cap, p, c);
}
static void ring_on(float x, float z, float r, float w, t3_color c, float turn, int dashes) {
  const int N = r > 4 ? 96 : 56;
  for (int i = 0; i < N; i++) {
    if (dashes && ((i * dashes * 2) / N) % 2) continue;
    float a = (float)i / (float)N * 2 * PI + turn, b = (float)(i + 1) / (float)N * 2 * PI + turn;
    strip(F.mark_geo, &F.mv, MARK_V, x + cosf(a) * r, z + sinf(a) * r, x + cosf(b) * r, z + sinf(b) * r, w, w, 0.09f, c, c);
  }
}
/* (a landbreak's cracks, as they were drawn before they were carved) */
static void cracks_of(const gs_world *g, const gs_act *a, float life) {
  (void)g;
  float ca = cosf(a->ang), sa = sinf(a->ang);
  for (int k = 0; k < 22; k++) {
    float u = (hash2(k, (int)a->seed & 1023) - 0.5f) * 13.5f, side = hash2(k * 7, (int)a->seed & 511) < 0.5f ? -1 : 1;
    float open = clampf((life - fabsf(u) / 8.0f * 0.62f) * 3.2f, 0, 1);
    if (open <= 0) continue;
    float p = (float)(a->seed & 255) * 0.11f, v0 = sinf(u * 0.62f + p) * 1.25f + sinf(u * 1.9f + p * 2.3f) * 0.45f + side * 1.2f;
    float x = (float)a->x + u * ca - v0 * sa, z = (float)a->z + u * sa + v0 * ca, way = atan2f(ca, -sa) + (side < 0 ? PI : 0) + (hash2(k, 5) - 0.5f) * 1.1f;
    float len = (1.6f + 2.8f * hash2(k * 3, 9)) * (1 - fabsf(u) / 11.0f) * open, w = 0.065f * open * clampf(life > 8 ? (40 - life) / 12 : 1, 0, 1);
    int N = 9;
    for (int i = 0; i < N; i++) {
      float f0 = (float)i / (float)N, f1 = (float)(i + 1) / (float)N, st = len / (float)N;
      float nx = x + cosf(way) * st, nz = z + sinf(way) * st;
      if (seen(x, z, 1) && gv_ground(x, z) > GS_SEA * UNIT) strip(F.crack_geo, &F.cv, CRACK_V, x, z, nx, nz, w * (1 - f0), w * (1 - f1), 0.035f, rgb(0.020f, 0.013f, 0.008f), rgb(0.020f, 0.013f, 0.008f));
      x = nx, z = nz, way += (hash2(k * 31 + i, (int)a->seed & 255) - 0.5f) * 1.5f;
    }
  }
}
static void flush(t3_mesh *m, t3_geometry *geo, int n) {
  m->base.visible = n > 0;
  geo->draw_start = 0, geo->draw_count = n / 4 * 6;
  if (!n) return;
  for (int k = 0; k < 2; k++) {
    t3_attribute *a = geo->attributes[k ? T3_ATTR_COLOR : T3_ATTR_POSITION];
    t3_attribute_add_update_range(a, 0, n), a->version++;
  }
}

/* ── the lava's sheet ────────────────────────────────────────────────── */
static float at_tile(const float a[GS_W][GS_W], float x, float z) {
  x -= 0.5f, z -= 0.5f;
  int ix = clampi((int)floorf(x), 0, GS_W - 2), iz = clampi((int)floorf(z), 0, GS_W - 2);
  float fx = clampf(x - (float)ix, 0, 1), fz = clampf(z - (float)iz, 0, 1);
  return (a[iz][ix] * (1 - fx) + a[iz][ix + 1] * fx) * (1 - fz) + (a[iz + 1][ix] * (1 - fx) + a[iz + 1][ix + 1] * fx) * fz;
}
static void lava_frame(const gs_world *g, float dt) {
  const gs_act *m = NULL;
  for (int i = 0; i < GS_ACTS; i++)
    if (g->act[i].on && g->act[i].power == GS_P_MOUNT) m = &g->act[i];
  if (!m || gs_act_age(g, m) < GS_MOUNT_T - 60) {
    if (F.lava_on) memset(F.LA, 0, sizeof F.LA), memset(F.HT, 0, sizeof F.HT);
    F.lava_on = false, F.lava->base.visible = false;
    return;
  }
  F.lava_on = true;
  int x0 = clampi(m->x - LN / LPT / 2, 0, GS_W - LN / LPT - 1), z0 = clampi(m->z - LN / LPT / 2, 0, GS_W - LN / LPT - 1);
  float k = 1 - expf(-dt * 7);
  for (int z = z0; z <= z0 + LN / LPT; z++)
    for (int x = x0; x <= x0 + LN / LPT; x++) F.LA[z][x] += (g->lava[z][x] - F.LA[z][x]) * k, F.HT[z][x] += (g->heat[z][x] - F.HT[z][x]) * k;
  static float Y[LN][LN], D[LN][LN];
  float *pos = t3_attribute_f32(F.lava_geo->attributes[T3_ATTR_POSITION]), *nor = t3_attribute_f32(F.lava_geo->attributes[T3_ATTR_NORMAL]);
  t3_attribute *la = t3_geometry_get_named_attribute(F.lava_geo, "lv");
  float *lv = t3_attribute_f32(la);
  for (int j = 0; j < LN; j++)
    for (int i = 0; i < LN; i++) {
      float x = (float)x0 + (float)i / LPT, z = (float)z0 + (float)j / LPT, d = at_tile(F.LA, x, z), n = hash2(x0 * LPT + i, z0 * LPT + j);
      d = d > 0 ? d + (n - 0.5f) * 0.05f : d;
      { /* on the mountain, only its rivers show */
        float mx = x - (float)m->x, mz = z - (float)m->z, md = sqrtf(mx * mx + mz * mz);
        if (md < 8 && md > 1) d *= 1 - clampf((gs_river(m, x, z) - 0.6f) * 1.5f, 0, 1) * clampf((8 - md) * 0.6f, 0, 1);
      }
      float thick = d > 0.03f ? 0.07f + 0.36f * sqrtf(d - 0.03f) : -0.35f;
      D[j][i] = thick, Y[j][i] = gv_ground(x, z) + thick;
    }
  for (int j = 0; j < LN; j++)
    for (int i = 0; i < LN; i++) {
      int q = j * LN + i, il = i ? i - 1 : 0, ir = i < LN - 1 ? i + 1 : i, jl = j ? j - 1 : 0, jr = j < LN - 1 ? j + 1 : j;
      float x = (float)x0 + (float)i / LPT, z = (float)z0 + (float)j / LPT;
      float dx = clampf((Y[j][ir] - Y[j][il]) * LPT * 0.5f, -1.2f, 1.2f), dz = clampf((Y[jr][i] - Y[jl][i]) * LPT * 0.5f, -1.2f, 1.2f), l = sqrtf(dx * dx + dz * dz + 1);
      pos[q * 3] = x - OFF, pos[q * 3 + 1] = Y[j][i], pos[q * 3 + 2] = z - OFF;
      nor[q * 3] = -dx / l, nor[q * 3 + 1] = 1 / l, nor[q * 3 + 2] = -dz / l;
      float h = 0, wsum = 0; /* (the heat of what lava there is: bare ground beside it is not cold lava) */
      for (int b = 0; b < 2; b++)
        for (int a = 0; a < 2; a++) {
          int tx = clampi((int)floorf(x - 0.5f) + a, 0, GS_W - 1), tz = clampi((int)floorf(z - 0.5f) + b, 0, GS_W - 1);
          float w = F.LA[tz][tx];
          h += F.HT[tz][tx] * w, wsum += w;
        }
      h = wsum > 0.001f ? h / wsum : 0;
      /* (its skin cools first at the edge of it) */
      h *= clampf(0.55f + D[j][i] * 2.2f, 0, 1);
      lv[q * 4] = h, lv[q * 4 + 1] = clampf(-dx * 2.4f, -1.6f, 1.6f), lv[q * 4 + 2] = clampf(-dz * 2.4f, -1.6f, 1.6f), lv[q * 4 + 3] = D[j][i];
    }
  F.lava_geo->attributes[T3_ATTR_POSITION]->version++, F.lava_geo->attributes[T3_ATTR_NORMAL]->version++, la->version++;
  F.lava->base.visible = true;
  /* smoke off the fronts of it, and the heat */
  for (int q = some(0, 26, dt); q > 0; q--) {
    int x = clampi(m->x - 20 + (int)(frand() * 40), 1, GS_W - 2), z = clampi(m->z - 20 + (int)(frand() * 40), 1, GS_W - 2);
    if (g->lava[z][x] < 0.06f || g->heat[z][x] < 0.3f) continue;
    float px = (float)x + frand(), pz = (float)z + frand(), y = gv_ground(px, pz) + 0.3f;
    cloud *c = add(px, y, pz, 0.35f, 0.7f + 0.4f * frand(), -0.25f, 2.2f, 0.45f, 1.6f, 0.30f, 0.28f, 0.27f, 0.42f);
    if (c) c->glow = 0.5f * g->heat[z][x];
    if (frand() < 0.35f) ember(px, y, pz, (frand() - 0.5f) * 0.8f, 1.8f + frand(), (frand() - 0.5f) * 0.8f, 0.9f, 0.10f);
  }
}

/* ── each power's frame ──────────────────────────────────────────────── */
static void quake_fx(const gs_world *g, const gs_act *a, float dt) {
  float s = (float)gs_act_age(g, a) / GS_TPS, T = (float)GS_QUAKE_T / GS_TPS, ca = cosf(a->ang), sa = sinf(a->ang);
#define TEAR(u_, v_, X, Z_) do { float p_ = (float)(a->seed & 255) * 0.11f, vv = (v_) + sinf((u_) * 0.62f + p_) * 1.25f + sinf((u_) * 1.9f + p_ * 2.3f) * 0.45f; X = (float)a->x + (u_) * ca - vv * sa, Z_ = (float)a->z + (u_) * sa + vv * ca; } while (0)
  if (s < 0) { /* the ground mutters: little spurts of earth along the line */
    for (int q = some(1, 16, dt); q > 0; q--) {
      float u = (frand() - 0.5f) * 14, x, z;
      TEAR(u, (frand() - 0.5f) * 1.2f, x, z);
      dust(x, z, 0.9f, 0.25f, 0.42f, 0.9f, 0.6f);
      if (frand() < 0.3f) fling(x, gv_ground(x, z) + 0.1f, z, (frand() - 0.5f) * 0.8f, 1.6f + frand(), (frand() - 0.5f) * 0.8f, 0.06f + 0.06f * frand(), 0);
    }
    return;
  }
  if (s < T) {
    float front = s / T / 0.62f * 8.0f;
    for (int q = some(1, 58, dt); q > 0; q--) {
      float u = (frand() < 0.5f ? -1.0f : 1.0f) * (front < 7.5f ? front - frand() * 1.6f : frand() * 7.5f), x, z;
      if (fabsf(u) > 7.6f) continue;
      TEAR(u, (frand() - 0.5f) * 3.4f, x, z);
      dust(x, z, 1.5f, 1.2f, 1.1f + 0.9f * frand(), 2.8f, 0.46f);
      if (frand() < 0.75f) fling(x, gv_ground(x, z) + 0.2f, z, (frand() - 0.5f) * 3.2f, 1.8f + 2.8f * frand(), (frand() - 0.5f) * 3.2f, 0.07f + 0.19f * frand() * frand(), 0);
    }
  } else if (s < T + 3) /* it settles: dust rolls up out of the rift, stones still fall in */
    for (int q = some(1, 16, dt); q > 0; q--) {
      float u = (frand() - 0.5f) * 13, x, z;
      TEAR(u, (frand() - 0.5f) * 1.6f, x, z);
      dust(x, z, 0.5f, 0.4f, 1.0f, 3.0f, 0.30f);
    }
#undef TEAR
}
static void mount_fx(const gs_world *g, const gs_act *a, float dt) {
  float s = (float)gs_act_age(g, a) / GS_TPS, up = (float)GS_MOUNT_T / GS_TPS, pour = (float)(GS_POUR_T - 60) / GS_TPS, x0 = (float)a->x, z0 = (float)a->z;
  if (s < up) { /* the ground heaves: earth and stones off its sides */
    float R = s < 0 ? 2.0f : 1.5f + 5.5f * s / up;
    for (int q = some(2, s < 0 ? 14 : 44, dt); q > 0; q--) {
      float an = frand() * 2 * PI, r = R * sqrtf(frand()), x = x0 + cosf(an) * r, z = z0 + sinf(an) * r;
      dust(x, z, 0.7f, 0.6f, s < 0 ? 0.5f : 1.0f + 0.5f * frand(), s < 0 ? 1.0f : 2.2f, 0.42f);
      if (frand() < (s < 0 ? 0.15f : 0.55f)) fling(x, gv_ground(x, z) + 0.3f, z, cosf(an) * 1.5f, 1.2f + 1.6f * frand(), sinf(an) * 1.5f, 0.10f + 0.22f * frand() * frand(), 0);
    }
    if (s > up - 3) /* steam first */
      for (int q = some(3, 14, dt); q > 0; q--) fx_smoke(x0 + (frand() - 0.5f) * 0.8f, gv_ground(x0, z0) + 0.4f, z0 + (frand() - 0.5f) * 0.8f, 1.6f, 0.9f, 2.4f, 0.85f, 0.7f);
  }
  float y0 = gv_ground(x0, z0) + 0.5f, e = s - up + 1;
  if (e > 0 && e < pour) {
    float force = fminf(1, e / 2) * fminf(1, (pour - e) / 4);
    /* the column: ash, lit red beneath where it leaves the crater */
    for (int q = some(4, 30 * force, dt); q > 0; q--) {
      float k = 0.10f + 0.20f * frand();
      cloud *c = add(x0 + (frand() - 0.5f) * 0.9f, y0 + 0.4f, z0 + (frand() - 0.5f) * 0.9f, (frand() - 0.5f) * 2.4f + 0.9f, 3.6f + 3.4f * frand(), (frand() - 0.5f) * 2.4f - 0.8f, 3.6f + 2.6f * frand(), 0.9f + 0.5f * frand(), 3.4f + 3.4f * frand(), k, k * 0.95f, k * 0.92f, 0.9f);
      if (c) c->glow = 1.8f, c->drag = 0.5f, c->wind = 3.2f;
    }
    /* the fountain */
    for (int q = some(5, 60 * force, dt); q > 0; q--) {
      float an = frand() * 2 * PI, o = 0.3f + frand() * 1.6f;
      ember(x0, y0, z0, cosf(an) * o, 4.6f + 3.4f * frand(), sinf(an) * o, 1.6f + 0.5f * frand(), 0.20f + 0.26f * frand());
    }
    for (int q = some(6, 6 * force, dt); q > 0; q--) fx_flame(x0 + (frand() - 0.5f) * 0.9f, y0 - 0.35f, z0 + (frand() - 0.5f) * 0.9f, 2.2f, 0.7f);
    for (int q = some(7, 2.6f * force, dt); q > 0; q--) {
      float an = frand() * 2 * PI, o = 1.0f + frand() * 1.9f;
      fling(x0, y0, z0, cosf(an) * o, 4.6f + 1.8f * frand(), sinf(an) * o, 0.13f + 0.16f * frand(), 1);
    }
  } else if (e >= pour && e < pour + 25)
    for (int q = some(4, 7, dt); q > 0; q--) fx_smoke(x0 + (frand() - 0.5f) * 0.7f, y0, z0 + (frand() - 0.5f) * 0.7f, 1.3f, 1.2f, 3.6f, 0.55f, 0.5f * (1 - (e - pour) / 25));
  /* the woods alight */
  static float beat;
  if ((beat += dt) < 0.11f) return;
  beat = 0;
  int fires = 0;
  for (int z = clampi(a->z - 28, 2, GS_W - 3); z <= clampi(a->z + 28, 2, GS_W - 3); z++)
    for (int x = clampi(a->x - 28, 2, GS_W - 3); x <= clampi(a->x + 28, 2, GS_W - 3); x++) {
      if (!g->fire[z][x]) continue;
      F.burnt[z][x] = 200;
      if (!seen((float)x, (float)z, 0) || ++fires > 60) continue;
      float px = (float)x + 0.4f + 0.2f * hash2(x, z * 3), pz = (float)z + 0.4f + 0.2f * hash2(x * 3, z), y = gv_ground(px, pz);
      if (y < 0.72f || g->w[z][x] > 0.02f) continue;
      if (frand() < 0.45f) fx_flame(px + (frand() - 0.5f) * 0.35f, y - 0.05f + frand() * 0.3f, pz + (frand() - 0.5f) * 0.35f, 1.1f + 0.6f * frand(), 0.75f);
      if (frand() < 0.07f) { cloud *c = add(px, y + 1.2f, pz, 0.4f, 1.1f, -0.3f, 3.0f, 0.7f, 2.4f, 0.13f, 0.125f, 0.12f, 0.7f); if (c) c->glow = 0.35f; }
    }
}
static void mire_fx(const gs_world *g, const gs_act *a, float dt) {
  float s = (float)gs_act_age(g, a) / GS_TPS;
  if (!seen((float)a->x, (float)a->z, 4)) return;
  for (int q = some(8, s < 3 ? 14 : 6, dt); q > 0; q--) {
    float an = frand() * 2 * PI, r = GS_POWER_R[GS_P_MIRE] * sqrtf(frand()) * (s < 0 ? 0.5f : 1), x = (float)a->x + cosf(an) * r, z = (float)a->z + sinf(an) * r;
    if (s > 0 && !g->mire[clampi((int)z, 0, GS_W - 1)][clampi((int)x, 0, GS_W - 1)]) continue;
    /* a pale mist that lies on it, and the mud heaving up in gouts as it comes */
    cloud *c = add(x, gv_ground(x, z) + 0.22f, z, 0.10f, 0.05f, -0.06f, 4.2f, 1.2f, 2.8f, 0.52f, 0.57f, 0.42f, s < 3 ? 0.34f : 0.13f);
    if (c) c->drag = 0, c->from = 0.35f;
    if (s > 1 && frand() < 0.7f) { /* a bubble, and its ring */
      float bx = x + frand() - 0.5f, bz = z + frand() - 0.5f;
      gv_ring(bx, gv_ground(bx, bz) + 0.03f, bz, 0.22f + 0.30f * frand(), 1.5f, 0.11f, 0.12f, 0.09f);
    }
    if (s < 3 && frand() < 0.6f) {
      cloud *m = add(x, gv_ground(x, z) + 0.1f, z, (frand() - 0.5f) * 0.5f, 1.4f + frand(), (frand() - 0.5f) * 0.5f, 0.7f, 0.16f, 0.26f, 0.10f, 0.085f, 0.05f, 1);
      if (m) m->fall = 5;
    }
  }
}

/* a burst of spray: drops thrown up that fall back, in a thin mist */
static void spray_at(float x, float y, float z, float vx, float vz, float k) {
  cloud *c = add(x, y, z, vx + (frand() - 0.5f) * 0.9f, 1.5f + 1.5f * frand() * k, vz + (frand() - 0.5f) * 0.9f, 0.75f + 0.45f * frand(), 0.45f + 0.25f * frand(), 1.25f + 0.7f * frand(), 0.84f, 0.89f, 0.88f, 0.50f);
  if (c) c->fall = 4.2f, c->drag = 0.3f, c->spray = true;
}
static void tears_frame(gs_world *g);
static int NTR;
static const gs_world *LASTW;
/* the water's edge as it comes in over the land: spray and foam */
static void tide_fx(const gs_world *g, float dt) {
  bool in = false;
  for (int i = 0; i < GS_ACTS; i++)
    if (g->act[i].on && g->act[i].power == GS_P_TIDE) in = gs_act_age(g, &g->act[i]) < GS_TIDE_RISE + 120;
  for (int q = some(9, in ? 700 : 120, dt) * 2; q > 0; q--) {
    float x = F.at[0] + OFF + (frand() - 0.5f) * F.see * 1.4f, z = F.at[2] + OFF + (frand() - 0.5f) * F.see * 1.4f;
    int tx = (int)x, tz = (int)z;
    if (tx < 2 || tz < 2 || tx > GS_W - 3 || tz > GS_W - 3 || g->w[tz][tx] < 0.02f || g->gr[tz][tx] < 0.7f) continue;
    float crest = fx_bore(g, tx, tz);
    if (crest > 0.35f) {
      if (frand() < 0.12f) spray_at(x, F.sea * UNIT + 0.25f, z, 0, 0, 0.6f); /* (a mist over the bore, not a field of white grit) */
      continue;
    }
  }
}

/* the tide's wave: a ridge of water along the whole of its front, its lip curling over: the front is a line drawn
 * through the times the wave came by (smoothed: the rules have it tile by tile), the ridge's section swept along it */
#define WAVE_P 13
#define WAVE_S 640 /* sections, at most */
/* the section: up the back, over the lip, down inside the curl, and out along the foot (forward, up, how white) */
static const float WP[WAVE_P][3] = { { -1.9f, -0.06f, 0.30f }, { -1.1f, 0.20f, 0.22f }, { -0.50f, 0.55f, 0.18f }, { -0.12f, 0.86f, 0.5f }, { 0.22f, 0.98f, 1 }, { 0.48f, 0.88f, 1 }, { 0.58f, 0.66f, 0.95f }, { 0.40f, 0.70f, 0.30f }, { 0.20f, 0.64f, 0.04f }, { 0.08f, 0.42f, 0 }, { 0.14f, 0.20f, 0.25f }, { 0.50f, 0.12f, 1 }, { 0.85f, -0.10f, 1 } };
static float soft_noise(float x, float z) {
  int ix = (int)floorf(x), iz = (int)floorf(z);
  float fx = x - (float)ix, fz = z - (float)iz;
  fx = fx * fx * (3 - 2 * fx), fz = fz * fz * (3 - 2 * fz);
  return (hash2(ix, iz) * (1 - fx) + hash2(ix + 1, iz) * fx) * (1 - fz) + (hash2(ix, iz + 1) * (1 - fx) + hash2(ix + 1, iz + 1) * fx) * fz;
}
static int WN;
/* a section at (x, z), going (dx, dz), so high */
static void wave_section(float x, float z, float dx, float dz, float h) {
  float *pos = t3_attribute_f32(F.wave_geo->attributes[T3_ATTR_POSITION]), *nor = t3_attribute_f32(F.wave_geo->attributes[T3_ATTR_NORMAL]), *wd = t3_attribute_f32(t3_geometry_get_named_attribute(F.wave_geo, "wd"));
  h *= 0.80f + 0.45f * soft_noise(x * 0.9f, z * 0.9f);
  float run = 0.12f * (soft_noise(x * 2.3f + 9, z * 2.3f) - 0.5f), y0 = F.sea * UNIT - 0.16f;
  for (int i = 0; i < WAVE_P; i++) {
    float f = (WP[i][0] + run) * (0.45f + 0.55f * h), u = WP[i][1] * h * 1.15f, *p = pos + (WN * WAVE_P + i) * 3, *n = nor + (WN * WAVE_P + i) * 3, *c = wd + (WN * WAVE_P + i) * 4;
    int a = i ? i - 1 : 0, b = i < WAVE_P - 1 ? i + 1 : i;
    float tf = WP[b][0] - WP[a][0], tu = (WP[b][1] - WP[a][1]) * 1.15f, l = sqrtf(tf * tf + tu * tu) + 1e-5f;
    p[0] = x + dx * f - OFF, p[1] = y0 + u, p[2] = z + dz * f - OFF;
    n[0] = -tu / l * dx, n[1] = tf / l, n[2] = -tu / l * dz;
    float lace = soft_noise(x * 3.1f + (float)i * 3.7f, z * 3.1f + F.time * 3) * 0.5f + soft_noise(x * 7.3f - z * 4.0f, z * 7.3f + (float)i * 1.9f - F.time * 4) * 0.5f, w = clampf(WP[i][2] * (lace * 1.5f + 0.05f), 0, 1); /* (its back is water, its lip white, softly broken: never streaked like snow on a ridge) */
    /* the sea's own water (gswater.mjs): how fast it runs is how white it is, how deep how dark */
    static const float DEEP[WAVE_P] = { 1.2f, 1.0f, 0.75f, 0.45f, 0.3f, 0.3f, 0.5f, 0.9f, 1.3f, 1.3f, 1.0f, 0.4f, 0.2f };
    float sp = 0.24f * fminf(1, 0.12f + w * 1.3f);
    /* (thin at its foot, in a ragged lace, and where its back runs out into the sea: no edge of it is cut with a knife) */
    c[0] = i == WAVE_P - 1 ? 0.45f * lace - 0.30f : i == WAVE_P - 2 ? 0.40f : i == 0 ? -0.10f : i == 1 ? 0.50f : 50 + 10 * w; /* (50 and more: the wave's own water, 50 clear to 60 broken white; gswater.mjs draws it as a body of water, its thickness DEEP) */
    c[1] = dx * sp, c[2] = dz * sp, c[3] = DEEP[i];
  }
  WN++;
}
static void wave_frame(const gs_world *g) {
  enum { W = 72 };
  static float T[W][W], S[W][W], L[W][W]; /* L: how much of the ground about is low enough for it, 0..1 */
  static uint16_t idx[WAVE_S * (WAVE_P - 1) * 6];
  WN = 0;
  int k = 0;
  const gs_act *a = NULL;
  for (int i = 0; i < GS_ACTS; i++)
    if (g->act[i].on && g->act[i].power == GS_P_TIDE) a = &g->act[i];
  float now = a ? (float)gs_act_age(g, a) : 0;
  if (a && now > 10 && now < GS_TIDE_RISE + 120) {
    int x0 = clampi((int)(F.at[0] + OFF) - W / 2, 2, GS_W - W - 2), z0 = clampi((int)(F.at[2] + OFF) - W / 2, 2, GS_W - W - 2);
    for (int z = 0; z < W; z++)
      for (int x = 0; x < W; x++) { int b = g->bore[z0 + z][x0 + x]; T[z][x] = b ? (float)b : now + 8; L[z][x] = g->gr[z0 + z][x0 + x] < GS_TIDE_H; }
    for (int pass = 0; pass < 2; pass++) {
      for (int z = 1; z < W - 1; z++)
        for (int x = 1; x < W - 1; x++) S[z][x] = L[z][x] * 0.25f + (L[z][x - 1] + L[z][x + 1] + L[z - 1][x] + L[z + 1][x]) * 0.125f + (L[z - 1][x - 1] + L[z - 1][x + 1] + L[z + 1][x - 1] + L[z + 1][x + 1]) * 0.0625f;
      for (int z = 1; z < W - 1; z++) memcpy(&L[z][1], &S[z][1], sizeof(float) * (W - 2));
    }
    for (int pass = 0; pass < 2; pass++) {
      for (int z = 1; z < W - 1; z++)
        for (int x = 1; x < W - 1; x++) S[z][x] = T[z][x] * 0.25f + (T[z][x - 1] + T[z][x + 1] + T[z - 1][x] + T[z + 1][x]) * 0.125f + (T[z - 1][x - 1] + T[z - 1][x + 1] + T[z + 1][x - 1] + T[z + 1][x + 1]) * 0.0625f;
      for (int z = 1; z < W - 1; z++) memcpy(&T[z][1], &S[z][1], sizeof(float) * (W - 2));
    }
    const float iso = now - 2;
    for (int z = 2; z < W - 3; z++)
      for (int x = 2; x < W - 3; x++) {
        float v[4] = { T[z][x], T[z][x + 1], T[z + 1][x + 1], T[z + 1][x] }, ex[4], ez[4];
        int n = 0;
        static const int CX[4] = { 0, 1, 1, 0 }, CZ[4] = { 0, 0, 1, 1 };
        for (int e = 0; e < 4; e++) {
          float p = v[e], q = v[(e + 1) & 3];
          if ((p < iso) == (q < iso)) continue;
          float t = (iso - p) / (q - p);
          ex[n] = (float)x + (float)CX[e] + t * (float)(CX[(e + 1) & 3] - CX[e]), ez[n] = (float)z + (float)CZ[e] + t * (float)(CZ[(e + 1) & 3] - CZ[e]), n++;
        }
        if (n != 2 || !seen((float)(x0 + x), (float)(z0 + z), 0)) continue;
        float hh[2], gx[2], gz[2];
        for (int e = 0; e < 2; e++) {
          int ix = clampi((int)ex[e], 1, W - 3), iz = clampi((int)ez[e], 1, W - 3);
          float fx = ex[e] - (float)ix, fz = ez[e] - (float)iz;
#define GRAD(X, Z_, dx, dz) ((T[(Z_) + (dz)][(X) + (dx)] - T[(Z_) - (dz)][(X) - (dx)]) * 0.5f)
#define LERP2(dx, dz) ((GRAD(ix, iz, dx, dz) * (1 - fx) + GRAD(ix + 1, iz, dx, dz) * fx) * (1 - fz) + (GRAD(ix, iz + 1, dx, dz) * (1 - fx) + GRAD(ix + 1, iz + 1, dx, dz) * fx) * fz)
          gx[e] = LERP2(1, 0), gz[e] = LERP2(0, 1);
          float l = sqrtf(gx[e] * gx[e] + gz[e] * gz[e]) + 1e-4f;
          gx[e] /= l, gz[e] /= l;
          /* only where it truly goes by: not along a bank it has come up against */
          float qx = fminf(W - 2.01f, fmaxf(0, ex[e] + gx[e])), qz = fminf(W - 2.01f, fmaxf(0, ez[e] + gz[e]));
          int jx = (int)qx, jz = (int)qz;
          qx -= (float)jx, qz -= (float)jz;
          float on = (L[jz][jx] * (1 - qx) + L[jz][jx + 1] * qx) * (1 - qz) + (L[jz + 1][jx] * (1 - qx) + L[jz + 1][jx + 1] * qx) * qz, k_ = clampf((on - 0.30f) / 0.55f, 0, 1);
          hh[e] = fminf(1, iso / 40) * k_ * k_ * (3 - 2 * k_); /* (and it sinks away into the sea there, in no points) */
        }
        if (hh[0] < 0.03f && hh[1] < 0.03f) continue;
        for (int q = 0; q < 3 && WN + 2 < WAVE_S; q++) {
          for (int e = 0; e < 2; e++) {
            float t = ((float)q + (float)e) / 3, dx = gx[0] + (gx[1] - gx[0]) * t, dz = gz[0] + (gz[1] - gz[0]) * t, l = sqrtf(dx * dx + dz * dz) + 1e-4f;
            wave_section((float)x0 + 0.5f + ex[0] + (ex[1] - ex[0]) * t, (float)z0 + 0.5f + ez[0] + (ez[1] - ez[0]) * t, dx / l, dz / l, hh[0] + (hh[1] - hh[0]) * t);
          }
          /* which way round the strip faces: its sections' order across the way it goes */
          float sx = ex[1] - ex[0], sz = ez[1] - ez[0];
          bool flip = sx * gz[0] - sz * gx[0] < 0;
          int A = (WN - 2) * WAVE_P, B = (WN - 1) * WAVE_P;
          if (flip) { int t = A; A = B, B = t; }
          for (int i = 0; i + 1 < WAVE_P; i++) idx[k++] = (uint16_t)(A + i), idx[k++] = (uint16_t)(A + i + 1), idx[k++] = (uint16_t)(B + i), idx[k++] = (uint16_t)(B + i), idx[k++] = (uint16_t)(A + i + 1), idx[k++] = (uint16_t)(B + i + 1);
          if (frand() < 0.025f) { /* (a few: the wave runs hundreds of sections) */
            float px = (float)x0 + 0.5f + ex[0] + gx[0] * 0.4f, pz = (float)z0 + 0.5f + ez[0] + gz[0] * 0.4f;
            spray_at(px, F.sea * UNIT + 0.7f * hh[0], pz, gx[0] * 1.8f, gz[0] * 1.8f, 1);
          }
        }
      }
  }
  F.wave->base.visible = WN > 0;
  if (!WN) return;
  t3_attribute *ia = F.wave_geo->index;
  memcpy(ia->array, idx, sizeof(uint16_t) * (size_t)k);
  t3_attribute_add_update_range(ia, 0, k), ia->version++;
  F.wave_geo->draw_start = 0, F.wave_geo->draw_count = k;
  for (int q = 0; q < 3; q++) {
    t3_attribute *at = q == 2 ? t3_geometry_get_named_attribute(F.wave_geo, "wd") : F.wave_geo->attributes[q ? T3_ATTR_NORMAL : T3_ATTR_POSITION];
    t3_attribute_add_update_range(at, 0, WN * WAVE_P), at->version++;
  }
}
/* the Groundswell: the sea boils over where it will come up; then the hill bursts out of it, shedding water and earth */
static void swell_fx(const gs_world *g, float dt) {
  if (!seen(GS_MID, GS_MID, 40)) return;
  int left = gs_seconds_left(g);
  if (g->phase == GS_OMEN && left < 30) {
    float k = 1 - (float)left / 30;
    for (int q = some(10, 50 + 160 * k, dt); q > 0; q--) {
      float a = frand() * 2 * PI, r = (2 + 9 * k) * sqrtf(frand()), x = GS_MID + cosf(a) * r, z = GS_MID + sinf(a) * r, y = shown(x, z);
      bool wet = gv_ground(x, z) < GS_SEA * UNIT;
      if (wet) {
        if (frand() < 0.75f) continue; /* (the water itself boils: view.c) */
        if (frand() < 0.3f) gv_ring(x, y + 0.03f, z, 0.4f + 0.5f * frand(), 1.2f, 0.22f, 0.28f, 0.28f);
      } else dust(x, z, 0.7f, 0.5f, 0.6f, 1.4f, 0.5f);
    }
  }
  if (g->phase == GS_RISING) {
    float R = (float)((int32_t)g->tick - g->phase_t) / (float)((GS_T_CLASH - GS_T_RISE) * GS_TPS) * 110.0f;
    /* gold runs up the light */
    for (int q = some(12, 40, dt); q > 0; q--) ember(GS_MID + (frand() - 0.5f) * 1.6f, gv_ground(GS_MID, GS_MID) + 0.3f, GS_MID + (frand() - 0.5f) * 1.6f, 0, 5 + 4 * frand(), 0, 1.6f, 0.16f);
    for (int q = some(10, fminf(240, 30 + R * 9), dt); q > 0; q--) {
      float a = frand() * 2 * PI, r = fmaxf(1.0f, R - frand() * 3.0f), x = GS_MID + cosf(a) * r, z = GS_MID + sinf(a) * r;
      r = fminf(r, 34), x = GS_MID + cosf(a) * r, z = GS_MID + sinf(a) * r;
      while (r > 2 && (gv_ground(x, z) < (GS_SEA + 0.1f) * UNIT || x < 3 || z < 3 || x > GS_W - 3 || z > GS_W - 3 || g->rise[(int)z][(int)x] < 1)) r -= 0.7f, x = GS_MID + cosf(a) * r, z = GS_MID + sinf(a) * r; /* (all about its foot) */
      if (r <= 2 && R > 8) continue;
      if (R < 34) F.burnt[clampi((int)z, 0, GS_W - 1)][clampi((int)x, 0, GS_W - 1)] = 60; /* raw earth, till the turf takes */
      float y = gv_ground(x, z);
      if (y < (GS_SEA + 1.2f) * UNIT && frand() < 0.6f) { /* the sea pouring off it */
        if (frand() < 0.3f) gv_ring(x, GS_SEA * UNIT + 0.04f, z, 0.6f + frand(), 1.3f, 0.35f, 0.40f, 0.40f);
      } else {
        dust(x, z, 0.8f, 1.1f, 0.8f + 0.7f * frand(), 2.0f, 0.55f);
        if (frand() < 0.5f) fling(x, y + 0.3f, z, cosf(a) * (1 + frand()), 2.2f + 3.0f * frand(), sinf(a) * (1 + frand()), 0.14f + 0.62f * frand() * frand(), 0); /* (rock shouldered up) */
      }
    }
  }
}
/* ── the ground's own movement ───────────────────────────────────────── */
int fx_moving(const gs_world *g, fx_spot *out, int cap) {
  int n = 0;
  LASTW = g;
  tears_frame((gs_world *)g);
  F.nhv = 0;
  for (int i = 0; i < GS_ACTS && n < cap; i++) {
    const gs_act *a = &g->act[i];
    if (!a->on || (a->power != GS_P_QUAKE && a->power != GS_P_MOUNT)) continue;
    float s = (float)gs_act_age(g, a) / GS_TPS, om = (float)GS_POWER_OMEN[a->power] / GS_TPS, T = (float)(a->power == GS_P_QUAKE ? GS_QUAKE_T : GS_MOUNT_T) / GS_TPS;
    if (s > T + 1.2f) continue;
    float amp = s < 0 ? 0.022f * (1 + s / om) + 0.004f : s < T ? 0.034f : 0.034f * (1 - (s - T) / 1.2f);
    if (a->power == GS_P_MOUNT) amp *= 0.6f;
    F.hv[F.nhv].x = (float)a->x, F.hv[F.nhv].z = (float)a->z, F.hv[F.nhv].amp = amp, F.hv[F.nhv].r = 8.5f, F.nhv++;
    out[n++] = (fx_spot){ (float)a->x, (float)a->z, 8.5f };
  }
  return n;
}
float fx_heave(float x, float z) {
  float h = 0;
  for (int i = 0; i < F.nhv; i++) {
    float dx = x - F.hv[i].x, dz = z - F.hv[i].z, d = sqrtf(dx * dx + dz * dz), k = 1 - d / F.hv[i].r;
    if (k <= 0) continue;
    h += sinf(d * 2.1f - F.time * 15.0f + dx * 0.7f) * F.hv[i].amp * fminf(1, k * 2.5f);
  }
  return h;
}
float fx_rumble(const gs_world *g, float x, float z) {
  float most = 0;
  for (int i = 0; i < GS_ACTS; i++) {
    const gs_act *a = &g->act[i];
    if (!a->on) continue;
    float s = (float)gs_act_age(g, a) / GS_TPS, dx = x - (float)a->x, dz = z - (float)a->z, near = clampf(1.6f - sqrtf(dx * dx + dz * dz) / 14.0f, 0, 1), k = 0;
    if (a->power == GS_P_QUAKE) k = s < 0 ? 0.25f : s < (float)GS_QUAKE_T / GS_TPS ? 1 : 0;
    if (a->power == GS_P_MOUNT) k = s < 0 ? 0.2f : s < (float)GS_MOUNT_T / GS_TPS ? 0.8f : s < (float)(GS_MOUNT_T + GS_POUR_T) / GS_TPS ? 0.3f : 0;
    if (a->power == GS_P_CALL) near = 1, k = s > 0 && s < 4 ? 0.5f : 0;
    if (a->power == GS_P_TIDE) near = 1, k = s > 0 && s < (float)GS_TIDE_RISE / GS_TPS ? 0.35f : 0;
    most = fmaxf(most, k * near);
  }
  if (g->phase == GS_RISING) most = fmaxf(most, 0.7f);
  return most;
}
float fx_sink(const gs_settle *s, float tall) {
  float k = clampf((float)s->sink / (10.0f * GS_TPS), 0, 1);
  return k * k * (3 - 2 * k) * tall * 0.62f;
}

/* the tears themselves: a deep crack in the shown ground along each landbreak's line, wherever its rubble still lies */
#define TEARS 8
#define BRANCHES 12
#define BSEG 5
typedef struct { float at, x[BSEG + 1], z[BSEG + 1]; } branch;
static struct { gs_act a; float k; branch b[BRANCHES]; } TR[TEARS];
static int NTR;
static const gs_world *LASTW;
static void branches_of(const gs_act *a, branch *out) {
  float ca = cosf(a->ang), sa = sinf(a->ang), p = (float)(a->seed & 255) * 0.11f;
  for (int k = 0; k < BRANCHES; k++) {
    float u = ((float)k + 0.2f + 0.6f * hash2(k, (int)a->seed & 1023)) / BRANCHES * 13.0f - 6.5f, side = k & 1 ? -1 : 1, v0 = sinf(u * 0.62f + p) * 1.25f + sinf(u * 1.9f + p * 2.3f) * 0.45f + side * 0.3f;
    float way = atan2f(ca, -sa) + (side < 0 ? PI : 0) + (hash2(k, 5) - 0.5f) * 1.2f, len = (2.4f + 3.0f * hash2(k * 3, (int)a->seed & 255)) * (1 - fabsf(u) / 11.0f) / BSEG;
    out[k].at = fabsf(u) / 8.0f * 0.62f;
    out[k].x[0] = (float)a->x + u * ca - v0 * sa, out[k].z[0] = (float)a->z + u * sa + v0 * ca;
    for (int q = 1; q <= BSEG; q++) out[k].x[q] = out[k].x[q - 1] + cosf(way) * len, out[k].z[q] = out[k].z[q - 1] + sinf(way) * len, way += (hash2(k * 31 + q, (int)a->seed & 255) - 0.5f) * 1.5f;
  }
}
/* the mountains that have risen */
static struct { gs_act a; float k; } MT[TEARS];
static int NMT;
float fx_cone(float x, float z) {
  float h = 0;
  for (int i = 0; i < NMT; i++) {
    float dx = x - (float)MT[i].a.x, dz = z - (float)MT[i].a.z, d = sqrtf(dx * dx + dz * dz), p = 1 - d / 8.2f;
    if (p <= 0) continue;
    float an = atan2f(dz, dx), s = (float)(MT[i].a.seed & 63), off = gs_river(&MT[i].a, x, z);
    float y = 5.2f * powf(p, 1.55f) + (sinf(an * 7 + s + sinf(d * 1.3f) * 0.5f) * 0.34f + sinf(an * 13 + s * 2 + d) * 0.16f) * p * fminf(1, d * 0.5f) - 0.75f * expf(-off * off * 1.6f) * fminf(1, p * 3) * fminf(1, d * 0.6f);
    if (d < 1.7f) y -= 2.3f * (1 - d * d / 2.89f); /* the crater */
    h += y * MT[i].k;
  }
  return h;
}
float fx_bore(const gs_world *g, int x, int z) {
  if (x < 0 || z < 0 || x >= GS_W || z >= GS_W || !g->bore[z][x]) return 0;
  for (int i = 0; i < GS_ACTS; i++)
    if (g->act[i].on && g->act[i].power == GS_P_TIDE) {
      float t = (float)(gs_act_age(g, &g->act[i]) - g->bore[z][x]) / GS_TPS;
      return t < 0 || g->bore[z][x] < 2 ? 0 : expf(-t * 3.4f) * fminf(1, t * 8 + 0.4f);
    }
  return 0;
}
float fx_shaft(float *x, float *z) {
  *x = F.shaft_x, *z = F.shaft_z;
  return F.shaft_t > 0 ? fminf(1, sinf(F.shaft_t / 3.2f * PI) * 1.4f) : 0;
}
float fx_rocky(const gs_world *g, float x, float z) {
  x -= 0.5f, z -= 0.5f;
  int ix = clampi((int)floorf(x), 0, GS_W - 2), iz = clampi((int)floorf(z), 0, GS_W - 2);
  if (g->rock[iz][ix] != 2 && g->rock[iz][ix + 1] != 2 && g->rock[iz + 1][ix] != 2 && g->rock[iz + 1][ix + 1] != 2) return 0;
  float fx = clampf(x - (float)ix, 0, 1), fz = clampf(z - (float)iz, 0, 1);
  return ((g->rock[iz][ix] == 2) * (1 - fx) + (g->rock[iz][ix + 1] == 2) * fx) * (1 - fz) + ((g->rock[iz + 1][ix] == 2) * (1 - fx) + (g->rock[iz + 1][ix + 1] == 2) * fx) * fz;
}
float fx_carve(const gs_world *g, float x, float z) {
  float most = 0;
  for (int i = 0; i < NTR; i++) {
    float u, v, dx = x - (float)TR[i].a.x, dz = z - (float)TR[i].a.z;
    if (dx * dx + dz * dz > 70) continue;
    gs_tear(&TR[i].a, x, z, &u, &v);
    v += sinf(u * 4.7f + (float)(TR[i].a.seed & 31)) * 0.16f;
    float au = fabsf(u), open = clampf((TR[i].k - au / 8.0f * 0.62f) * 4, 0, 1) * clampf((7.4f - au) * 0.5f, 0, 1), w = 0.62f * open + 0.02f;
    if (open <= 0 || fabsf(v) > w) continue;
    int tx = clampi((int)x, 0, GS_W - 1), tz = clampi((int)z, 0, GS_W - 1);
    if (!g) g = LASTW;
    if (!g || g->rock[tz][tx] != 1 || g->occ[tz][tx]) continue;
    float d = (1 - fabsf(v) / w);
    d = 1.75f * open * fminf(1, d * 1.8f);
    if (d > most) most = d;
  }
  /* and the cracks that run out from it */
  for (int i = 0; i < NTR; i++) {
    float dx = x - (float)TR[i].a.x, dz = z - (float)TR[i].a.z;
    if (dx * dx + dz * dz > 90) continue;
    if (!g) g = LASTW;
    int tx = clampi((int)x, 0, GS_W - 1), tz = clampi((int)z, 0, GS_W - 1);
    if (g->occ[tz][tx] || g->claim[tz][tx] || g->w[tz][tx] > 0.02f) continue;
    for (int k = 0; k < BRANCHES; k++) {
      const branch *b = &TR[i].b[k];
      float open = clampf((TR[i].k - b->at) * 3.0f, 0, 1);
      if (open <= 0 || (x - b->x[2]) * (x - b->x[2]) + (z - b->z[2]) * (z - b->z[2]) > 16) continue;
      for (int q = 0; q < BSEG; q++) {
        float ax = b->x[q], az = b->z[q], ex = b->x[q + 1] - ax, ez = b->z[q + 1] - az, t = clampf(((x - ax) * ex + (z - az) * ez) / (ex * ex + ez * ez + 1e-6f), 0, 1);
        float far = ((float)q + t) / BSEG, w = 0.30f * (1 - 0.75f * far) * clampf((open - far) * 4, 0, 1), px = x - ax - ex * t, pz = z - az - ez * t, dd = px * px + pz * pz;
        if (w < 0.06f || dd > w * w) continue;
        float d = 0.95f * (1 - far * 0.6f) * fminf(1, (1 - sqrtf(dd) / w) * 2.2f);
        if (d > most) most = d;
      }
    }
  }
  return most;
}
/* the tears to know of; the ground under one that is opening is to be looked at again (its chunks are marked) */
static void tears_frame(gs_world *g) {
  for (int i = 0; i < GS_ACTS; i++) {
    const gs_act *a = &g->act[i];
    if (!a->on || a->power != GS_P_MOUNT || gs_act_age(g, a) <= 0) continue;
    int at = -1;
    for (int k = 0; k < NMT; k++)
      if (MT[k].a.t == a->t && MT[k].a.seed == a->seed) at = k;
    if (at < 0) {
      if (NMT == TEARS) memmove(MT, MT + 1, sizeof MT[0] * (TEARS - 1)), NMT--;
      at = NMT++, MT[at].a = *a;
    }
    float t = clampf((float)gs_act_age(g, a) / (float)GS_MOUNT_T, 0, 1);
    float was = MT[at].k;
    MT[at].k = t * t * (3 - 2 * t);
    if (was < 1 && (g->tick % 6 == 0 || MT[at].k >= 1)) /* the shown cone goes up with it */
      for (int z = clampi((a->z - 11) / GS_CHUNK, 0, GS_CHUNKS - 1); z <= clampi((a->z + 11) / GS_CHUNK, 0, GS_CHUNKS - 1); z++)
        for (int x = clampi((a->x - 11) / GS_CHUNK, 0, GS_CHUNKS - 1); x <= clampi((a->x + 11) / GS_CHUNK, 0, GS_CHUNKS - 1); x++) g->land_dirty[z][x] = 1;
  }
  for (int i = 0; i < GS_ACTS; i++) {
    const gs_act *a = &g->act[i];
    if (!a->on || a->power != GS_P_QUAKE || gs_act_age(g, a) <= 0) continue;
    int at = -1;
    for (int k = 0; k < NTR; k++)
      if (TR[k].a.t == a->t && TR[k].a.seed == a->seed) at = k;
    if (at < 0) {
      if (NTR == TEARS) memmove(TR, TR + 1, sizeof TR[0] * (TEARS - 1)), NTR--;
      at = NTR++, TR[at].a = *a, TR[at].k = 0;
      branches_of(a, TR[at].b);
    }
    float was = TR[at].k;
    TR[at].k = (float)gs_act_age(g, a) / (float)GS_QUAKE_T;
    if (was >= 1.2f || g->tick % 4) continue;
    for (int z = clampi((a->z - 9) / GS_CHUNK, 0, GS_CHUNKS - 1); z <= clampi((a->z + 9) / GS_CHUNK, 0, GS_CHUNKS - 1); z++)
      for (int x = clampi((a->x - 9) / GS_CHUNK, 0, GS_CHUNKS - 1); x <= clampi((a->x + 9) / GS_CHUNK, 0, GS_CHUNKS - 1); x++) g->land_dirty[z][x] = 1;
  }
}

/* ── the ground's paint ──────────────────────────────────────────────── */
bool fx_paint(const gs_world *g, uint8_t *px, bool first) {
  bool changed = false;
  static int beat;
  bool fade = ++beat % 12 == 0;
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) {
      uint8_t *p = px + (z * GS_W + x) * 4;
      if (fade && F.burnt[z][x]) F.burnt[z][x]--;
      if (g->claim[z][x] && F.burnt[z][x] > 8) F.burnt[z][x] -= 2;
      int want[2] = { g->rock[z][x] == 2 ? 255 : F.burnt[z][x], g->mire[z][x] ? 255 : 0 };
      for (int k = 0; k < 2; k++) {
        int d = want[k] - (int)p[2 + k];
        if (!d) continue;
        changed = true;
        p[2 + k] = first ? (uint8_t)want[k] : (uint8_t)((int)p[2 + k] + (d > 12 ? 12 : d < -8 ? -8 : d));
      }
    }
  return changed;
}

/* ── the frame ───────────────────────────────────────────────────────── */
static float KEY[CLOUDS];
static int by_far(const void *a, const void *b) {
  float x = KEY[*(const int16_t *)a], y = KEY[*(const int16_t *)b];
  return x < y ? 1 : x > y ? -1 : 0;
}
static void clouds_frame(float yaw, float pitch, float dt) {
  static int16_t order[CLOUDS];
  float fwd[3] = { -sinf(yaw) * cosf(pitch), -sinf(pitch), -cosf(yaw) * cosf(pitch) };
  for (int i = 0; i < F.n;) {
    cloud *c = &F.c[i];
    c->t += dt;
    if (c->t >= c->life) { F.c[i] = F.c[--F.n]; continue; }
    float k = 1 - fminf(1, c->drag * dt);
    float wx = 0.35f * (1 + c->wind), wz = -0.25f * (1 + c->wind);
    c->vx = (c->vx - wx) * k + wx, c->vy *= k, c->vz = (c->vz - wz) * k + wz; /* (toward the wind's own pace) */
    c->vy -= c->fall * dt;
    c->x += c->vx * dt, c->y += c->vy * dt, c->z += c->vz * dt;
    KEY[i] = (c->x - OFF) * fwd[0] + c->y * fwd[1] + (c->z - OFF) * fwd[2];
    i++;
  }
  for (int i = 0; i < F.n; i++) order[i] = (int16_t)i;
  qsort(order, (size_t)F.n, sizeof order[0], by_far);
  t3_quat bq = t3_quat_from_euler((t3_euler){ -pitch, yaw, 0, T3_YXZ });
  float *fx = t3_attribute_f32(F.fxa), *tn = t3_attribute_f32(F.tint);
  for (int i = 0; i < F.n; i++) {
    const cloud *c = &F.c[order[i]];
    float spin = c->flame > 0 ? 0 : (c->seed - 0.5f) * 6.2f + (c->seed - 0.4f) * c->t * 0.12f; /* (no two the same way up) */
    t3_quat tq = spin ? t3_quat_multiply(bq, t3_quat_from_euler((t3_euler){ 0, 0, spin, 0 })) : bq;
    float u = c->t / c->life, s = c->s0 + (c->s1 - c->s0) * (1 - (1 - u) * (1 - u));
    float near_ = s * 0.9f; /* (a little toward the eye: the land behind does not cut it straight) */
    put(F.clouds, i, c->x - fwd[0] * near_, c->y - fwd[1] * near_, c->z - fwd[2] * near_, tq, s, c->flame > 0 && c->fall == 0 ? s * 1.5f : s, s, rgb(1, 1, 1));
    tn[i * 3] = c->r, tn[i * 3 + 1] = c->g, tn[i * 3 + 2] = c->b;
    /* in softly, out slowly: nothing flashes */
    float in = fminf(1, c->t / (c->flame > 0 ? 0.16f : 0.22f)), out = fminf(1, (1 - u) * (c->flame > 0 ? 2.2f : 2.0f));
    fx[i * 4] = (c->from + (1 - c->from) * u) * 15, fx[i * 4 + 1] = c->cover * in * out, fx[i * 4 + 2] = c->spray ? 2 : c->flame, fx[i * 4 + 3] = c->spray ? c->seed : c->flame > 0 ? (c->fall > 0 ? 3 : c->seed) : c->glow * fmaxf(0, 1 - u * 1.7f);
  }
  F.clouds->count = F.n;
  upload(F.clouds);
  if (F.n) t3_attribute_add_update_range(F.fxa, 0, F.n), F.fxa->version++, t3_attribute_add_update_range(F.tint, 0, F.n), F.tint->version++;
}
int fx_count(void) { return F.n; }
float fx_pall(void) {
  float s = 0;
  for (int i = 0; i < F.n; i++) s += F.c[i].flame > 0 ? 0 : F.c[i].cover * (F.c[i].s0 + F.c[i].s1) * 0.5f;
  return clampf((s - 8) / 45, 0, 1);
}

void fx_events(const gs_world *g) {
  for (int i = 0; i < g->nev; i++) {
    const gs_event *e = &g->ev[i];
    float x = (float)e->x + 0.5f, z = (float)e->z + 0.5f;
    switch (e->kind) {
    case GS_EV_STEAM: {
      cloud *c = add(x + frand() - 0.5f, GS_SEA * UNIT + 0.3f, z + frand() - 0.5f, 0.3f, 1.5f + frand(), -0.2f, 2.8f, 0.9f, 2.6f, 0.95f, 0.96f, 1.0f, 0.85f);
      if (c) c->drag = 0.5f;
      break;
    }
    case GS_EV_SWALLOW:
      for (int k = 0; k < 5; k++) { cloud *c = add(x, gv_ground(x, z) + 0.15f, z, (frand() - 0.5f) * 0.8f, 1.0f + frand(), (frand() - 0.5f) * 0.8f, 0.8f, 0.14f, 0.3f, 0.10f, 0.085f, 0.05f, 1); if (c) c->fall = 4; }
      break;
    case GS_EV_SCORCH:
      for (int k = 0; k < 4; k++) fx_smoke(x, gv_ground(x, z) + 0.3f, z, 0.9f, 0.5f, 1.6f, 0.14f, 0.8f);
      break;
    case GS_EV_HERO:
      /* chosen: a shaft of light comes down on it, and sparks run up */
      for (int k = 0; k < 60; k++) { float a = (float)k / 10 * 2 * PI, r = 0.4f + 0.5f * frand(); ember(x + cosf(a) * r, gv_ground(x, z) + 0.2f, z + sinf(a) * r, -sinf(a) * 0.9f, 2.2f + 3.0f * frand(), cosf(a) * 0.9f, 1.4f + 0.8f * frand(), 0.14f + 0.10f * frand()); }
      F.shaft_x = x, F.shaft_z = z, F.shaft_t = 3.2f;
      break;
    default: break;
    }
  }
}
/* a square of the world, in mark colours, for a power about to be cast (ui->power) or on its way */
static void marks_frame(const gs_world *g, const gv_ui *ui) {
  F.mv = F.cv = 0;
  float pulse = 0.75f + 0.25f * sinf(F.time * 3.2f);
  static const t3_color TINT[GS_POWERS] = { { 1.0f, 0.62f, 0.22f }, { 0.45f, 0.80f, 0.22f }, { 1.0f, 0.82f, 0.3f }, { 1.0f, 0.30f, 0.06f }, { 0.25f, 0.62f, 1.0f }, { 1.0f, 0.82f, 0.3f } };
  for (int i = 0; i < GS_ACTS; i++) {
    const gs_act *a = &g->act[i];
    if (!a->on) continue;
    float s = (float)gs_act_age(g, a) / GS_TPS;
    /* the warning: a ring that draws in on the place as the time runs out */
    float R = GS_POWER_R[a->power];
    if (R <= 0 || s > 0) continue;
    float om = (float)GS_POWER_OMEN[a->power] / GS_TPS, k = -s / om;
    t3_color c = a->f ? rgb(1.0f, 0.10f, 0.04f) : TINT[a->power];
    c = rgb(c.r * pulse, c.g * pulse, c.b * pulse);
    ring_on((float)a->x, (float)a->z, R, 0.07f, c, 0, 0);
    ring_on((float)a->x, (float)a->z, R * fmaxf(0.06f, k), 0.05f, c, 0, 0);
  }
  if (F.shaft_t > 0) {
    float k = sinf(F.shaft_t / 3.2f * PI);
    for (int q = 0; q < 3; q++) ring_on(F.shaft_x, F.shaft_z, 0.5f + (1 - fmodf(F.shaft_t * 0.8f + (float)q / 3, 1)) * 2.4f, 0.05f, rgb(1.0f * k, 0.75f * k, 0.25f * k), 0, 0);
  }
  for (int i = 0; i < g->nwk; i++)
    if (g->wk[i].alive && g->wk[i].hero && seen(g->wk[i].x, g->wk[i].z, 0)) {
      t3_color c = g->wk[i].faction ? rgb(1.0f, 0.16f, 0.05f) : rgb(1.0f, 0.72f, 0.20f);
      ring_on(g->wk[i].x, g->wk[i].z, 0.75f, 0.045f, rgb(c.r * pulse, c.g * pulse, c.b * pulse), 0, 0);
      ring_on(g->wk[i].x, g->wk[i].z, 1.0f, 0.025f, rgb(c.r * 0.5f, c.g * 0.5f, c.b * 0.5f), F.time * 0.8f, 6);
    }
  if (ui->omen) { /* the rival's hand gathers it there */
    t3_color c = rgb(1.0f * pulse, 0.10f * pulse, 0.04f * pulse);
    float R = fmaxf(1.5f, GS_POWER_R[ui->omen_power]);
    ring_on(ui->omen_x, ui->omen_z, R, 0.07f, c, F.time * 0.25f, 14);
    ring_on(ui->omen_x, ui->omen_z, R * (1 - 0.94f * ui->omen_k), 0.05f, c, 0, 0);
  }
  if (ui->power >= 0 && ui->cursor) {
    t3_color c = ui->power_ok ? TINT[ui->power] : rgb(0.45f, 0.45f, 0.5f);
    c = rgb(c.r * pulse, c.g * pulse, c.b * pulse);
    float R = GS_POWER_R[ui->power];
    if (R > 0) {
      ring_on(ui->cur_x, ui->cur_z, R, 0.08f, c, 0, 0);
      ring_on(ui->cur_x, ui->cur_z, R * 0.55f, 0.045f, rgb(c.r * 0.6f, c.g * 0.6f, c.b * 0.6f), F.time * 0.3f, 10);
    }
  }
  F.tide->base.visible = ui->power == GS_P_TIDE || (ui->omen && ui->omen_power == GS_P_TIDE);
  flush(F.marks, F.mark_geo, F.mv), flush(F.cracks, F.crack_geo, F.cv);
}
void fx_frame(const gs_world *g, const gv_ui *ui, const float at[3], float r, float yaw, float pitch, float dt) {
  F.time += dt, F.see = r, F.sea = g->sea;
  { /* a tide runs brown with the land it has been over, and is a while clearing */
    float t = fx_tide(g);
    F.silt += (t - F.silt) * fminf(1, dt * (t > F.silt ? 0.9f : 0.12f));
    const float *w = gl_water(); /* (the world's own water, under the silt) */
    float k = fminf(1, F.silt * 1.15f), sh[4] = { w[0] + (0.10f - w[0]) * k, w[1] + (0.085f - w[1]) * k, w[2] + (0.045f - w[2]) * k, w[3] * (1 - k) };
    cw_surface_set_global("gswater", "shallow", sh, 4);
    if (t > 0.02f) tide_fx(g, dt);
  }
  memcpy(F.at, at, sizeof F.at);
  cw_surface_set_global("gssmoke", "time", &F.time, 1), cw_surface_set_global("gslava", "time", &F.time, 1);
  for (int i = 0; i < GS_ACTS; i++) {
    const gs_act *a = &g->act[i];
    if (!a->on || !seen((float)a->x, (float)a->z, 24)) continue;
    if (a->power == GS_P_QUAKE) quake_fx(g, a, dt);
    if (a->power == GS_P_MOUNT) mount_fx(g, a, dt);
    if (a->power == GS_P_MIRE) mire_fx(g, a, dt);
  }
  /* the champion goes in a drift of sparks */
  for (int i = 0; i < g->nwk; i++)
    if (g->wk[i].alive && g->wk[i].hero && seen(g->wk[i].x, g->wk[i].z, 0)) {
      float x = g->wk[i].x, z = g->wk[i].z;
      if (frand() < dt * 20) ember(x + (frand() - 0.5f) * 0.7f, gv_ground(x, z) + 0.2f + frand() * 1.2f, z + (frand() - 0.5f) * 0.7f, (frand() - 0.5f) * 0.4f, 1.6f + frand(), (frand() - 0.5f) * 0.4f, 1.1f, 0.13f);
      /* the ground burns where it has trodden */
      if (frand() < dt * 5) fx_flame(x + (frand() - 0.5f) * 0.5f, gv_ground(x, z) - 0.10f, z + (frand() - 0.5f) * 0.5f, 0.42f + 0.2f * frand(), 1.5f);
      F.burnt[clampi((int)z, 0, GS_W - 1)][clampi((int)x, 0, GS_W - 1)] = 110;
    }
  swell_fx(g, dt);
  if (F.shaft_t > 0) {
    F.shaft_t -= dt;
    for (int q = some(11, 60, dt); q > 0; q--) ember(F.shaft_x + (frand() - 0.5f) * 0.9f, gv_ground(F.shaft_x, F.shaft_z) + 4.5f + frand(), F.shaft_z + (frand() - 0.5f) * 0.9f, 0, -2.4f, 0, 1.2f, 0.16f);
  }
  lava_frame(g, dt);
  wave_frame(g);
  stones(dt);
  clouds_frame(yaw, pitch, dt);
  marks_frame(g, ui);
}
void fx_reset(void) {
  F.n = 0, F.nhv = 0, NTR = 0, NMT = 0;
  memset(F.st, 0, sizeof F.st), memset(F.LA, 0, sizeof F.LA), memset(F.HT, 0, sizeof F.HT), memset(F.burnt, 0, sizeof F.burnt), memset(F.owed, 0, sizeof F.owed);
}

/* ── start up ────────────────────────────────────────────────────────── */
static t3_geometry *quads(int nv) {
  t3_geometry *geo = t3_geometry_new();
  float *zero = calloc((size_t)nv * 3, sizeof(float));
  t3_geometry_set_attribute(geo, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
  t3_geometry_set_attribute(geo, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
  free(zero);
  uint16_t *idx = malloc(sizeof(uint16_t) * (size_t)nv / 4 * 6);
  int k = 0;
  for (int v = 0; v + 3 < nv; v += 4) idx[k++] = (uint16_t)v, idx[k++] = (uint16_t)(v + 1), idx[k++] = (uint16_t)(v + 2), idx[k++] = (uint16_t)(v + 2), idx[k++] = (uint16_t)(v + 1), idx[k++] = (uint16_t)(v + 3);
  t3_geometry_set_index(geo, t3_attribute_new(T3_UINT16, idx, k, 1));
  free(idx);
  return geo;
}
static cw_node holder(const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(F.root, n);
  return n;
}
static t3_mesh *mesh_of(const char *name, t3_geometry *geo, t3_material *mat, int order, bool shade) {
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = false, m->base.receive_shadow = shade, m->base.frustum_culled = false, m->base.render_order = order, m->base.visible = false;
  t3_object_add(cw_node3d_object(holder(name)), m);
  t3_release(m);
  return m;
}
static t3_instanced_mesh *inst(const char *name, t3_geometry *geo, t3_material *mat, int count, bool cast, int order) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(geo, mat, count);
  im->mesh.base.cast_shadow = cast, im->mesh.base.receive_shadow = cast, im->mesh.base.frustum_culled = false, im->mesh.base.render_order = order;
  for (int i = 0; i < count; i++) t3_instanced_mesh_set_color_at(im, i, rgb(1, 1, 1));
  im->count = 0;
  t3_object_add(cw_node3d_object(holder(name)), im);
  t3_release(im);
  return im;
}
void fx_init(cw_node root, t3_texture *noise, t3_geometry *rock, t3_material *rock_mat, t3_material *water) {
  memset(&F, 0, sizeof F);
  F.root = root, F.rng = 4711, F.see = 30;
  {
    static const cw_surface_param sp[] = { { "smoke", CW_SURFACE_TEXTURE }, { "noise", CW_SURFACE_TEXTURE }, { "time", CW_SURFACE_FLOAT } };
    cw_surface_register(&(cw_surface_desc){ .name = "gssmoke", .params = sp, .param_count = 3 });
    static const cw_surface_param lp[] = { { "noise", CW_SURFACE_TEXTURE }, { "rockc", CW_SURFACE_TEXTURE }, { "time", CW_SURFACE_FLOAT } };
    cw_surface_register(&(cw_surface_desc){ .name = "gslava", .params = lp, .param_count = 3 });
  }
  /* clouds */
  {
    t3_geometry *q = t3_plane_geometry_new(1, 1, 1, 1);
    float *zero = calloc(CLOUDS * 4, sizeof(float));
    F.fxa = t3_instanced_buffer_attribute_new(T3_FLOAT32, zero, CLOUDS, 4);
    F.tint = t3_instanced_buffer_attribute_new(T3_FLOAT32, zero, CLOUDS, 3);
    free(zero);
    t3_geometry_set_named_attribute(q, "fx", F.fxa), t3_geometry_set_named_attribute(q, "tint", F.tint);
    t3_material *m = t3_mesh_lambert_material_new(0xffffff);
    m->transparent = true, m->depth_write = false, m->blending = T3_CUSTOM_BLENDING;
    m->blend_src = T3_ONE_FACTOR, m->blend_dst = T3_ONE_MINUS_SRC_ALPHA_FACTOR;
    cw_surface_apply(m, "gssmoke");
    t3_texture *t = cw_res_texture(cw_res_load("tex/smoke.png", CW_RES_TEXTURE));
    if (t) cw_surface_set_texture(m, "gssmoke", "smoke", t);
    cw_surface_set_texture(m, "gssmoke", "noise", noise);
    F.clouds = inst("Clouds", q, m, CLOUDS, false, 6);
    t3_release(q);
  }
  {
    t3_geometry *w = quads(WAVE_S * WAVE_P);
    float *zero = calloc(WAVE_S * WAVE_P * 3, sizeof(float));
    t3_geometry_set_attribute(w, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, zero, WAVE_S * WAVE_P, 3));
    free(zero);
    zero = calloc(WAVE_S * WAVE_P * 4, sizeof(float));
    t3_geometry_set_named_attribute(w, "wd", t3_attribute_new(T3_FLOAT32, zero, WAVE_S * WAVE_P, 4));
    free(zero);
    uint16_t *none = calloc(WAVE_S * (WAVE_P - 1) * 6, sizeof(uint16_t));
    t3_geometry_set_index(w, t3_attribute_new(T3_UINT16, none, WAVE_S * (WAVE_P - 1) * 6, 1));
    free(none);
    F.wave_geo = w;
    F.wave = mesh_of("Wave", w, water, 1, false);
    t3_release(w);
  }
  F.stones = inst("Stones", rock, rock_mat, ROCKS, true, 0);
  {
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    F.bombs = inst("Bombs", rock, m, ROCKS, false, 0);
    t3_release(m);
  }
  /* the lava */
  {
    t3_geometry *geo = t3_geometry_new();
    int nv = LN * LN, k = 0;
    float *zero = calloc((size_t)nv * 4, sizeof(float));
    t3_geometry_set_attribute(geo, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
    t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
    t3_geometry_set_named_attribute(geo, "lv", t3_attribute_new(T3_FLOAT32, zero, nv, 4));
    free(zero);
    uint16_t *idx = malloc(sizeof(uint16_t) * (LN - 1) * (LN - 1) * 6);
    for (int j = 0; j + 1 < LN; j++)
      for (int i = 0; i + 1 < LN; i++) {
        uint16_t a = (uint16_t)(j * LN + i), b = (uint16_t)(a + 1), c = (uint16_t)(a + LN), d = (uint16_t)(c + 1);
        idx[k++] = a, idx[k++] = c, idx[k++] = b, idx[k++] = b, idx[k++] = c, idx[k++] = d;
      }
    t3_geometry_set_index(geo, t3_attribute_new(T3_UINT16, idx, k, 1));
    free(idx);
    F.lava_geo = geo;
    F.lava_mat = t3_mesh_standard_material_new(0xffffff);
    cw_surface_apply(F.lava_mat, "gslava");
    cw_surface_set_texture(F.lava_mat, "gslava", "noise", noise);
    t3_texture *t = cw_res_texture(cw_res_load("tex/rock_c.jpg", CW_RES_TEXTURE));
    if (t) t->wrap_s = t->wrap_t = T3_REPEAT, cw_surface_set_texture(F.lava_mat, "gslava", "rockc", t);
    F.lava = mesh_of("Lava", geo, F.lava_mat, 0, true);
    t3_release(geo);
  }
  {
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    m->vertex_colors = true, m->transparent = true, m->depth_write = false, m->blending = T3_ADDITIVE_BLENDING, m->side = T3_DOUBLE_SIDE;
    F.mark_geo = quads(MARK_V);
    F.marks = mesh_of("PowerMarks", F.mark_geo, m, 5, false);
    t3_release(m);
    t3_material *k = t3_mesh_basic_material_new(0xffffff);
    k->vertex_colors = true, k->transparent = true, k->depth_write = false, k->opacity = 0.82f, k->side = T3_DOUBLE_SIDE;
    F.crack_geo = quads(CRACK_V);
    F.cracks = mesh_of("Cracks", F.crack_geo, k, 2, false);
    t3_release(k);
    /* the line the sea would come to */
    t3_geometry *pl = t3_plane_geometry_new(GS_W, GS_W, 1, 1);
    t3_geometry_rotate_x(pl, -PI * 0.5f);
    t3_geometry_translate(pl, 0, GS_TIDE_H * UNIT, 0);
    t3_material *tm = t3_mesh_basic_material_new(0x3a8cff);
    tm->transparent = true, tm->depth_write = false, tm->opacity = 0.34f;
    F.tide = mesh_of("TideLine", pl, tm, 4, false);
    t3_release(pl), t3_release(tm);
  }
}
