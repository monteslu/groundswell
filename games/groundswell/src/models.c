/* Groundswell's shapes (models.h). */
#include "models.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
typedef struct { float r, g, b; } col;
typedef struct { float x, y, z; } v3;
static struct { float *p, *n, *c, *t; uint16_t *ix; int nv, ni, cv, ci; } M;
static float UV[2]; /* the next vertex's place on its picture */

static int vert(v3 p, v3 n, col c) {
  if (M.nv >= M.cv) {
    M.cv = M.cv ? M.cv * 2 : 256;
    M.p = realloc(M.p, sizeof(float) * 3 * (size_t)M.cv), M.n = realloc(M.n, sizeof(float) * 3 * (size_t)M.cv), M.c = realloc(M.c, sizeof(float) * 3 * (size_t)M.cv), M.t = realloc(M.t, sizeof(float) * 2 * (size_t)M.cv);
  }
  float l = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
  if (l < 1e-9f) l = 1;
  float *q = M.p + M.nv * 3;
  q[0] = p.x, q[1] = p.y, q[2] = p.z;
  q = M.n + M.nv * 3;
  q[0] = n.x / l, q[1] = n.y / l, q[2] = n.z / l;
  q = M.c + M.nv * 3;
  q[0] = c.r, q[1] = c.g, q[2] = c.b;
  M.t[M.nv * 2] = UV[0], M.t[M.nv * 2 + 1] = UV[1];
  return M.nv++;
}
bool gm_coarse; /* fewer facets, and nothing too small to see from the normal view */
static void tri(int a, int b, int c) {
  if (M.ni + 3 > M.ci) M.ci = M.ci ? M.ci * 2 : 768, M.ix = realloc(M.ix, sizeof(uint16_t) * (size_t)M.ci);
  M.ix[M.ni++] = (uint16_t)a, M.ix[M.ni++] = (uint16_t)b, M.ix[M.ni++] = (uint16_t)c;
}
static t3_geometry *done(void) {
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, M.p, M.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, M.n, M.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, M.c, M.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, M.t, M.nv, 2));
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
/* a round solid standing at y: radius r0 at its foot, r1 at its top; a lid when r1 is not a point */
static void round_(float cx, float y, float cz, float r0, float r1, float h, int seg, float turn, col c0, col c1) {
  if (gm_coarse && seg > 6) seg = seg / 2 < 6 ? 6 : seg / 2;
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
  if (gm_coarse) seg = seg / 2 < 5 ? 5 : seg / 2;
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
  ball(0, 0.435f, 0, 0.084f, 0.070f, 0.084f, 10, 0, 0, 0, dim(w, 0.35f), dim(w, 0.45f)); /* the hips, under it: no pose opens a gap */
  round_(0, 0.290f, 0, 0.122f, 0.086f, 0.220f, 14, 0, dim(w, 0.42f), dim(w, 0.82f)); /* the skirt of it, straight, to the waist */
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
  col s = rgb(1, 1, 1), eye = rgb(0.10f, 0.07f, 0.05f), red = rgb(1.0f, 0.72f, 0.66f);
  round_(0, 0.71f, 0, 0.038f, 0.034f, 0.08f, 8, 0, dim(s, 0.55f), dim(s, 0.75f));
  ball(0, 0.892f, -0.004f, 0.084f, 0.096f, 0.094f, 12, 0, 0, 0, dim(s, 0.85f), s); /* the skull */
  ball(0, 0.832f, 0.022f, 0.062f, 0.066f, 0.068f, 10, 0, 0, 0, dim(s, 0.62f), dim(s, 0.95f)); /* the jaw */
  if (gm_coarse) return done();
  ball(0, 0.905f, 0.068f, 0.062f, 0.014f, 0.026f, 8, 0, 0, 0, dim(s, 0.7f), s); /* the brow */
  ball(0, 0.866f, 0.094f, 0.014f, 0.028f, 0.020f, 6, 0, 0, 0, dim(s, 0.8f), s); /* a nose */
  ball(0, 0.826f, 0.084f, 0.024f, 0.006f, 0.008f, 6, 0, 0, 0, dim(red, 0.55f), dim(red, 0.6f));
  for (int i = -1; i <= 1; i += 2) {
    ball((float)i * 0.034f, 0.886f, 0.079f, 0.013f, 0.009f, 0.010f, 5, 0, 0, 0, eye, eye);
    ball((float)i * 0.046f, 0.852f, 0.060f, 0.024f, 0.022f, 0.022f, 6, 0, 0, 0, red, red); /* cheeks the wind has been at */
    ball((float)i * 0.085f, 0.872f, -0.004f, 0.012f, 0.026f, 0.018f, 5, 0, 0, 0, dim(red, 0.8f), dim(s, 0.9f)); /* ears */
  }
  return done();
}
t3_geometry *gm_arm(void) { /* what the sleeve leaves bare, the wrist and the hand: an instance's colour is the skin's */
  col w = rgb(1, 1, 1);
  round_(0, -0.265f, 0, 0.025f, 0.028f, 0.06f, 8, 0, dim(w, 0.8f), w);
  ball(0, -0.288f, 0.004f, 0.020f, 0.030f, 0.030f, 7, 0, 0, 0, w, w);
  ball(0, -0.318f, 0.012f, 0.015f, 0.026f, 0.024f, 6, 0, 0, 0, dim(w, 0.8f), w); /* fingers, curled */
  ball(0, -0.288f, 0.034f, 0.010f, 0.020f, 0.012f, 5, 0, 0, 0, w, w);
  return done();
}
t3_geometry *gm_sleeve(void) { /* to the wrist, loose, gathered at the cuff */
  col w = rgb(1, 1, 1);
  round_(0, -0.130f, 0, 0.050f, 0.056f, 0.150f, 9, 0, dim(w, 0.78f), w);
  ball(0, -0.130f, -0.004f, 0.050f, 0.044f, 0.050f, 8, 0.12f, 3, 0, dim(w, 0.8f), dim(w, 0.9f)); /* the elbow's folds */
  round_(0, -0.235f, 0, 0.040f, 0.050f, 0.115f, 9, 0, dim(w, 0.62f), dim(w, 0.85f));
  round_(0, -0.243f, 0, 0.043f, 0.043f, 0.016f, 9, 0, dim(w, 0.5f), dim(w, 0.55f));
  ball(0, 0.010f, 0, 0.058f, 0.045f, 0.058f, 8, 0, 0, 0.4f, w, w);
  return done();
}
t3_geometry *gm_leg(void) {
  col t = rgb(0.33f, 0.22f, 0.12f), b = rgb(0.06f, 0.035f, 0.02f);
  ball(0, 0.0f, 0, 0.062f, 0.060f, 0.062f, 8, 0, 0, 0, t, t);
  round_(0, -0.33f, 0, 0.040f, 0.062f, 0.36f, 8, 0, dim(t, 0.8f), t);
  round_(0, -0.40f, 0, 0.043f, 0.050f, 0.13f, 8, 0, b, dim(b, 1.8f));
  for (int i = 0; i < 3; i++) round_(0, -0.262f + 0.035f * (float)i, 0, 0.047f + 0.003f * (float)i, 0.046f + 0.003f * (float)i, 0.012f, 8, 0, dim(t, 1.5f), dim(t, 1.7f)); /* the shins wrapped */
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
  ball(0, 0.60f, -0.115f, 0.085f, 0.115f, 0.060f, 8, 0, 0, 0, rgb(0.14f, 0.08f, 0.04f), rgb(0.26f, 0.16f, 0.08f));
  box(0, 0.70f, -0.115f, 0.24f, 0.065f, 0.070f, 0, rgb(0.20f, 0.23f, 0.16f)); /* a bedroll */
  return done();
}
t3_geometry *gm_spear(void) {
  round_(0, 0.02f, 0, 0.014f, 0.014f, 1.12f, 5, 0, rgb(0.30f, 0.20f, 0.11f), rgb(0.34f, 0.23f, 0.13f));
  round_(0, 1.12f, 0, 0.036f, 0.0f, 0.16f, 4, 0, rgb(0.75f, 0.78f, 0.82f), rgb(0.9f, 0.92f, 0.95f));
  return done();
}

/* ── homes (their models are assets-src/homes.py's) ───────────────────── */
float gm_home_top(int tier) {
  static const float T[6] = { 0, 0.82f, 1.80f, 2.12f, 3.88f, 5.30f };
  return T[tier];
}
float gm_home_half(int tier) {
  static const float T[6] = { 0, 0.80f, 0.82f, 1.10f, 1.30f, 2.05f };
  return T[tier];
}
int gm_home_feet(int tier, float out[][2], int cap) {
  /* the outermost walls and towers */
  static const float F[6][8][2] = { { { 0 } },
    { { 0.1f, -0.5f }, { -0.7f, 0.1f }, { 0.75f, -0.5f }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },
    { { -0.72f, -0.5f }, { 0.72f, -0.5f }, { -0.72f, 0.5f }, { 0.72f, 0.5f }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },
    { { -1.02f, 0.28f }, { -1.02f, -0.82f }, { 0.72f, -0.82f }, { 0.94f, 0.92f }, { 0.1f, 0.92f }, { 0, 0 }, { 0, 0 }, { 0, 0 } },
    { { -0.92f, -0.72f }, { 1.28f, -0.72f }, { 1.28f, 0.62f }, { -1.35f, 0.85f }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },
    { { -2.0f, -2.0f }, { 2.0f, -2.0f }, { -2.0f, 2.0f }, { 2.0f, 2.0f }, { 0, 2.0f }, { 0, -1.8f }, { 1.8f, 0 }, { -1.8f, 0 } } };
  int n = cap < 8 ? cap : 8;
  for (int i = 0; i < n; i++) out[i][0] = F[tier][i][0], out[i][1] = F[tier][i][1];
  return n;
}

/* ── what grows ──────────────────────────────────────────────────────── */
/* on one picture (assets/tex/leaf.png, four by four cells: assets-src/foliage.py) */
enum { L_OAK = 0, L_OAK2, L_BIRCH, L_HAW, L_SPRUCE, L_SPRUCE2, L_PINE, L_WILLOW, L_GRASS, L_LONG, L_FERN, L_WHEAT, L_BARK, L_BARK_PALE, L_BARK_RED, L_PLAIN };
static void uv(int cell, float u, float v) {
  const float pad = 0.006f;
  UV[0] = ((float)(cell & 3) + pad + u * (1 - 2 * pad)) * 0.25f, UV[1] = ((float)(cell >> 2) + pad + v * (1 - 2 * pad)) * 0.25f;
}
static uint32_t TR = 1;
static float tr(float lo, float hi) {
  TR ^= TR << 13, TR ^= TR >> 17, TR ^= TR << 5;
  return lo + (hi - lo) * (float)(TR >> 8) / 16777216.0f;
}
/* a limb: a tube from a to b, its girth from r0 to r1, bent by `bend` in its middle */
static void limb(v3 a, v3 b, float r0, float r1, v3 bend, int cell, col c) {
  enum { SEG = 6, RINGS = 4 };
  int base = M.nv;
  for (int j = 0; j <= RINGS; j++) {
    float t = (float)j / RINGS, w = 4 * t * (1 - t), rr = r0 + (r1 - r0) * t;
    v3 o = { a.x + (b.x - a.x) * t + bend.x * w, a.y + (b.y - a.y) * t + bend.y * w, a.z + (b.z - a.z) * t + bend.z * w };
    for (int i = 0; i <= SEG; i++) {
      float ph = (float)i / SEG * 2 * PI, cx = cosf(ph), cz = sinf(ph);
      uv(cell, 0.05f + 0.9f * (float)i / SEG, 0.95f - 0.9f * t);
      vert((v3){ o.x + cx * rr, o.y, o.z + cz * rr }, (v3){ cx, 0.15f, cz }, dim(c, 0.65f + 0.35f * t));
    }
  }
  for (int j = 0; j < RINGS; j++)
    for (int i = 0; i < SEG; i++) {
      int q = base + j * (SEG + 1) + i;
      tri(q, q + SEG + 1, q + SEG + 2), tri(q, q + SEG + 2, q + 1);
    }
}
/* a spray of leaves on a card at o, w wide and h tall, its face turned yaw and tipped pitch; it shades by n (the crown's
 * own outward way, so the crown lights as one soft mass); hung: from its top edge, else about its middle */
static void card(v3 o, float w, float h, float yaw, float pitch, v3 n, int cell, col c, bool hung) {
  float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
  v3 rt = { cy, 0, -sy }, up = { sy * sp, cp, cy * sp };
  int i[4];
  for (int k = 0; k < 4; k++) {
    float x = (k & 1 ? 0.5f : -0.5f) * w, y = hung ? (k & 2 ? 0 : -h) : (k & 2 ? 0.5f : -0.5f) * h;
    float vt = cell == L_GRASS ? 0.66f : cell == L_LONG ? 0.28f : cell == L_FERN ? 0.5f : 0; /* (how much of the cell's head is empty) */
    uv(cell, k & 1 ? 1 : 0, k & 2 ? vt : 1);
    i[k] = vert((v3){ o.x + rt.x * x + up.x * y, o.y + up.y * y, o.z + rt.z * x + up.z * y }, n, dim(c, k & 2 ? 1.06f : 0.88f));
  }
  /* both ways round, on the one set of corners: a leaf's far side must light by the same normal, not its opposite */
  tri(i[0], i[1], i[3]), tri(i[0], i[3], i[2]), tri(i[0], i[3], i[1]), tri(i[0], i[2], i[3]);
}
/* a crown: n cards in a soft ball about c, rx across and ry up, dark in its heart and under it */
static void crown(v3 c, float rx, float ry, int n, float size, int cell, int cell2, col k) {
  for (int i = 0; i < n; i++) {
    float y = 1 - 2 * ((float)i + 0.5f) / (float)n, a = (float)i * 2.39996f + tr(-0.4f, 0.4f), q = sqrtf(1 - y * y), d = tr(0.45f, 0.95f);
    v3 dir = { cosf(a) * q, y, sinf(a) * q }, o = { c.x + dir.x * rx * d, c.y + dir.y * ry * d, c.z + dir.z * rx * d };
    float lit = 0.50f + 0.32f * d + 0.24f * dir.y, hue = tr(0.9f, 1.1f);
    card(o, size * tr(0.8f, 1.15f), size * tr(0.8f, 1.15f), a * 1.7f + tr(-0.5f, 0.5f), tr(-0.75f, 0.35f), (v3){ dir.x * 0.9f, dir.y * 0.9f + 0.75f, dir.z * 0.9f }, i % 3 ? cell : cell2, (col){ k.r * lit * hue, k.g * lit, k.b * lit }, false);
  }
}
t3_geometry *gm_tree(int kind, int seed) {
  TR = (uint32_t)(kind * 977 + seed * 7919 + 13);
  tr(0, 1), tr(0, 1);
  col w = { 1, 1, 1 };
  switch (kind) {
  case GM_OAK: {
    float h = 1.15f, lean = tr(-0.14f, 0.14f);
    limb((v3){ 0, -0.3f, 0 }, (v3){ lean, h, tr(-0.1f, 0.1f) }, 0.17f, 0.10f, (v3){ tr(-0.06f, 0.06f), 0, tr(-0.06f, 0.06f) }, L_BARK, w);
    for (int i = 0; i < 8; i++) { /* boughs, each with its own cloud of leaves, and sky between them */
      float a = (float)i * 0.8976f + tr(-0.3f, 0.3f), q = i == 7 ? 0.15f : tr(0.75f, 1.15f), y = i == 7 ? 2.85f : tr(1.45f, 2.45f);
      v3 t = { lean + cosf(a) * q, y, sinf(a) * q };
      limb((v3){ lean * 0.9f, h * 0.85f, 0 }, t, 0.07f, 0.025f, (v3){ 0, -0.08f, 0 }, L_BARK, w);
      crown(t, tr(0.40f, 0.52f), tr(0.28f, 0.38f), 10, 0.62f, L_OAK, L_OAK, (col){ 1.35f, 1.35f, 1.1f });
    }
    break;
  }
  case GM_BIRCH: {
    float lx = tr(-0.16f, 0.16f);
    for (int q = 0; q < 1 + seed % 2; q++) {
      float ox = q * 0.22f;
      limb((v3){ ox, -0.3f, 0 }, (v3){ ox + lx, 2.9f, tr(-0.1f, 0.1f) }, 0.075f, 0.02f, (v3){ tr(-0.08f, 0.08f), 0, tr(-0.08f, 0.08f) }, L_BARK_PALE, w);
      for (int i = 0; i < 5; i++) crown((v3){ ox + lx * (0.4f + 0.14f * (float)i) + tr(-0.18f, 0.18f), 1.25f + 0.42f * (float)i, tr(-0.18f, 0.18f) }, 0.50f - 0.06f * (float)i, 0.36f, 7, 0.74f, L_BIRCH, L_BIRCH, (col){ 1.0f, 1.08f, 0.9f });
    }
    break;
  }
  case GM_APPLE:
    limb((v3){ 0, -0.3f, 0 }, (v3){ tr(-0.15f, 0.15f), 0.78f, 0 }, 0.09f, 0.06f, (v3){ 0.07f, 0, 0.04f }, L_BARK, w);
    for (int i = 0; i < 3; i++) { float a = (float)i * 2.1f + tr(0, 0.5f); crown((v3){ cosf(a) * 0.34f, 1.15f + 0.12f * (float)i, sinf(a) * 0.34f }, 0.46f, 0.38f, 10, 0.70f, seed ? L_OAK2 : L_HAW, seed ? L_OAK2 : L_HAW, (col){ 1.3f, 1.3f, 1.2f }); }
    break;
  case GM_SPRUCE: {
    float H = 3.9f;
    limb((v3){ 0, -0.3f, 0 }, (v3){ 0, H, 0 }, 0.11f, 0.01f, (v3){ 0, 0, 0 }, L_BARK_RED, w);
    for (int j = 0; j < 9; j++) {
      float t = (float)j / 8, y = 0.75f + (H - 0.95f) * t, rr = (1.02f - 0.86f * t) * tr(0.9f, 1.08f);
      int n = 7 - j / 2;
      for (int i = 0; i < n; i++) {
        float a = (float)i / (float)n * 2 * PI + (float)j * 0.7f + tr(-0.2f, 0.2f), lit = 0.62f + 0.40f * t + tr(-0.08f, 0.08f);
        /* a bough: hung out and down from the stem */
        card((v3){ cosf(a) * 0.04f, y + 0.12f, sinf(a) * 0.04f }, rr * 1.02f, rr * 1.28f, PI * 0.5f - a + PI, 1.02f + 0.1f * t + tr(-0.1f, 0.1f), (v3){ cosf(a) * 0.8f, 0.8f, sinf(a) * 0.8f }, i & 1 ? L_SPRUCE : L_SPRUCE2, (col){ lit * 1.75f, lit * 1.7f, lit * 1.35f }, true);
      }
    }
    card((v3){ 0, H + 0.22f, 0 }, 0.34f, 0.7f, tr(0, 3), 0, (v3){ 0, 1, 0.3f }, L_SPRUCE, w, true);
    break;
  }
  case GM_PINE: {
    v3 top = { tr(-0.25f, 0.25f), 3.35f, tr(-0.2f, 0.2f) };
    limb((v3){ 0, -0.3f, 0 }, top, 0.12f, 0.05f, (v3){ tr(-0.12f, 0.12f), 0, tr(-0.12f, 0.12f) }, L_BARK_RED, (col){ 1.25f, 1.1f, 1.0f });
    for (int i = 0; i < 6; i++) {
      float a = (float)i * 2.4f + tr(0, 0.6f), q = i == 5 ? 0.1f : tr(0.40f, 0.75f), y = i == 5 ? 3.55f : tr(2.35f, 3.2f);
      v3 t = { top.x * 0.8f + cosf(a) * q, y, top.z * 0.8f + sinf(a) * q };
      limb((v3){ top.x * 0.7f, y - 0.35f, top.z * 0.7f }, t, 0.04f, 0.015f, (v3){ 0, 0, 0 }, L_BARK_RED, w);
      crown(t, 0.46f, 0.24f, 9, 0.72f, L_PINE, L_PINE, (col){ 1.9f, 1.9f, 1.6f });
    }
    break;
  }
  case GM_WILLOW:
    limb((v3){ 0, -0.3f, 0 }, (v3){ 0.12f, 1.25f, 0 }, 0.17f, 0.11f, (v3){ 0.08f, 0, 0.05f }, L_BARK, w);
    crown((v3){ 0.1f, 1.95f, 0 }, 0.85f, 0.45f, 16, 0.85f, L_BIRCH, L_OAK, (col){ 1.0f, 1.05f, 0.8f });
    for (int i = 0; i < 22; i++) {
      float a = (float)i * 2.399f, q = tr(0.55f, 1.05f), lit = tr(0.75f, 1.1f);
      card((v3){ 0.1f + cosf(a) * q, tr(1.85f, 2.25f), sinf(a) * q }, 0.75f, tr(1.2f, 1.65f), a + PI * 0.5f + tr(-0.6f, 0.6f), 0, (v3){ cosf(a), 0.7f, sinf(a) }, L_WILLOW, (col){ lit, lit * 1.05f, lit * 0.85f }, true);
    }
    break;
  case GM_BUSH:
    for (int i = 0; i < 2; i++) crown((v3){ tr(-0.2f, 0.2f), 0.26f, tr(-0.2f, 0.2f) }, 0.36f, 0.24f, 7, 0.62f, seed % 2 ? L_HAW : L_OAK, L_HAW, (col){ 1.2f, 1.25f, 1.1f });
    break;
  case GM_TUFT:
  case GM_LONG:
  case GM_FERN: {
    int cell = kind == GM_TUFT ? L_GRASS : kind == GM_LONG ? L_LONG : L_FERN;
    float s = kind == GM_TUFT ? 0.22f : kind == GM_LONG ? 0.42f : 0.40f, wide = kind == GM_TUFT ? 0.62f : kind == GM_LONG ? 0.60f : 0.75f;
    for (int i = 0; i < 4; i++) {
      float a = (float)i * 1.047f + tr(0, 0.5f), ox = tr(-0.14f, 0.14f), oz = tr(-0.14f, 0.14f);
      card((v3){ ox, s * 0.47f, oz }, wide, s, a, 0, (v3){ 0, 1, 0.15f }, cell, kind == GM_FERN ? (col){ 1.5f, 1.5f, 1.2f } : (col){ 1.25f, 1.3f, 1.0f }, false);
    }
    break;
  }
  case GM_WHEAT:
    for (int i = 0; i < 4; i++) card((v3){ tr(-0.12f, 0.12f), 0.24f, tr(-0.12f, 0.12f) }, 0.72f, 0.50f, (float)i * 0.785f + tr(0, 0.3f), tr(-0.18f, 0.18f), (v3){ 0, 1, 0.1f }, L_WHEAT, (col){ 1.05f, 1.0f, 0.85f }, false);
    break;
  case GM_VEG: /* a short row of them */
    for (int i = 0; i < 3; i++) crown((v3){ -0.17f + 0.17f * (float)i, 0.06f, tr(-0.02f, 0.02f) }, 0.05f, 0.04f, 4, 0.13f, L_HAW, L_HAW, i & 1 ? (col){ 1.3f, 1.6f, 1.3f } : (col){ 1.0f, 1.45f, 0.8f });
    break;
  case GM_FENCE: /* a length along x: posts, and two rails */
    uv(L_BARK, 0.35f, 0.4f);
    for (int i = -1; i <= 1; i += 2) box((float)i * 0.40f, -0.2f, 0, 0.06f, 0.56f, 0.06f, 0.1f * (float)i, (col){ 1.1f, 0.95f, 0.8f });
    box(0, 0.12f, 0, 0.98f, 0.045f, 0.03f, 0.01f, (col){ 1.3f, 1.15f, 0.95f });
    box(0, 0.25f, 0, 1.0f, 0.045f, 0.03f, -0.02f, (col){ 1.4f, 1.2f, 1.0f });
    break;
  default: /* a stump */
    limb((v3){ 0, -0.2f, 0 }, (v3){ 0.02f, 0.22f, 0 }, 0.17f, 0.13f, (v3){ 0, 0, 0 }, L_BARK, w);
    round_(0.02f, 0.2f, 0, 0.13f, 0.12f, 0.03f, 6, 0, (col){ 0.5f, 0.36f, 0.2f }, (col){ 0.6f, 0.45f, 0.26f });
    break;
  }
  UV[0] = UV[1] = 0.9f;
  return done();
}
t3_geometry *gm_rock(void) {
  for (int i = 0; i < 2; i++) {
    int from = M.nv;
    if (!i) ball(0, 0.04f, 0, 0.34f, 0.29f, 0.30f, 9, 0.42f, 11, 0, (col){ 0.55f, 0.55f, 0.52f }, (col){ 1, 1, 1 });
    else ball(0.30f, 0.0f, 0.14f, 0.18f, 0.15f, 0.16f, 7, 0.4f, 12, 0, (col){ 0.55f, 0.55f, 0.52f }, (col){ 0.95f, 0.95f, 0.95f });
    for (int k = from; k < M.nv; k++) M.t[k * 2] = M.p[k * 3] * 1.1f + M.p[k * 3 + 2] * 0.5f, M.t[k * 2 + 1] = M.p[k * 3 + 1] * 1.1f + M.p[k * 3 + 2] * 0.6f;
  }
  return done();
}
t3_geometry *gm_flowers(void) {
  static const col C[4] = { { 0.95f, 0.92f, 0.85f }, { 0.95f, 0.66f, 0.08f }, { 0.85f, 0.16f, 0.14f }, { 0.60f, 0.35f, 0.80f } };
  for (int i = 0; i < 16; i++) {
    float a = (float)i * 2.4f, r = 0.10f + 0.036f * (float)i, x = cosf(a) * r, z = sinf(a) * r, h = 0.10f + 0.05f * hashf(i, 3);
    box(x, -0.08f, z, 0.010f, h + 0.08f, 0.018f, a, rgb(0.14f, 0.28f, 0.05f));
    ball(x, h + 0.02f, z, 0.026f, 0.020f, 0.026f, 5, 0, 0, 0, dim(C[(i * 5 / 9) % 4], 0.8f), C[(i * 5 / 9) % 4]);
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
  case 0: ball(0, 0.865f, -0.030f, 0.146f, 0.130f, 0.138f, 12, 0.16f, 5, 0.46f, dim(w, 0.55f), w); /* short, and a beard */
    ball(0, 0.792f, 0.062f, 0.084f, 0.070f, 0.066f, 9, 0.14f, 9, 0, dim(w, 0.55f), dim(w, 0.9f));
    break;
  case 1: /* long, down the back */
    ball(0, 0.865f, -0.030f, 0.155f, 0.138f, 0.145f, 10, 0.08f, 6, 0.40f, dim(w, 0.7f), w);
    ball(0, 0.70f, -0.12f, 0.125f, 0.20f, 0.075f, 8, 0.1f, 8, 0, dim(w, 0.6f), dim(w, 0.9f));
    break;
  case 2: /* a bun */
    ball(0, 0.865f, -0.028f, 0.148f, 0.130f, 0.140f, 10, 0.06f, 7, 0.42f, dim(w, 0.7f), w);
    ball(0, 0.99f, -0.06f, 0.065f, 0.06f, 0.065f, 7, 0, 0, 0, dim(w, 0.8f), w);
    break;
  default: /* a straw hat */
    round_(0, 0.895f, -0.005f, 0.200f, 0.13f, 0.034f, 16, 0, rgb(0.66f, 0.52f, 0.26f), rgb(0.92f, 0.76f, 0.42f));
    ball(0, 0.925f, -0.005f, 0.135f, 0.11f, 0.135f, 10, 0, 0, 0.45f, rgb(0.80f, 0.64f, 0.33f), rgb(0.98f, 0.83f, 0.50f));
    round_(0, 0.925f, -0.005f, 0.137f, 0.131f, 0.026f, 16, 0, rgb(0.16f, 0.09f, 0.05f), rgb(0.16f, 0.09f, 0.05f));
    break;
  }
  shape_from(at, 0.72f, 0.76f, 0.74f, 0.825f, 0.056f); /* (modelled on a larger head) */
  return done();
}
/* a person's own scale (one tall) for these, so they keep beside one */
t3_geometry *gm_dog(void) { /* a black and white sheepdog, long in the coat, low on its legs */
  col k = rgb(0.035f, 0.032f, 0.032f), w = rgb(0.80f, 0.78f, 0.72f), tan = rgb(0.30f, 0.15f, 0.06f);
  ball(0, 0.235f, -0.02f, 0.085f, 0.095f, 0.185f, 9, 0.12f, 51, 0, w, k);      /* the body, pale beneath */
  ball(0, 0.245f, 0.125f, 0.082f, 0.100f, 0.085f, 9, 0.10f, 52, 0, w, w);       /* the ruff */
  ball(0, 0.360f, 0.195f, 0.062f, 0.060f, 0.070f, 9, 0, 0, 0, k, k);            /* the head */
  ball(0, 0.348f, 0.262f, 0.030f, 0.028f, 0.052f, 7, 0, 0, 0, w, w);            /* the muzzle, and a blaze up from it */
  ball(0, 0.385f, 0.232f, 0.016f, 0.036f, 0.030f, 5, 0, 0, 0, w, w);
  ball(0, 0.355f, 0.312f, 0.013f, 0.012f, 0.010f, 5, 0, 0, 0, k, k);
  for (int i = -1; i <= 1; i += 2) {
    ball((float)i * 0.050f, 0.415f, 0.185f, 0.020f, 0.038f, 0.016f, 5, 0, 0, 0, k, k);  /* ears, pricked */
    ball((float)i * 0.062f, 0.405f, 0.205f, 0.014f, 0.016f, 0.018f, 5, 0, 0, 0, k, k);  /* their tips, folded */
    for (int j = -1; j <= 1; j += 2) round_((float)i * 0.050f, 0, (float)j * 0.120f, 0.018f, 0.030f, 0.20f, 6, 0, w, j < 0 ? k : tan);
  }
  return done();
}
t3_geometry *gm_tail(void) { /* hung from the origin, back along -z */
  col k = rgb(0.035f, 0.032f, 0.032f), w = rgb(0.80f, 0.78f, 0.72f);
  for (int i = 0; i < 5; i++) { float t = (float)i / 4; ball(0, 0.02f + 0.10f * t * t, -0.03f - 0.15f * t, 0.026f + 0.010f * sinf(t * PI), 0.028f, 0.034f, 6, 0, 0, 0, i == 4 ? w : k, i == 4 ? w : k); }
  return done();
}
t3_geometry *gm_washing(void) { /* along x: two posts, a line, and the wash on it; a bench at one end, a ball and a hoop left out */
  col wood = rgb(0.28f, 0.18f, 0.10f);
  static const col C[4] = { { 0.80f, 0.80f, 0.78f }, { 0.16f, 0.28f, 0.52f }, { 0.74f, 0.73f, 0.70f }, { 0.52f, 0.16f, 0.12f } };
  for (int i = -1; i <= 1; i += 2) box((float)i * 0.95f, -0.3f, 0, 0.05f, 1.12f, 0.05f, 0, wood), box((float)i * 0.95f, 0.74f, 0, 0.05f, 0.04f, 0.26f, 0, wood);
  box(0, 0.765f, 0, 1.90f, 0.012f, 0.012f, 0, rgb(0.55f, 0.50f, 0.40f));
  for (int i = 0; i < 4; i++) box(-0.66f + 0.43f * (float)i, i & 1 ? 0.42f : 0.36f, 0.012f * (float)(i & 1), i & 1 ? 0.22f : 0.34f, i & 1 ? 0.34f : 0.40f, 0.014f, 0, C[i]);
  box(1.45f, 0.17f, 0, 0.62f, 0.035f, 0.20f, 0.2f, dim(wood, 1.5f));
  for (int i = -1; i <= 1; i += 2) box(1.45f + 0.22f * (float)i, -0.2f, -0.04f * (float)i, 0.05f, 0.38f, 0.16f, 0.2f, wood);
  ball(1.15f, 0.06f, 0.5f, 0.06f, 0.06f, 0.06f, 8, 0, 0, 0, rgb(0.45f, 0.10f, 0.08f), rgb(0.60f, 0.16f, 0.12f));
  return done();
}
t3_geometry *gm_sheep(void) {
  col w = rgb(0.86f, 0.82f, 0.72f), k = rgb(0.07f, 0.06f, 0.055f);
  ball(0, 0.38f, 0, 0.17f, 0.17f, 0.25f, 9, 0.16f, 31, 0, dim(w, 0.6f), w);
  ball(0, 0.46f, 0.27f, 0.065f, 0.075f, 0.09f, 7, 0, 0, 0, k, dim(k, 1.6f));
  for (int i = -1; i <= 1; i += 2)
    for (int j = -1; j <= 1; j += 2) round_((float)i * 0.09f, 0, (float)j * 0.14f, 0.022f, 0.028f, 0.26f, 6, 0, k, k);
  return done();
}
t3_geometry *gm_hen(void) {
  col c = rgb(0.52f, 0.26f, 0.10f), w = rgb(0.85f, 0.80f, 0.70f);
  ball(0, 0.15f, 0, 0.07f, 0.075f, 0.10f, 7, 0, 0, 0, w, c);
  ball(0, 0.25f, 0.075f, 0.035f, 0.04f, 0.035f, 6, 0, 0, 0, c, c);
  box(0, 0.28f, 0.075f, 0.012f, 0.035f, 0.04f, 0, rgb(0.8f, 0.05f, 0.04f));
  ball(0, 0.20f, -0.10f, 0.02f, 0.06f, 0.05f, 5, 0, 0, 0, dim(c, 0.4f), dim(c, 0.4f));
  return done();
}
t3_geometry *gm_bell(void) {
  col b = rgb(0.62f, 0.40f, 0.10f);
  round_(0, -0.17f, 0, 0.105f, 0.062f, 0.12f, 10, 0, dim(b, 0.6f), b);
  round_(0, -0.05f, 0, 0.062f, 0.02f, 0.04f, 10, 0, b, dim(b, 1.2f));
  ball(0, -0.17f, 0, 0.028f, 0.028f, 0.028f, 6, 0, 0, 0, rgb(0.1f, 0.08f, 0.06f), rgb(0.1f, 0.08f, 0.06f));
  return done();
}
t3_geometry *gm_bellpost(void) {
  col w = rgb(0.26f, 0.16f, 0.08f);
  box(0, -0.3f, 0, 0.07f, 1.38f, 0.07f, 0.1f, w);
  box(0.12f, 1.0f, 0, 0.32f, 0.05f, 0.05f, 0, w);
  return done();
}
t3_geometry *gm_doorway(void) {
  box(0, 0.0f, 0, 0.30f, 0.70f, 0.03f, 0, rgb(0.030f, 0.018f, 0.010f));
  box(-0.31f, 0.0f, 0.14f, 0.035f, 0.70f, 0.28f, 0.35f, rgb(0.24f, 0.14f, 0.07f)); /* the door itself, thrown open */
  return done();
}
t3_geometry *gm_stick(void) {
  round_(0, -0.09f, 0, 0.012f, 0.009f, 0.18f, 5, 0, rgb(0.30f, 0.19f, 0.10f), rgb(0.40f, 0.26f, 0.14f));
  return done();
}
t3_geometry *gm_fork(void) {
  round_(0, -0.45f, 0, 0.016f, 0.016f, 1.15f, 5, 0, rgb(0.34f, 0.22f, 0.11f), rgb(0.40f, 0.26f, 0.13f));
  box(0, 0.70f, 0, 0.16f, 0.025f, 0.025f, 0, rgb(0.3f, 0.3f, 0.32f));
  for (int i = -1; i <= 1; i++) round_((float)i * 0.065f, 0.72f, 0, 0.011f, 0.004f, 0.22f, 4, 0, rgb(0.35f, 0.36f, 0.38f), rgb(0.5f, 0.5f, 0.52f));
  return done();
}
t3_geometry *gm_grave(void) { /* a wooden marker at the head of a low mound, wild flowers laid on it */
  col w = rgb(0.24f, 0.16f, 0.09f);
  box(0, -0.2f, 0, 0.055f, 0.62f, 0.045f, 0.05f, w);
  box(0, 0.24f, 0, 0.24f, 0.05f, 0.045f, 0.05f, dim(w, 1.2f));
  ball(0, -0.03f, 0.30f, 0.16f, 0.07f, 0.30f, 9, 0.1f, 41, 0, rgb(0.12f, 0.08f, 0.045f), rgb(0.20f, 0.14f, 0.07f));
  for (int i = 0; i < 7; i++) ball(-0.05f + 0.10f * hashf(i, 5), 0.045f, 0.16f + 0.14f * hashf(i, 9), 0.020f, 0.016f, 0.020f, 5, 0, 0, 0, i % 3 ? rgb(0.60f, 0.58f, 0.50f) : rgb(0.45f, 0.22f, 0.50f), i % 3 ? rgb(0.72f, 0.70f, 0.62f) : rgb(0.55f, 0.28f, 0.60f));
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
