/* Groundswell's shapes (models.h). */
#include "models.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
typedef struct { float r, g, b; } col;
typedef struct { float x, y, z; } v3;
static struct { float *p, *n, *c; uint16_t *ix; int nv, ni, cv, ci; } M;

static int vert(v3 p, v3 n, col c) {
  if (M.nv >= M.cv) {
    M.cv = M.cv ? M.cv * 2 : 256;
    M.p = realloc(M.p, sizeof(float) * 3 * (size_t)M.cv), M.n = realloc(M.n, sizeof(float) * 3 * (size_t)M.cv), M.c = realloc(M.c, sizeof(float) * 3 * (size_t)M.cv);
  }
  float l = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
  if (l < 1e-9f) l = 1;
  float *q = M.p + M.nv * 3;
  q[0] = p.x, q[1] = p.y, q[2] = p.z;
  q = M.n + M.nv * 3;
  q[0] = n.x / l, q[1] = n.y / l, q[2] = n.z / l;
  q = M.c + M.nv * 3;
  q[0] = c.r, q[1] = c.g, q[2] = c.b;
  return M.nv++;
}
static void tri(int a, int b, int c) {
  if (M.ni + 3 > M.ci) M.ci = M.ci ? M.ci * 2 : 768, M.ix = realloc(M.ix, sizeof(uint16_t) * (size_t)M.ci);
  M.ix[M.ni++] = (uint16_t)a, M.ix[M.ni++] = (uint16_t)b, M.ix[M.ni++] = (uint16_t)c;
}
static t3_geometry *done(void) {
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, M.p, M.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, M.n, M.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, M.c, M.nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT16, M.ix, M.ni, 1));
  M.nv = M.ni = 0;
  return g;
}
static v3 sub(v3 a, v3 b) { return (v3){ a.x - b.x, a.y - b.y, a.z - b.z }; }
static v3 cross(v3 a, v3 b) { return (v3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
/* a flat face, its corners counter-clockwise from outside; the colour from its foot (c0) to its top (c1) */
static void quad(v3 a, v3 b, v3 c, v3 d, col c0, col c1) {
  v3 n = cross(sub(b, a), sub(d, a));
  int i = vert(a, n, c0), j = vert(b, n, c0), k = vert(c, n, c1), l = vert(d, n, c1);
  tri(i, j, k), tri(i, k, l);
}
static void face3(v3 a, v3 b, v3 c, col k) {
  v3 n = cross(sub(b, a), sub(c, a));
  int i = vert(a, n, k), j = vert(b, n, k), l = vert(c, n, k);
  tri(i, j, l);
}
static col rgb(float r, float g, float b) { return (col){ r, g, b }; }
static col dim(col c, float k) { return (col){ c.r * k, c.g * k, c.b * k }; }
/* a box standing on y, turned ry about its middle; darker at its foot */
static void box(float cx, float y, float cz, float w, float h, float d, float ry, col c) {
  float s = sinf(ry), k = cosf(ry), hw = w * 0.5f, hd = d * 0.5f;
  v3 q[8];
  for (int i = 0; i < 8; i++) {
    float lx = i & 1 ? hw : -hw, lz = i & 2 ? hd : -hd;
    q[i] = (v3){ cx + lx * k + lz * s, y + (i & 4 ? h : 0), cz - lx * s + lz * k };
  }
  col lo = dim(c, 0.72f), hi = c;
  quad(q[2], q[3], q[7], q[6], lo, hi); /* +z */
  quad(q[1], q[0], q[4], q[5], lo, hi); /* -z */
  quad(q[3], q[1], q[5], q[7], lo, hi); /* +x */
  quad(q[0], q[2], q[6], q[4], lo, hi); /* -x */
  quad(q[6], q[7], q[5], q[4], dim(hi, 1.05f), dim(hi, 1.05f));
}
/* a gable roof over a w x d plan standing at y, its ridge along x (along z when turned), h tall; eaves hang over by o */
static void gable(float cx, float y, float cz, float w, float d, float h, float o, bool turned, col c) {
  float hw = w * 0.5f + o, hd = d * 0.5f + o, drop = h * o / (d * 0.5f) * 0.8f, th = 0.05f;
  v3 a[2], b[2], r[2];
  for (int i = 0; i < 2; i++) {
    float x = i ? hw : -hw;
    a[i] = (v3){ x, y - drop, hd }, b[i] = (v3){ x, y - drop, -hd }, r[i] = (v3){ x, y + h, 0 };
  }
#define AT(p) (turned ? (v3){ cx + (p).z, (p).y, cz - (p).x } : (v3){ cx + (p).x, (p).y, cz + (p).z })
  col lo = dim(c, 0.70f), hi = dim(c, 1.08f);
  /* courses of tiles, each lapping the one under it */
  int rows = (int)(sqrtf(h * h + hd * hd) / 0.16f);
  if (rows < 3) rows = 3;
  for (int side = 0; side < 2; side++)
    for (int q = 0; q < rows; q++) {
      float t0 = (float)q / (float)rows, t1 = (float)(q + 1) / (float)rows, up = 0.035f;
      v3 e0 = side ? b[1] : a[0], e1 = side ? b[0] : a[1], r0 = side ? r[1] : r[0], r1 = side ? r[0] : r[1];
#define MIX(p, s, t, lift) ((v3){ (p).x + ((s).x - (p).x) * (t), (p).y + ((s).y - (p).y) * (t) + (lift), (p).z + ((s).z - (p).z) * (t) })
      v3 p0 = MIX(e0, r0, t0, up), p1 = MIX(e1, r1, t0, up), p2 = MIX(e1, r1, t1, 0.004f), p3 = MIX(e0, r0, t1, 0.004f);
      float sh = 0.86f + 0.14f * (float)(q & 1);
      quad(AT(p0), AT(p1), AT(p2), AT(p3), dim(hi, sh), dim(hi, sh * 0.62f));
      v3 d0 = MIX(e0, r0, t0, 0), d1 = MIX(e1, r1, t0, 0);
      quad(AT(d0), AT(d1), AT(p1), AT(p0), dim(lo, 0.8f), dim(hi, 1.0f));
    }
#undef MIX
  face3(AT(a[1]), AT(b[1]), AT(r[1]), dim(c, 0.6f));
  face3(AT(b[0]), AT(a[0]), AT(r[0]), dim(c, 0.6f));
  /* the eaves' thickness */
  v3 a2[2] = { a[0], a[1] }, b2[2] = { b[0], b[1] };
  for (int i = 0; i < 2; i++) a2[i].y -= th, b2[i].y -= th;
  quad(AT(a2[0]), AT(a2[1]), AT(a[1]), AT(a[0]), dim(c, 0.4f), dim(c, 0.45f));
  quad(AT(b2[1]), AT(b2[0]), AT(b[0]), AT(b[1]), dim(c, 0.4f), dim(c, 0.45f));
  quad(AT(b2[0]), AT(b2[1]), AT(a2[1]), AT(a2[0]), dim(c, 0.3f), dim(c, 0.3f));
#undef AT
}
/* a round solid standing at y: radius r0 at its foot, r1 at its top; a lid when r1 is not a point */
static void round_(float cx, float y, float cz, float r0, float r1, float h, int seg, float turn, col c0, col c1) {
  float slope = (r0 - r1) / h;
  for (int i = 0; i < seg; i++) {
    float a = turn + (float)i / (float)seg * 2 * PI, b = turn + (float)(i + 1) / (float)seg * 2 * PI;
    v3 p0 = { cx + cosf(a) * r0, y, cz + sinf(a) * r0 }, p1 = { cx + cosf(b) * r0, y, cz + sinf(b) * r0 };
    v3 q0 = { cx + cosf(a) * r1, y + h, cz + sinf(a) * r1 }, q1 = { cx + cosf(b) * r1, y + h, cz + sinf(b) * r1 };
    v3 na = { cosf(a), slope, sinf(a) }, nb = { cosf(b), slope, sinf(b) };
    if (seg <= 5) na = nb = (v3){ cosf((a + b) * 0.5f), slope, sinf((a + b) * 0.5f) }; /* faceted */
    int i0 = vert(p0, na, c0), i1 = vert(p1, nb, c0), j0 = vert(q0, na, c1), j1 = vert(q1, nb, c1);
    tri(i0, j0, j1), tri(i0, j1, i1);
    if (r1 > 0.001f) {
      v3 up = { 0, 1, 0 };
      int t0 = vert(q0, up, c1), t1 = vert(q1, up, c1), tc = vert((v3){ cx, y + h, cz }, up, c1);
      tri(tc, t1, t0);
    }
  }
}
static float hashf(int a, int b) {
  uint32_t h = (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u;
  h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
  return (float)(h & 0xffff) / 65535.0f;
}
/* a ball (a lump: its surface pushed in and out by rough), lit from under (c0) to above (c1) */
static void ball(float cx, float cy, float cz, float rx, float ry, float rz, int seg, float rough, int seed, float from, col c0, col c1) {
  int rings = seg * 2 / 3 < 3 ? 3 : seg * 2 / 3, base = M.nv;
  for (int j = 0; j <= rings; j++)
    for (int i = 0; i <= seg; i++) {
      float v = from + (1 - from) * (float)j / (float)rings, th = (1 - v) * PI, ph = (float)(i % seg) / (float)seg * 2 * PI;
      float k = 1 + (j == 0 || j == rings ? 0 : (hashf(i % seg + seed * 31, j) - 0.5f) * rough);
      v3 d = { sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
      float t = d.y * 0.5f + 0.5f;
      col c = { c0.r + (c1.r - c0.r) * t, c0.g + (c1.g - c0.g) * t, c0.b + (c1.b - c0.b) * t };
      if (rough > 0) c = dim(c, 0.88f + 0.24f * hashf(i % seg + seed * 17, j + 50));
      vert((v3){ cx + d.x * rx * k, cy + d.y * ry * k, cz + d.z * rz * k }, (v3){ d.x / rx, d.y / ry, d.z / rz }, c);
    }
  for (int j = 0; j < rings; j++)
    for (int i = 0; i < seg; i++) {
      int a = base + j * (seg + 1) + i, b = a + 1, c = a + seg + 1, d = c + 1;
      tri(a, c, d), tri(a, d, b);
    }
}

/* ── people ──────────────────────────────────────────────────────────── */
/* what has been built since vertex `from`, scaled about (0, cy, 0) and lifted: a round body made a person's, wider than
 * it is deep */
static void shape_from(int from, float sx, float sy, float sz, float cy, float lift) {
  for (int i = from; i < M.nv; i++) {
    float *q = M.p + i * 3, *n = M.n + i * 3;
    q[0] *= sx, q[1] = cy + (q[1] - cy) * sy + lift, q[2] *= sz;
    n[0] /= sx, n[1] /= sy, n[2] /= sz;
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    n[0] /= l, n[1] /= l, n[2] /= l;
  }
}
/* the figure: lean. Shoulders half as wide again as the hips, a waist the belt pulls in, a short tunic that falls
 * straight from it, long legs under it. Builds differ in height and in shoulders, never in the round */
t3_geometry *gm_tunic(void) {
  col w = rgb(1, 1, 1), belt = rgb(0.09f, 0.06f, 0.04f);
  int at = M.nv;
  round_(0, 0.375f, 0, 0.098f, 0.086f, 0.135f, 12, 0, dim(w, 0.50f), dim(w, 0.85f)); /* the skirt of it, straight, to the waist */
  round_(0, 0.500f, 0, 0.088f, 0.088f, 0.038f, 12, 0, belt, belt);
  round_(0, 0.535f, 0, 0.084f, 0.130f, 0.165f, 12, 0, dim(w, 0.8f), w); /* the chest, widening to the shoulders */
  shape_from(at, 1.0f, 1, 0.76f, 0, 0);
  at = M.nv;
  ball(0, 0.69f, 0, 0.142f, 0.055f, 0.080f, 12, 0, 0, 0.40f, w, dim(w, 1.1f));
  for (int i = -1; i <= 1; i += 2) ball((float)i * 0.140f, 0.690f, 0, 0.046f, 0.052f, 0.052f, 8, 0, 0, 0, dim(w, 0.8f), dim(w, 1.1f)); /* the sleeves' caps */
  (void)at;
  return done();
}
t3_geometry *gm_sash(void) { /* a broad belt with its end hanging, and a kerchief over the shoulders */
  col w = rgb(1, 1, 1);
  int at = M.nv;
  round_(0, 0.485f, 0, 0.098f, 0.094f, 0.060f, 12, 0, dim(w, 0.75f), w);
  shape_from(at, 1.0f, 1, 0.80f, 0, 0);
  box(0.06f, 0.36f, 0.082f, 0.045f, 0.14f, 0.018f, 0, w);
  ball(0, 0.690f, 0, 0.150f, 0.066f, 0.090f, 12, 0, 0, 0.50f, dim(w, 0.85f), dim(w, 1.1f));
  return done();
}
t3_geometry *gm_head(void) {
  col s = rgb(1, 1, 1), eye = rgb(0.06f, 0.04f, 0.03f);
  round_(0, 0.72f, 0, 0.036f, 0.034f, 0.08f, 8, 0, dim(s, 0.7f), dim(s, 0.85f));
  ball(0, 0.880f, 0.008f, 0.094f, 0.112f, 0.100f, 12, 0, 0, 0, dim(s, 0.75f), s);
  ball(0, 0.870f, 0.108f, 0.016f, 0.021f, 0.020f, 5, 0, 0, 0, s, s); /* a nose */
  for (int i = -1; i <= 1; i += 2) ball((float)i * 0.038f, 0.896f, 0.096f, 0.013f, 0.018f, 0.010f, 5, 0, 0, 0, eye, eye);
  return done();
}
t3_geometry *gm_arm(void) { /* bare: an instance's colour is the skin's */
  col w = rgb(1, 1, 1);
  round_(0, -0.275f, 0, 0.026f, 0.038f, 0.285f, 8, 0, dim(w, 0.85f), w);
  ball(0, -0.295f, 0, 0.036f, 0.040f, 0.036f, 7, 0, 0, 0, w, w);
  return done();
}
t3_geometry *gm_leg(void) {
  col t = rgb(0.33f, 0.22f, 0.12f), b = rgb(0.06f, 0.035f, 0.02f);
  round_(0, -0.33f, 0, 0.034f, 0.054f, 0.36f, 8, 0, dim(t, 0.8f), t);
  round_(0, -0.40f, 0, 0.042f, 0.046f, 0.13f, 8, 0, b, dim(b, 1.6f));
  box(0, -0.44f, 0.028f, 0.072f, 0.055f, 0.140f, 0, b);
  return done();
}
t3_geometry *gm_hoe(void) {
  round_(0, -0.35f, 0, 0.016f, 0.016f, 1.0f, 5, 0, rgb(0.34f, 0.22f, 0.11f), rgb(0.40f, 0.26f, 0.13f));
  box(0, 0.60f, 0.07f, 0.05f, 0.035f, 0.16f, 0, rgb(0.35f, 0.36f, 0.38f));
  return done();
}
t3_geometry *gm_sheaf(void) {
  round_(0, 0, 0, 0.09f, 0.055f, 0.16f, 7, 0, rgb(0.55f, 0.36f, 0.06f), rgb(0.70f, 0.48f, 0.09f));
  round_(0, 0.16f, 0, 0.055f, 0.15f, 0.20f, 7, 0.2f, rgb(0.70f, 0.48f, 0.09f), rgb(0.95f, 0.70f, 0.18f));
  return done();
}
t3_geometry *gm_pack(void) {
  ball(0, 0.60f, -0.115f, 0.085f, 0.115f, 0.060f, 8, 0, 0, 0, rgb(0.26f, 0.14f, 0.06f), rgb(0.55f, 0.34f, 0.15f));
  box(0, 0.70f, -0.115f, 0.24f, 0.065f, 0.070f, 0, rgb(0.72f, 0.62f, 0.44f)); /* a bedroll */
  return done();
}
t3_geometry *gm_spear(void) {
  round_(0, 0.02f, 0, 0.014f, 0.014f, 1.12f, 5, 0, rgb(0.30f, 0.20f, 0.11f), rgb(0.34f, 0.23f, 0.13f));
  round_(0, 1.12f, 0, 0.036f, 0.0f, 0.16f, 4, 0, rgb(0.75f, 0.78f, 0.82f), rgb(0.9f, 0.92f, 0.95f));
  return done();
}

/* ── homes ───────────────────────────────────────────────────────────── */
static const col THATCH = { 0.62f, 0.43f, 0.17f }, TILE = { 0.62f, 0.20f, 0.085f }, SLATE = { 0.22f, 0.26f, 0.33f };
static const col PLASTER = { 0.86f, 0.76f, 0.58f }, TIMBER = { 0.17f, 0.095f, 0.05f }, STONE = { 0.43f, 0.41f, 0.38f }, DOOR = { 0.10f, 0.055f, 0.03f },
                 GLOW = { 1.5f, 0.85f, 0.30f }, STRAW = { 0.72f, 0.52f, 0.16f }, HIDE = { 0.78f, 0.69f, 0.52f };
#define SINK 0.5f /* how far a wall reaches into the ground */
#define FACE 1
/* a timbered house w x d, walls h over the ground: posts at its corners, a beam, a door and windows in its +z face */
static void house(float cx, float cz, float w, float d, float h, bool turned, col wall) {
  float ry = turned ? PI * 0.5f : 0;
  box(cx, -SINK, cz, w, h + SINK, d, ry, wall);
  float W = turned ? d : w, D = turned ? w : d;
  box(cx, -SINK, cz, W + 0.05f, SINK + 0.10f, D + 0.05f, 0, STONE);
  for (int i = 0; i < 4; i++) box(cx + (i & 1 ? 0.5f : -0.5f) * W, -SINK, cz + (i & 2 ? 0.5f : -0.5f) * D, 0.08f, h + SINK, 0.08f, 0, TIMBER);
  box(cx, h - 0.06f, cz, W + 0.04f, 0.07f, D + 0.04f, 0, TIMBER);
  box(cx, 0, cz + D * 0.5f, W * 0.20f, fminf(0.42f, h * 0.7f), 0.05f, 0, DOOR);
  box(cx + W * 0.5f, 0, cz - D * 0.12f, 0.05f, fminf(0.42f, h * 0.7f), D * 0.20f, 0, DOOR);
  for (int s = -1; s <= 1; s += 2) {
    box(cx + (float)s * W * 0.30f, h * 0.42f, cz + D * 0.5f, 0.13f, 0.16f, 0.035f, 0, GLOW);
    box(cx + W * 0.5f, h * 0.42f, cz + (float)s * D * 0.31f, 0.035f, 0.16f, 0.13f, 0, GLOW);
    box(cx - W * 0.5f, h * 0.42f, cz + (float)s * D * 0.28f, 0.035f, 0.16f, 0.13f, 0, GLOW);
    box(cx + (float)s * W * 0.26f, h * 0.42f, cz - D * 0.5f, 0.13f, 0.16f, 0.035f, 0, GLOW);
  }
}
static void fence(float x0, float z0, float x1, float z1) {
  float dx = x1 - x0, dz = z1 - z0, l = sqrtf(dx * dx + dz * dz);
  int n = (int)(l / 0.28f);
  for (int i = 0; i <= n; i++) box(x0 + dx * (float)i / (float)n, -0.3f, z0 + dz * (float)i / (float)n, 0.05f, 0.56f, 0.05f, 0, dim(TIMBER, 1.6f));
  box((x0 + x1) * 0.5f, 0.15f, (z0 + z1) * 0.5f, l, 0.04f, 0.03f, atan2f(-dz, dx), dim(TIMBER, 1.8f));
}
static void hay(float x, float z) { ball(x, 0.10f, z, 0.20f, 0.24f, 0.20f, 8, 0.15f, 3, 0.2f, dim(STRAW, 0.6f), STRAW); }
static void tower(float x, float z, float r, float h) {
  round_(x, -SINK, z, r * 1.06f, r, h + SINK, 12, 0, dim(STONE, 0.55f), dim(STONE, 1.15f));
  round_(x, h - 0.12f, z, r * 1.18f, r * 1.22f, 0.22f, 12, 0, dim(STONE, 0.8f), dim(STONE, 1.2f));
  for (int i = 0; i < 4; i++) {
    float a = (float)i * PI * 0.5f + 0.4f;
    box(x + cosf(a) * r, h * 0.6f, z + sinf(a) * r, 0.06f, 0.16f, 0.06f, -a, GLOW);
  }
}
#define TENT_R 0.46f
t3_geometry *gm_home(int tier) {
  switch (tier) {
  case 1: /* a camp: two hide tents round a fire */
    round_(-0.26f, -0.12f, -0.12f, TENT_R + 0.06f, 0.03f, 0.86f, 7, 0.3f, dim(HIDE, 0.6f), HIDE);
    for (int i = 0; i < 3; i++) box(-0.26f + cosf((float)i * 2.1f) * 0.05f, 0.62f, -0.12f + sinf((float)i * 2.1f) * 0.05f, 0.025f, 0.26f, 0.025f, (float)i, TIMBER);
    for (int i = 0; i < 6; i++) box(0.36f + cosf((float)i * 1.05f) * 0.17f, -0.1f, 0.34f + sinf((float)i * 1.05f) * 0.17f, 0.08f, 0.17f, 0.08f, (float)i, dim(STONE, 0.8f));
    round_(0.36f, 0.0f, 0.34f, 0.09f, 0.0f, 0.22f, 5, 0, rgb(2.4f, 0.7f, 0.12f), rgb(2.4f, 1.3f, 0.3f));
    box(0.12f, -0.1f, 0.62f, 0.42f, 0.19f, 0.11f, 0.5f, dim(TIMBER, 1.7f));
    break;
  case 2: /* a lodge: one long room under a steep roof */
    house(0, 0, 1.15f, 0.88f, 0.46f, false, rgb(0.42f, 0.25f, 0.12f));
    box(-0.32f, 0.5f, -0.12f, 0.17f, 0.72f, 0.17f, 0, dim(STONE, 0.85f));
    box(0.78f, -0.2f, 0.25f, 0.18f, 0.42f, 0.5f, 0, dim(TIMBER, 1.9f)); /* the woodpile */
    gable(0, 0.44f, 0, 1.15f, 0.88f, 0.62f, 0.13f, false, THATCH);
    break;
  case 3: /* a homestead: a house with a wing, its yard and hay */
    house(-0.18f, -0.22f, 1.35f, 0.92f, 0.60f, false, PLASTER);
    house(0.36f, 0.42f, 0.74f, 0.86f, 0.48f, false, PLASTER);
    box(-0.55f, 0.6f, -0.22f, 0.20f, 0.86f, 0.20f, 0, dim(STONE, 0.85f));
    fence(-0.95f, 0.42f, -0.95f, 1.0f), fence(-0.95f, 1.0f, 0.85f, 1.0f);
    hay(-0.62f, 0.66f), hay(-0.30f, 0.72f);
    gable(-0.18f, 0.58f, -0.22f, 1.35f, 0.92f, 0.60f, 0.13f, false, TILE);
    gable(0.36f, 0.46f, 0.42f, 0.86f, 0.74f, 0.50f, 0.12f, true, TILE);
    break;
  case 4: /* a hall: two storeys of stone and timber with a bell tower */
    house(0, -0.1f, 1.95f, 1.10f, 0.98f, false, PLASTER);
    box(0, -SINK, -0.1f, 2.02f, SINK + 0.46f, 1.17f, 0, STONE);
    house(0.0f, 0.62f, 0.66f, 0.5f, 0.74f, false, PLASTER);
    box(-0.78f, -SINK, 0.48f, 0.56f, 1.55f + SINK, 0.56f, 0, STONE);
    for (int s = -1; s <= 1; s++) box(-0.2f + (float)s * 0.62f, 0.58f, 0.46f, 0.15f, 0.22f, 0.04f, 0, GLOW);
    for (int s = -1; s <= 1; s++) box(0.985f, 0.56f, -0.1f + (float)s * 0.34f, 0.04f, 0.22f, 0.14f, 0, GLOW);
    box(-0.78f, 1.12f, 0.77f, 0.2f, 0.26f, 0.04f, 0, dim(DOOR, 0.6f));
    box(-0.49f, 1.12f, 0.48f, 0.04f, 0.26f, 0.2f, 0, dim(DOOR, 0.6f));
    box(0.62f, 1.0f, -0.35f, 0.22f, 0.72f, 0.22f, 0, dim(STONE, 0.85f));
    gable(0, 0.96f, -0.1f, 1.95f, 1.10f, 0.72f, 0.15f, false, TILE);
    gable(0.0f, 0.72f, 0.62f, 0.62f, 0.66f, 0.44f, 0.10f, true, TILE);
    round_(-0.78f, 1.55f, 0.48f, 0.50f, 0.0f, 0.72f, 4, PI * 0.25f, dim(SLATE, 0.8f), dim(SLATE, 1.2f));
    break;
  default: { /* a citadel: a keep in a ring of walls, a tower at every corner */
    const float c = 1.28f, wh = 0.62f;
    for (int s = -1; s <= 1; s += 2) {
      box(0, -SINK, (float)s * c, 2 * c, wh + SINK, 0.20f, 0, STONE);
      box((float)s * c, -SINK, 0, 0.20f, wh + SINK, 2 * c, 0, STONE);
      for (int i = -3; i <= 3; i++) {
        box((float)i * 0.32f, wh, (float)s * c, 0.15f, 0.13f, 0.22f, 0, dim(STONE, 1.15f));
        box((float)s * c, wh, (float)i * 0.32f, 0.22f, 0.13f, 0.15f, 0, dim(STONE, 1.15f));
      }
      box(0, 0, (float)s * (c + 0.02f), 0.42f, 0.48f, 0.22f, 0, DOOR);
    }
    for (int i = 0; i < 4; i++) tower(i & 1 ? c : -c, i & 2 ? c : -c, 0.29f, 1.12f);
    box(0, -SINK, 0, 1.22f, 1.5f + SINK, 1.22f, 0, dim(STONE, 1.1f));
    box(0, 1.46f, 0, 1.34f, 0.16f, 1.34f, 0, dim(STONE, 1.25f));
    box(0, 1.5f, 0, 0.82f, 0.62f, 0.82f, 0, dim(STONE, 1.1f));
    for (int i = 0; i < 4; i++) {
      float a = (float)i * PI * 0.5f;
      for (int s = -1; s <= 1; s += 2) box(cosf(a) * 0.61f - sinf(a) * 0.3f * (float)s, 0.78f, sinf(a) * 0.61f + cosf(a) * 0.3f * (float)s, 0.05f, 0.26f, 0.14f, -a, GLOW);
      box(cosf(a) * 0.41f, 1.74f, sinf(a) * 0.41f, 0.05f, 0.2f, 0.14f, -a, GLOW);
    }
    for (int i = 0; i < 4; i++) round_(i & 1 ? 1.28f : -1.28f, 1.22f, i & 2 ? 1.28f : -1.28f, 0.41f, 0.0f, 0.74f, 12, 0, dim(SLATE, 0.8f), dim(SLATE, 1.25f));
    round_(0, 2.1f, 0, 0.66f, 0.0f, 0.92f, 4, PI * 0.25f, dim(SLATE, 0.8f), dim(SLATE, 1.25f));
    break;
  }
  }
  return done();
}
/* what is in the people's colour (white here): cloths hung on the walls, a tent, the bands under a tower's cone */
t3_geometry *gm_home_trim(int tier) {
  col w = rgb(1, 1, 1);
  switch (tier) {
  case 1: /* the second tent, and a band round the first */
    round_(0.30f, -0.12f, -0.36f, TENT_R - 0.04f, 0.03f, 0.74f, 7, 0.1f, dim(w, 0.55f), w);
    round_(-0.26f, 0.17f, -0.12f, 0.365f, 0.285f, 0.14f, 7, 0.3f, dim(w, 0.9f), w);
    break;
  case 2: /* a cloth by the door, an awning over the woodpile */
    box(0.34f, 0.06f, 0.475f, 0.20f, 0.34f, 0.03f, 0, w), box(0.595f, 0.06f, -0.30f, 0.03f, 0.34f, 0.20f, 0, w);
    break;
  case 3:
    box(-0.60f, 0.08f, 0.27f, 0.22f, 0.44f, 0.03f, 0, w), box(0.755f, 0.06f, 0.62f, 0.03f, 0.36f, 0.22f, 0, w), box(0.52f, 0.10f, -0.50f, 0.03f, 0.42f, 0.22f, 0, w);
    box(0.36f, 0.40f, 0.95f, 0.62f, 0.04f, 0.26f, 0, w); /* the awning over the door */
    break;
  case 4:
    for (int s = -1; s <= 1; s += 2) box((float)s * 0.62f + 0.12f, 0.34f, 0.475f, 0.22f, 0.54f, 0.03f, 0, w), box(1.005f, 0.34f, -0.1f + (float)s * 0.36f, 0.03f, 0.54f, 0.22f, 0, w);
    box(-0.78f, 0.46f, 0.775f, 0.26f, 0.56f, 0.03f, 0, w), box(-0.485f, 0.46f, 0.48f, 0.03f, 0.56f, 0.26f, 0, w);
    box(-0.78f, 1.46f, 0.48f, 0.64f, 0.09f, 0.64f, 0, w);
    break;
  default:
    for (int i = 0; i < 4; i++) round_(i & 1 ? 1.28f : -1.28f, 1.10f, i & 2 ? 1.28f : -1.28f, 0.365f, 0.365f, 0.14f, 12, 0, w, w);
    for (int i = 0; i < 4; i++) { /* long banners down the keep */
      float a = (float)i * PI * 0.5f;
      box(cosf(a) * 0.63f, 0.56f, sinf(a) * 0.63f, 0.03f, 0.84f, 0.30f, -a, w);
    }
    box(0, 1.60f, 0, 1.36f, 0.07f, 1.36f, 0, w);
    break;
  }
  return done();
}
float gm_home_top(int tier) {
  static const float T[6] = { 0, 0.72f, 1.06f, 1.18f, 2.27f, 3.02f };
  return T[tier];
}
float gm_home_half(int tier) {
  static const float T[6] = { 0, 0.75f, 0.78f, 1.0f, 1.1f, 1.55f };
  return T[tier];
}
int gm_home_feet(int tier, float out[][2], int cap) {
  /* (the tent's skirts for a camp: 0.12 m in the ground; the outermost walls for the rest: SINK in it) */
  static const float F[6][8][2] = { { { 0 } },
    { { -0.26f, 0.40f }, { -0.26f, -0.64f }, { -0.78f, -0.12f }, { 0.26f, -0.12f }, { 0.72f, -0.36f }, { 0.30f, -0.78f }, { 0.36f, 0.51f }, { 0.53f, 0.34f } },
    { { -0.6f, -0.46f }, { 0.6f, -0.46f }, { -0.6f, 0.46f }, { 0.6f, 0.46f }, { 0.86f, 0.5f }, { 0.86f, 0 }, { 0, 0 }, { 0, 0 } },
    { { -0.88f, -0.7f }, { 0.52f, -0.7f }, { -0.88f, 0.26f }, { 0.75f, 0.87f }, { -0.95f, 1.0f }, { 0.85f, 1.0f }, { 0, 0 }, { 0, 0 } },
    { { -1.06f, -0.68f }, { 1.0f, -0.68f }, { -1.06f, 0.76f }, { 1.0f, 0.48f }, { 0.35f, 0.89f }, { -0.35f, 0.89f }, { 0, 0 }, { 0, 0 } },
    { { -1.5f, -1.5f }, { 1.5f, -1.5f }, { -1.5f, 1.5f }, { 1.5f, 1.5f }, { 0, 1.4f }, { 0, -1.4f }, { 1.4f, 0 }, { -1.4f, 0 } } };
  int n = cap < 8 ? cap : 8;
  for (int i = 0; i < n; i++) out[i][0] = F[tier][i][0], out[i][1] = F[tier][i][1];
  return n;
}

/* ── trees and the rest ──────────────────────────────────────────────── */
t3_geometry *gm_tree(int kind) {
  col bark = rgb(0.16f, 0.095f, 0.05f);
  switch (kind) {
  case 0: { /* a broadleaf: a crown of lumps */
    round_(0, -0.2f, 0, 0.10f, 0.055f, 0.72f, 6, 0, dim(bark, 0.6f), bark);
    col lo = rgb(0.075f, 0.18f, 0.030f), hi = rgb(0.27f, 0.50f, 0.075f);
    ball(0, 0.80f, 0, 0.40f, 0.36f, 0.40f, 9, 0.28f, 1, 0, lo, hi);
    ball(0.24f, 0.66f, 0.12f, 0.26f, 0.24f, 0.26f, 8, 0.28f, 2, 0, lo, dim(hi, 0.9f));
    ball(-0.22f, 0.70f, 0.16f, 0.25f, 0.23f, 0.25f, 8, 0.28f, 3, 0, lo, dim(hi, 0.95f));
    ball(-0.04f, 0.68f, -0.26f, 0.27f, 0.23f, 0.25f, 8, 0.28f, 4, 0, lo, dim(hi, 0.85f));
    ball(0.05f, 1.06f, 0.02f, 0.23f, 0.20f, 0.23f, 8, 0.25f, 5, 0, dim(hi, 0.7f), dim(hi, 1.15f));
    break;
  }
  case 1: { /* a fir: skirts of boughs */
    round_(0, -0.2f, 0, 0.08f, 0.05f, 0.5f, 6, 0, dim(bark, 0.5f), bark);
    static const float FY[4] = { 0.20f, 0.52f, 0.82f, 1.10f }, FB[4] = { 0.43f, 0.36f, 0.27f, 0.18f }, FT[4] = { 0.24f, 0.18f, 0.12f, 0.0f }, FH[4] = { 0.40f, 0.36f, 0.34f, 0.40f };
    for (int i = 0; i < 4; i++) {
      float t = (float)i / 3.0f;
      /* (closed underneath: an open skirt's shadow has holes in it) */
      round_(0, FY[i] - 0.002f, 0, 0.02f, FB[i], 0.002f, 11, 0.4f * (float)i, rgb(0.03f, 0.10f, 0.04f), rgb(0.03f, 0.10f, 0.04f));
      round_(0, FY[i], 0, FB[i], FT[i], FH[i], 11, 0.4f * (float)i, rgb(0.035f, 0.13f, 0.055f), rgb(0.10f + 0.05f * t, 0.30f + 0.08f * t, 0.12f));
    }
    break;
  }
  case 2: { /* a birch: slim, pale, gold-green */
    round_(0, -0.2f, 0, 0.055f, 0.035f, 1.0f, 6, 0, rgb(0.5f, 0.48f, 0.44f), rgb(0.72f, 0.70f, 0.66f));
    col lo = rgb(0.22f, 0.20f, 0.03f), hi = rgb(0.62f, 0.52f, 0.08f);
    ball(0, 0.92f, 0, 0.26f, 0.42f, 0.26f, 8, 0.26f, 7, 0, lo, hi);
    ball(0.12f, 0.72f, 0.1f, 0.18f, 0.24f, 0.18f, 7, 0.26f, 8, 0, lo, dim(hi, 0.9f));
    ball(-0.12f, 0.78f, -0.08f, 0.18f, 0.26f, 0.18f, 7, 0.26f, 9, 0, lo, dim(hi, 0.95f));
    break;
  }
  case 4: { /* scrub */
    col lo = rgb(0.070f, 0.15f, 0.030f), hi = rgb(0.24f, 0.42f, 0.085f);
    ball(0, 0.10f, 0, 0.30f, 0.27f, 0.28f, 7, 0.35f, 21, 0.18f, lo, hi);
    ball(0.22f, 0.06f, 0.12f, 0.19f, 0.19f, 0.19f, 6, 0.35f, 22, 0.18f, lo, dim(hi, 0.9f));
    break;
  }
  default: /* a boulder */
    ball(0, 0.04f, 0, 0.30f, 0.26f, 0.26f, 7, 0.45f, 11, 0, rgb(0.10f, 0.095f, 0.09f), rgb(0.36f, 0.34f, 0.31f));
    ball(0.26f, 0.0f, 0.12f, 0.16f, 0.14f, 0.15f, 6, 0.4f, 12, 0, rgb(0.10f, 0.095f, 0.09f), rgb(0.33f, 0.31f, 0.29f));
    break;
  }
  return done();
}
t3_geometry *gm_flowers(void) {
  static const col C[4] = { { 0.95f, 0.92f, 0.85f }, { 0.95f, 0.66f, 0.08f }, { 0.85f, 0.16f, 0.14f }, { 0.60f, 0.35f, 0.80f } };
  for (int i = 0; i < 7; i++) {
    float a = (float)i * 2.4f, r = 0.07f + 0.05f * (float)i, x = cosf(a) * r, z = sinf(a) * r, h = 0.10f + 0.05f * hashf(i, 3);
    box(x, -0.08f, z, 0.018f, h + 0.08f, 0.018f, a, rgb(0.14f, 0.28f, 0.05f));
    ball(x, h + 0.02f, z, 0.042f, 0.032f, 0.042f, 5, 0, 0, 0, dim(C[(i * 7 / 3) % 4], 0.8f), C[(i * 7 / 3) % 4]);
  }
  return done();
}
/* a gull's wing, out along x from its body at the origin; the body */
t3_geometry *gm_wing(void) {
  col w = rgb(0.92f, 0.93f, 0.95f), tip = rgb(0.25f, 0.26f, 0.30f);
  box(0.17f, 0, 0, 0.34f, 0.022f, 0.15f, 0, w), box(0.43f, 0.003f, -0.03f, 0.22f, 0.018f, 0.10f, 0.2f, tip);
  return done();
}
t3_geometry *gm_gull(void) {
  col w = rgb(0.95f, 0.95f, 0.96f);
  ball(0, 0, 0, 0.07f, 0.065f, 0.19f, 8, 0, 0, 0, dim(w, 0.8f), w);
  ball(0, 0.03f, 0.19f, 0.048f, 0.048f, 0.055f, 6, 0, 0, 0, w, w);
  box(0, 0.015f, 0.25f, 0.02f, 0.02f, 0.06f, 0, rgb(0.9f, 0.5f, 0.1f));
  return done();
}
t3_geometry *gm_boat(void) {
  col wood = rgb(0.42f, 0.24f, 0.11f), in = rgb(0.22f, 0.12f, 0.06f), sail = rgb(0.93f, 0.88f, 0.76f);
  for (int i = 0; i < 7; i++) { /* the hull, in ribs that taper to the stem and the stern */
    float t = ((float)i - 3) / 3.0f, k = 1 - t * t * 0.8f;
    box(0, -0.10f + 0.06f * t * t, t * 0.62f, 0.46f * k + 0.04f, 0.24f, 0.22f, 0, i & 1 ? wood : dim(wood, 0.9f));
    if (i > 0 && i < 6) box(0, 0.14f, t * 0.62f, 0.36f * k, 0.02f, 0.21f, 0, in);
  }
  round_(0, 0.1f, 0.10f, 0.025f, 0.018f, 1.35f, 6, 0, in, wood);
  for (int i = 0; i < 6; i++) { /* a full sail */
    float t = (float)i / 6, b = sinf((t + 0.08f) * PI) * 0.14f;
    box(0, 0.34f + 0.155f * (float)i, 0.12f + b, 0.72f - 0.30f * t, 0.16f, 0.03f, 0, i == 2 || i == 3 ? rgb(0.75f, 0.25f, 0.15f) : sail);
  }
  return done();
}
t3_geometry *gm_hair(int kind) {
  col w = rgb(1, 1, 1);
  int at = M.nv;
  switch (kind) {
  case 0: ball(0, 0.865f, -0.030f, 0.150f, 0.135f, 0.140f, 10, 0.10f, 5, 0.42f, dim(w, 0.7f), w); break; /* short */
  case 1: /* long, down the back */
    ball(0, 0.865f, -0.030f, 0.155f, 0.138f, 0.145f, 10, 0.08f, 6, 0.40f, dim(w, 0.7f), w);
    ball(0, 0.70f, -0.12f, 0.125f, 0.20f, 0.075f, 8, 0.1f, 8, 0, dim(w, 0.6f), dim(w, 0.9f));
    break;
  case 2: /* a bun */
    ball(0, 0.865f, -0.028f, 0.148f, 0.130f, 0.140f, 10, 0.06f, 7, 0.42f, dim(w, 0.7f), w);
    ball(0, 0.99f, -0.06f, 0.065f, 0.06f, 0.065f, 7, 0, 0, 0, dim(w, 0.8f), w);
    break;
  default: /* a straw hat */
    round_(0, 0.895f, -0.005f, 0.218f, 0.14f, 0.040f, 14, 0, rgb(0.62f, 0.45f, 0.16f), rgb(0.80f, 0.62f, 0.27f));
    ball(0, 0.925f, -0.005f, 0.135f, 0.11f, 0.135f, 10, 0, 0, 0.45f, rgb(0.70f, 0.52f, 0.20f), rgb(0.88f, 0.70f, 0.33f));
    round_(0, 0.925f, -0.005f, 0.140f, 0.136f, 0.03f, 12, 0, rgb(0.35f, 0.12f, 0.06f), rgb(0.35f, 0.12f, 0.06f));
    break;
  }
  shape_from(at, 0.72f, 0.76f, 0.74f, 0.825f, 0.056f); /* (modelled on a larger head) */
  return done();
}
t3_geometry *gm_bucket(void) {
  round_(0, 0, 0, 0.065f, 0.085f, 0.15f, 8, 0, rgb(0.30f, 0.19f, 0.10f), rgb(0.45f, 0.29f, 0.15f));
  round_(0, 0.135f, 0, 0.070f, 0.070f, 0.02f, 8, 0, rgb(0.20f, 0.45f, 0.65f), rgb(0.35f, 0.65f, 0.85f));
  return done();
}
t3_geometry *gm_pole(void) {
  round_(0, 0, 0, 0.030f, 0.022f, 1.0f, 6, 0, rgb(0.20f, 0.13f, 0.07f), rgb(0.30f, 0.20f, 0.11f));
  return done();
}
t3_geometry *gm_cloth(void) {
  enum { N = 8 };
  for (int side = 0; side < 2; side++) {
    int base = M.nv;
    for (int i = 0; i <= N; i++)
      for (int j = 0; j < 2; j++) {
        float x = (float)i / N, y = (j ? 0.30f : -0.30f) * (1 - 0.25f * x);
        float k = 1.0f - 0.10f * (float)(i & 1);
        vert((v3){ x, y, side ? -0.004f : 0.004f }, (v3){ 0, 0.25f, side ? -1.0f : 1.0f }, rgb(k, k, k));
      }
    for (int i = 0; i < N; i++) {
      int a = base + i * 2, b = a + 1, c = a + 2, d = a + 3;
      if (side) tri(a, b, d), tri(a, d, c);
      else tri(a, d, b), tri(a, c, d);
    }
  }
  return done();
}
t3_geometry *gm_hand(void) {
  col w = rgb(1, 1, 1);
  ball(0, 0, 0, 0.42f, 0.14f, 0.40f, 12, 0, 0, 0, dim(w, 0.6f), w);
  for (int i = 0; i < 4; i++) {
    float x = -0.27f + 0.18f * (float)i, l = i == 1 || i == 2 ? 0.40f : 0.33f;
    ball(x, -0.03f, -0.36f - l * 0.45f, 0.075f, 0.075f, l * 0.75f, 8, 0, 0, 0, dim(w, 0.6f), w);
  }
  ball(0.46f, -0.04f, -0.06f, 0.20f, 0.08f, 0.09f, 8, 0, 0, 0, dim(w, 0.6f), w);
  return done();
}
