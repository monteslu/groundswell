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
bool gm_crowd; /* (a head seen close in a crowd of hundreds: the whole face, in half the facets) */
bool gm_coarse; /* fewer facets, and nothing too small to see from the normal view */
bool gm_far; /* with gm_coarse: fewer again, for the wide view, where a person is ten pixels tall */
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
  if (gm_far) seg = seg / 3 < 4 ? 4 : seg / 3;
  else if (gm_coarse && seg > 6) seg = seg / 2 < 6 ? 6 : seg / 2;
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
  if (gm_far) seg = 4;
  else if (gm_coarse) seg = seg / 2 < 5 ? 5 : seg / 2;
  int rings = gm_far ? 2 : seg * 2 / 3 < 3 ? 3 : seg * 2 / 3, base = M.nv;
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
/* a body lofted through rings, its foot first: each an ellipse (rx across, rz deep) about (cx, cz) at a height, its cloth
 * gathered in folds that deep (a share of its girth). The normals are the shape's own, folds and all */
typedef struct { float y, rx, rz, cz, fold; float k; /* how light */ } ring_;
static float crease(float ph, float seed) { return 0.55f * cosf(7 * ph + seed) + 0.30f * cosf(4 * ph + seed * 2.3f) + 0.15f * cosf(11 * ph + seed); }
static void loft(const ring_ *r, int n, int seg, float seed, col c) {
  ring_ few[16];
  if (gm_far) { /* a third of the facets round it, and every other ring (the first and the last always) */
    int m = 0;
    for (int j = 0; j < n && m < 15; j++)
      if (j % 2 == 0 || j == n - 1) few[m++] = r[j];
    r = few, n = m, seg = seg / 3 < 4 ? 4 : seg / 3;
  } else if (gm_coarse) seg = seg * 3 / 5 < 6 ? 6 : seg * 3 / 5;
  int base = M.nv;
  for (int j = 0; j < n; j++)
    for (int i = 0; i <= seg; i++) {
      float ph = (float)(i % seg) / (float)seg * 2 * PI, f = 1 + r[j].fold * crease(ph, seed + r[j].y * 2);
      col k = dim(c, r[j].k * (1 + r[j].fold * 2.2f * crease(ph, seed + r[j].y * 2)));
      vert((v3){ cosf(ph) * r[j].rx * f, r[j].y, r[j].cz + sinf(ph) * r[j].rz * f }, (v3){ 0, 1, 0 }, k);
    }
  for (int j = 0; j < n; j++)
    for (int i = 0; i <= seg; i++) {
      int at = base + j * (seg + 1) + i, l = base + j * (seg + 1) + (i + seg - 1) % seg, q = base + j * (seg + 1) + (i + 1) % seg, d = j > 0 ? at - (seg + 1) : at, u = j + 1 < n ? at + seg + 1 : at;
#define P_(k_) (v3){ M.p[(k_) * 3], M.p[(k_) * 3 + 1], M.p[(k_) * 3 + 2] }
      v3 nn = cross(sub(P_(u), P_(d)), sub(P_(q), P_(l)));
#undef P_
      float len = sqrtf(nn.x * nn.x + nn.y * nn.y + nn.z * nn.z) + 1e-9f;
      M.n[at * 3] = nn.x / len, M.n[at * 3 + 1] = nn.y / len, M.n[at * 3 + 2] = nn.z / len;
      if (j + 1 < n && i < seg) tri(at, at + seg + 1, at + seg + 2), tri(at, at + seg + 2, at + 1);
    }
}
#define LOFT(seg, seed, c, ...) do { const ring_ R_[] = { __VA_ARGS__ }; loft(R_, (int)(sizeof R_ / sizeof R_[0]), seg, seed, c); } while (0)
/* what has been built since vertex `from`, tipped back about (0, y, 0): a head that looks up a little, so a face shows
 * from above */
static void tip_from(int from, float y, float a) {
  float c = cosf(a), s = sinf(a);
  for (int i = from; i < M.nv; i++)
    for (int k = 0; k < 2; k++) {
      float *q = (k ? M.n : M.p) + i * 3, py = q[1] - (k ? 0 : y), pz = q[2];
      q[1] = py * c + pz * s + (k ? 0 : y), q[2] = pz * c - py * s;
    }
}
#define LOOK_UP 0.20f
/* the head and what is on it are modelled large: drawn in, about the chin, to a grown body's (a child's is drawn larger
 * again: view.c) */
#define HEAD_K 0.80f
static void drawn_in(int from) {
  for (int i = from; i < M.nv; i++) {
    float *q = M.p + i * 3;
    q[0] *= HEAD_K * 0.97f, q[1] = GM_CHIN + (q[1] - GM_CHIN) * HEAD_K, q[2] *= HEAD_K;
  }
}
/* the figure: lean. Shoulders half as wide again as the hips, a waist the belt pulls in, a tunic bloused over it that
 * falls in folds, long legs under it. Builds differ in height and in shoulders, never in the round */
static void bodice(col w) { /* from the belt to the neck */
  col belt = rgb(0.075f, 0.045f, 0.028f);
  LOFT(12, 0, belt, { 0.484f, 0.074f, 0.058f, 0, 0, 1 }, { 0.488f, 0.078f, 0.062f, 0, 0, 1.2f }, { 0.514f, 0.078f, 0.062f, 0, 0, 1.2f }, { 0.518f, 0.072f, 0.057f, 0, 0, 1 });
  if (!gm_coarse) box(0, 0.485f, 0.063f, 0.030f, 0.030f, 0.009f, 0, rgb(0.50f, 0.36f, 0.12f));
  LOFT(16, 1.7f, w, { 0.508f, 0.069f, 0.054f, 0, 0.02f, 0.45f }, { 0.530f, 0.081f, 0.065f, 0.002f, 0.05f, 0.80f }, { 0.565f, 0.085f, 0.067f, 0.003f, 0.04f, 0.90f }, { 0.625f, 0.098f, 0.071f, 0.005f, 0.02f, 0.97f },
       { 0.670f, 0.108f, 0.068f, 0.003f, 0.01f, 1.0f }, { 0.698f, 0.116f, 0.056f, 0, 0, 1.04f }, { 0.718f, 0.098f, 0.047f, -0.002f, 0, 1.08f }, { 0.738f, 0.050f, 0.040f, -0.003f, 0, 1.05f }, { 0.746f, 0.035f, 0.034f, -0.003f, 0, 0.62f });
}
t3_geometry *gm_tunic(void) {
  col w = rgb(1, 1, 1);
  ball(0, 0.435f, 0, 0.074f, 0.070f, 0.056f, 10, 0, 0, 0, dim(w, 0.3f), dim(w, 0.4f)); /* the hips, under it: no pose opens a gap */
  LOFT(18, 0.6f, w, { 0.288f, 0.104f, 0.086f, 0, 0.11f, 0.34f }, { 0.292f, 0.112f, 0.093f, 0, 0.11f, 0.50f }, { 0.310f, 0.111f, 0.092f, 0, 0.10f, 0.52f }, { 0.314f, 0.109f, 0.090f, 0, 0.10f, 0.80f }, { 0.375f, 0.103f, 0.083f, 0, 0.07f, 0.88f }, { 0.440f, 0.094f, 0.074f, 0, 0.035f, 0.94f }, { 0.492f, 0.074f, 0.058f, 0, 0.015f, 0.70f });
  bodice(w);
  if (!gm_coarse) box(0, 0.655f, 0.066f, 0.014f, 0.080f, 0.008f, 0, dim(w, 0.5f)); /* laced at the throat */
  return done();
}
t3_geometry *gm_gown(void) { /* a long skirt to the ankle in deep folds, an apron before it */
  col w = rgb(1, 1, 1);
  LOFT(20, 2.1f, w, { 0.070f, 0.136f, 0.126f, 0, 0.13f, 0.34f }, { 0.075f, 0.145f, 0.133f, 0, 0.13f, 0.55f }, { 0.150f, 0.133f, 0.120f, 0, 0.11f, 0.74f }, { 0.270f, 0.114f, 0.100f, 0, 0.08f, 0.86f }, { 0.380f, 0.095f, 0.079f, 0, 0.05f, 0.94f }, { 0.450f, 0.082f, 0.066f, 0, 0.03f, 0.95f }, { 0.495f, 0.071f, 0.056f, 0, 0.01f, 0.70f });
  bodice(w);
  for (int i = 0; i < 4; i++) { /* the apron, in widening breadths down its front */
    float y0 = 0.485f - 0.075f * (float)i, y1 = y0 - 0.076f, z0 = 0.063f + 0.0185f * (float)i, z1 = z0 + 0.0185f, h0 = 0.042f + 0.007f * (float)i, h1 = h0 + 0.007f;
    quad((v3){ -h1, y1, z1 + 0.004f }, (v3){ h1, y1, z1 + 0.004f }, (v3){ h0, y0, z0 + 0.004f }, (v3){ -h0, y0, z0 + 0.004f }, rgb(1.7f, 1.7f, 1.6f), rgb(1.9f, 1.9f, 1.8f));
  }
  return done();
}
t3_geometry *gm_sash(void) { /* a broad belt with its end hanging, and a kerchief over the shoulders, its points down the front */
  col w = rgb(1, 1, 1);
  LOFT(14, 0.4f, w, { 0.480f, 0.077f, 0.061f, 0, 0.03f, 0.7f }, { 0.486f, 0.083f, 0.067f, 0, 0.04f, 0.9f }, { 0.516f, 0.083f, 0.067f, 0, 0.04f, 1.0f }, { 0.524f, 0.075f, 0.060f, 0, 0.02f, 0.8f });
  box(0.046f, 0.35f, 0.074f, 0.034f, 0.15f, 0.014f, 0.1f, w);
  LOFT(16, 3.0f, w, { 0.652f, 0.114f, 0.077f, 0.002f, 0.06f, 0.75f }, { 0.658f, 0.118f, 0.080f, 0.002f, 0.06f, 0.92f }, { 0.700f, 0.117f, 0.067f, 0, 0.04f, 1.0f }, { 0.730f, 0.080f, 0.054f, -0.002f, 0.03f, 1.1f }, { 0.752f, 0.042f, 0.042f, -0.003f, 0.02f, 1.05f });
  quad((v3){ -0.010f, 0.595f, 0.080f }, (v3){ 0.010f, 0.595f, 0.080f }, (v3){ 0.048f, 0.668f, 0.078f }, (v3){ -0.048f, 0.668f, 0.078f }, dim(w, 0.85f), w);
  return done();
}
/* a face, modelled rather than stuck on: how far its surface stands out of a plain skull's at a place across and up it
 * (x, y), and the skin's colour there */
static float bump(float u, float w) { return expf(-(u / w) * (u / w)); }
static float face_out(float x, float y) {
  float ax = fabsf(x), d = 0;
  float t = (0.900f - y) / 0.046f, nose = t < 0 ? 0 : t < 1 ? 0.004f + 0.021f * powf(t, 1.25f) : 0.025f * bump(t - 1, 0.17f);
  d += nose * bump(x, 0.0085f + 0.0065f * (t < 0 ? 0 : t > 1 ? 1 : t));
  d -= 0.0095f * bump(ax - 0.031f, 0.0150f) * bump(y - 0.883f, 0.0095f); /* the eyes' hollows, the brow over them */
  d += 0.0050f * bump(y - 0.9045f, 0.0075f) * bump(ax - 0.026f, 0.026f);
  d += 0.0055f * bump(ax - 0.047f, 0.017f) * bump(y - 0.862f, 0.013f); /* cheekbones, and the cheek falling in under them */
  d -= 0.0035f * bump(ax - 0.044f, 0.014f) * bump(y - 0.830f, 0.014f);
  d += (0.0042f * bump(y - 0.8275f, 0.0036f) + 0.0052f * bump(y - 0.8160f, 0.0042f) - 0.0030f * bump(y - 0.8222f, 0.0024f)) * bump(x, 0.0195f); /* lips */
  d += 0.0050f * bump(y - 0.7930f, 0.0085f) * bump(x, 0.020f); /* the chin */
  return d;
}
static col face_tint(float x, float y, float front) {
  float ax = fabsf(x), lip = (bump(y - 0.8275f, 0.0042f) + bump(y - 0.8160f, 0.0050f)) * (ax < 0.020f ? 1 : bump(ax - 0.020f, 0.004f)), flush = 0.55f * bump(ax - 0.044f, 0.020f) * bump(y - 0.856f, 0.016f) + 0.55f * bump(x, 0.011f) * bump(y - 0.856f, 0.010f);
  col c = { 1, 1, 1 };
#define TO(r_, g_, b_, k_) do { float k__ = (k_) * front; k__ = k__ > 1 ? 1 : k__; c.r += ((r_) - c.r) * k__, c.g += ((g_) - c.g) * k__, c.b += ((b_) - c.b) * k__; } while (0)
  TO(1.06f, 0.86f, 0.79f, flush);
  TO(0.80f, 0.49f, 0.44f, lip * 0.85f);
  TO(0.34f, 0.16f, 0.13f, 0.9f * bump(y - 0.8222f, 0.0022f) * (ax < 0.018f ? 1 : bump(ax - 0.018f, 0.004f))); /* the mouth's line */
  TO(0.72f, 0.66f, 0.64f, 0.75f * bump(ax - 0.030f, 0.0165f) * bump(y - 0.885f, 0.0125f));
  TO(0.26f, 0.22f, 0.20f, 0.92f * bump(y - 0.9075f - 0.10f * (0.030f - ax) * (ax > 0.03f), 0.0042f) * bump(ax - 0.030f, 0.0185f)); /* the brows */
  TO(0.60f, 0.46f, 0.42f, 0.8f * bump(ax - 0.0075f, 0.0035f) * bump(y - 0.8475f, 0.0030f)); /* nostrils */
#undef TO
  float under = y < 0.80f ? 0.80f + 0.20f * fmaxf(0, (y - 0.776f) / 0.024f) : 1;
  return (col){ c.r * under, c.g * under, c.b * under };
}
t3_geometry *gm_head(void) {
  col s = rgb(1, 1, 1);
  LOFT(9, 0, s, { 0.700f, 0.040f, 0.036f, -0.006f, 0, 0.55f }, { 0.740f, 0.030f, 0.030f, -0.004f, 0, 0.66f }, { 0.800f, 0.029f, 0.031f, 0, 0, 0.62f }); /* the neck */
  int at = M.nv;
  /* from the chin up: the jaw narrow, the cheeks, the brow, the crown of the skull */
  static const ring_ SKULL[10] = { { 0.776f, 0.004f, 0.004f, 0.040f, 0, 0.72f }, { 0.780f, 0.026f, 0.026f, 0.032f, 0, 0.76f }, { 0.797f, 0.046f, 0.052f, 0.018f, 0, 0.88f }, { 0.828f, 0.063f, 0.070f, 0.006f, 0, 0.98f }, { 0.862f, 0.074f, 0.081f, 0, 0, 1.02f },
    { 0.895f, 0.078f, 0.086f, -0.003f, 0, 1.0f }, { 0.925f, 0.075f, 0.084f, -0.006f, 0, 1.0f }, { 0.955f, 0.058f, 0.066f, -0.008f, 0, 1.0f }, { 0.974f, 0.030f, 0.034f, -0.010f, 0, 1.0f }, { 0.980f, 0.003f, 0.003f, -0.010f, 0, 1.0f } };
  if (gm_coarse && !gm_crowd) { loft(SKULL, 10, 16, 0, s); tip_from(at, 0.80f, LOOK_UP), drawn_in(at); return done(); }
  enum { FINE = 28, HALF = 18 };
  const int SEG = gm_crowd ? 16 : 24, ROWS = gm_crowd ? HALF : FINE;
  static const float YF[FINE] = { 0.776f, 0.780f, 0.787f, 0.795f, 0.803f, 0.810f, 0.816f, 0.8195f, 0.8222f, 0.825f, 0.829f, 0.835f, 0.842f, 0.847f, 0.851f, 0.856f, 0.862f, 0.870f, 0.877f, 0.883f, 0.889f, 0.896f, 0.903f, 0.909f, 0.917f, 0.936f, 0.962f, 0.980f }, YH[HALF] = { 0.776f, 0.787f, 0.803f, 0.8135f, 0.819f, 0.8222f, 0.827f, 0.835f, 0.8465f, 0.856f, 0.868f, 0.881f, 0.890f, 0.902f, 0.909f, 0.936f, 0.962f, 0.980f };
  const float *const Y = gm_crowd ? YH : YF;
  int base = M.nv;
  for (int j = 0; j < ROWS; j++)
    for (int i = 0; i <= SEG; i++) {
      float t = (float)(i % SEG) / (float)SEG * 2 - 1, an = PI * (0.42f * t + 0.58f * t * t * t), f = cosf(an) > 0 ? cosf(an) : 0; /* (closer together before than behind) */
      int q = 0;
      while (q < 8 && Y[j] > SKULL[q + 1].y) q++;
      float k = (Y[j] - SKULL[q].y) / (SKULL[q + 1].y - SKULL[q].y), rx = SKULL[q].rx + (SKULL[q + 1].rx - SKULL[q].rx) * k, rz = SKULL[q].rz + (SKULL[q + 1].rz - SKULL[q].rz) * k, cz = SKULL[q].cz + (SKULL[q + 1].cz - SKULL[q].cz) * k;
      float x = sinf(an) * rx, w = f * f * (3 - 2 * f), out = face_out(x, Y[j]) * w;
      vert((v3){ x * (1 + out * 2), Y[j], cz + cosf(an) * rz + out }, (v3){ 0, 1, 0 }, face_tint(x, Y[j], w));
    }
  for (int j = 0; j < ROWS; j++)
    for (int i = 0; i <= SEG; i++) {
#define P_(j_, i_) (v3){ M.p[(base + (j_) * (SEG + 1) + (i_)) * 3], M.p[(base + (j_) * (SEG + 1) + (i_)) * 3 + 1], M.p[(base + (j_) * (SEG + 1) + (i_)) * 3 + 2] }
      v3 nn = cross(sub(P_(j, (i + 1) % SEG), P_(j, (i + SEG - 1) % SEG)), sub(P_(j + 1 < ROWS ? j + 1 : j, i), P_(j > 0 ? j - 1 : j, i)));
#undef P_
      float len = sqrtf(nn.x * nn.x + nn.y * nn.y + nn.z * nn.z) + 1e-9f, *n = M.n + (base + j * (SEG + 1) + i) * 3;
      float sg = nn.x * M.p[(base + j * (SEG + 1) + i) * 3] + nn.z * M.p[(base + j * (SEG + 1) + i) * 3 + 2] + nn.y * (Y[j] - 0.88f) < 0 ? -1.0f : 1.0f;
      n[0] = sg * nn.x / len, n[1] = sg * nn.y / len, n[2] = sg * nn.z / len;
      if (j + 1 < ROWS && i < SEG) { int p = base + j * (SEG + 1) + i, u = p + SEG + 1; tri(p, p + 1, u + 1), tri(p, u + 1, u); }
    }
  for (int i = -1; i <= 1; i += 2) { /* the eyes, under their lids; the ears */
    float x = (float)i;
    ball(x * 0.0295f, 0.8835f, 0.0700f, 0.0135f, 0.0082f, 0.0085f, 8, 0, 0, 0, rgb(1.5f, 1.9f, 2.4f), rgb(1.3f, 1.6f, 2.0f));
    ball(x * 0.0290f, 0.8838f, 0.0768f, 0.0066f, 0.0072f, 0.0032f, 7, 0, 0, 0, rgb(0.05f, 0.04f, 0.04f), rgb(0.05f, 0.04f, 0.04f));
    ball(x * 0.0300f, 0.8900f, 0.0715f, 0.0160f, 0.0032f, 0.0090f, 7, 0, 0, 0, dim(s, 0.45f), dim(s, 0.85f));
    ball(x * 0.079f, 0.870f, -0.004f, 0.009f, 0.023f, 0.015f, 6, 0, 0, 0, dim(s, 0.78f), dim(s, 0.95f));
  }
  tip_from(at, 0.80f, LOOK_UP), drawn_in(at);
  return done();
}
/* an arm in two, so that an elbow can bend: the forearm and the hand, from the elbow (an instance's colour is the skin's) */
t3_geometry *gm_arm(void) {
  col w = rgb(1, 1, 1);
  LOFT(9, 0, w, { -0.138f, 0.0135f, 0.0115f, 0, 0, 0.90f }, { -0.118f, 0.0140f, 0.0122f, 0, 0, 0.96f }, { -0.085f, 0.0180f, 0.0165f, 0, 0, 1.0f }, { -0.048f, 0.0222f, 0.0225f, 0, 0, 1.0f }, { -0.020f, 0.0225f, 0.0232f, -0.001f, 0, 0.92f }, { 0.008f, 0.0180f, 0.0185f, -0.001f, 0, 0.6f });
  ball(0, -0.154f, 0.002f, 0.0105f, 0.022f, 0.0175f, 8, 0, 0, 0, dim(w, 0.92f), w); /* the palm */
  if (gm_coarse) { ball(0, -0.180f, 0.006f, 0.008f, 0.018f, 0.014f, 6, 0, 0, 0, dim(w, 0.8f), w); return done(); }
  for (int i = 0; i < 4; i++) { /* four fingers, a little curled, and the thumb */
    float z = -0.0115f + 0.0085f * (float)i, l = i == 0 ? 0.013f : i == 3 ? 0.016f : 0.0185f;
    ball(-0.002f, -0.170f - l * 0.75f, z + 0.003f, 0.0052f, l, 0.0046f, 6, 0, 0, 0, dim(w, 0.82f), dim(w, 0.98f));
  }
  ball(-0.003f, -0.160f, 0.0195f, 0.0052f, 0.0165f, 0.0062f, 6, 0, 0, 0, dim(w, 0.9f), w);
  return done();
}
/* the sleeve: over the shoulder and the upper arm, bagging at the elbow, its cuff pushed up to just past it */
t3_geometry *gm_sleeve(void) {
  col w = rgb(1, 1, 1);
  ball(0, -GM_ELBOW, -0.001f, 0.0275f, 0.030f, 0.0290f, 8, 0, 0, 0, dim(w, 0.66f), dim(w, 0.92f)); /* (round, so that however it bends there is cloth over the joint) */
  LOFT(11, 0.9f, w, { -0.140f, 0.0240f, 0.0250f, -0.001f, 0.02f, 0.78f }, { -0.128f, 0.0285f, 0.0298f, -0.001f, 0.07f, 0.95f }, { -0.112f, 0.0265f, 0.0275f, 0, 0.09f, 0.74f }, { -0.096f, 0.0305f, 0.0315f, 0.001f, 0.06f, 0.98f },
       { -0.060f, 0.0325f, 0.0345f, 0.001f, 0.03f, 1.0f }, { -0.015f, 0.0335f, 0.0370f, 0, 0.02f, 1.04f }, { 0.010f, 0.0275f, 0.0325f, 0, 0, 1.08f }, { 0.026f, 0.0140f, 0.0180f, 0, 0, 1.08f }, { 0.033f, 0.001f, 0.001f, 0, 0, 1.08f });
  return done();
}
/* a leg in two, so that a knee can bend: the hose's thigh, from the hip */
t3_geometry *gm_leg(void) {
  col t = rgb(0.33f, 0.22f, 0.12f);
  ball(0, -GM_KNEE, 0.001f, 0.0395f, 0.038f, 0.0415f, 8, 0, 0, 0, dim(t, 0.80f), dim(t, 0.95f)); /* the knee */
  LOFT(9, 0.5f, t, { -0.222f, 0.039f, 0.041f, -0.002f, 0.04f, 0.84f }, { -0.195f, 0.041f, 0.043f, -0.001f, 0.07f, 0.84f }, { -0.165f, 0.044f, 0.046f, 0.003f, 0.05f, 1.05f }, { -0.080f, 0.045f, 0.052f, 0.002f, 0.03f, 1.0f }, { -0.020f, 0.036f, 0.047f, 0, 0.02f, 0.9f }, { 0.020f, 0.022f, 0.036f, 0, 0, 0.8f });
  return done();
}
/* and from the knee: the calf, a boot with its top turned down */
t3_geometry *gm_shin(void) {
  col t = rgb(0.33f, 0.22f, 0.12f), b = rgb(0.085f, 0.048f, 0.026f);
  LOFT(9, 0.5f, t, { -0.300f + GM_KNEE, 0.036f, 0.037f, -0.004f, 0, 0.75f }, { -0.240f + GM_KNEE, 0.041f, 0.044f, -0.008f, 0.03f, 0.95f }, { -0.205f + GM_KNEE, 0.0395f, 0.040f, -0.002f, 0.05f, 0.84f }, { -0.190f + GM_KNEE, 0.030f, 0.030f, 0, 0, 0.8f });
  LOFT(9, 0, b, { -0.425f + GM_KNEE, 0.030f, 0.036f, 0, 0, 0.8f }, { -0.395f + GM_KNEE, 0.033f, 0.036f, 0, 0, 1.0f }, { -0.330f + GM_KNEE, 0.040f, 0.042f, -0.004f, 0.04f, 1.2f }, { -0.292f + GM_KNEE, 0.043f, 0.045f, -0.005f, 0.02f, 1.4f }, { -0.290f + GM_KNEE, 0.050f, 0.052f, -0.005f, 0, 2.4f }, { -0.268f + GM_KNEE, 0.050f, 0.052f, -0.005f, 0, 2.7f }, { -0.264f + GM_KNEE, 0.040f, 0.042f, -0.005f, 0, 1.2f });
  ball(0, -0.418f + GM_KNEE, 0.026f, 0.034f, 0.030f, 0.066f, 8, 0, 0, 0, dim(b, 0.6f), dim(b, 1.5f)); /* the foot */
  box(0, -0.44f + GM_KNEE, 0.024f, 0.060f, 0.014f, 0.124f, 0, dim(b, 0.6f));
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

/* a champion: steel edged with gold, a closed helm with a tall crest, a cape (an instance's colour is its people's) */
t3_geometry *gm_armour(void) {
  col st = rgb(0.46f, 0.49f, 0.55f), au = rgb(0.95f, 0.60f, 0.12f), dk = rgb(0.02f, 0.02f, 0.03f);
  LOFT(16, 0, st, { 0.500f, 0.086f, 0.072f, 0, 0, 0.7f }, { 0.540f, 0.092f, 0.078f, 0.004f, 0, 0.9f }, { 0.630f, 0.114f, 0.092f, 0.010f, 0, 1.1f }, { 0.690f, 0.122f, 0.078f, 0.004f, 0, 1.15f }, { 0.735f, 0.070f, 0.058f, 0, 0, 1 }, { 0.775f, 0.052f, 0.052f, 0, 0, 0.8f });
  LOFT(16, 0, au, { 0.492f, 0.084f, 0.070f, 0, 0, 0.8f }, { 0.500f, 0.094f, 0.080f, 0, 0, 1 }, { 0.520f, 0.094f, 0.080f, 0, 0, 1 }, { 0.526f, 0.084f, 0.070f, 0, 0, 0.9f });
  LOFT(16, 0.6f, st, { 0.330f, 0.128f, 0.108f, 0, 0.10f, 0.6f }, { 0.336f, 0.134f, 0.114f, 0, 0.10f, 0.9f }, { 0.420f, 0.110f, 0.092f, 0, 0.06f, 0.95f }, { 0.500f, 0.084f, 0.070f, 0, 0, 0.9f }); /* a skirt of plates */
  for (int i = -1; i <= 1; i += 2) { /* great shoulders */
    ball((float)i * 0.150f, 0.705f, 0, 0.074f, 0.060f, 0.078f, 12, 0, 0, 0, dim(st, 0.6f), dim(st, 1.25f));
    ball((float)i * 0.155f, 0.690f, 0, 0.081f, 0.022f, 0.084f, 12, 0, 0, 0, dim(au, 0.8f), au);
  }
  ball(0, 0.868f, 0.000f, 0.094f, 0.112f, 0.104f, 16, 0, 0, 0, dim(st, 0.7f), dim(st, 1.25f)); /* the helm */
  box(0, 0.858f, 0.096f, 0.104f, 0.016f, 0.020f, 0, dk);
  box(0, 0.790f, 0.098f, 0.016f, 0.130f, 0.018f, 0, au);
  LOFT(16, 0, au, { 0.915f, 0.090f, 0.098f, 0, 0, 0.8f }, { 0.917f, 0.100f, 0.108f, 0, 0, 1 }, { 0.934f, 0.094f, 0.102f, 0, 0, 1 }, { 0.936f, 0.080f, 0.088f, 0, 0, 0.9f });
  for (int i = 0; i < 6; i++) { float a = ((float)i / 5 - 0.35f) * 1.9f; ball(0, 0.890f + cosf(a) * 0.142f, -sinf(a) * 0.150f, 0.022f, 0.066f, 0.052f, 8, 0.10f, 3 + i, 0, rgb(0.75f, 0.28f, 0.03f), rgb(1.0f, 0.66f, 0.10f)); } /* the crest */
  return done();
}
t3_geometry *gm_cape(void) {
  col w = rgb(1, 1, 1);
  for (int i = 0; i < 6; i++)
    for (int j = 0; j < 8; j++) {
      v3 p[4];
      for (int q = 0; q < 4; q++) {
        float u = (float)(i + (q == 1 || q == 2)) / 6, v = (float)(j + (q >= 2)) / 8, a = (u - 0.5f) * 2;
        p[q] = (v3){ a * (0.13f + 0.10f * v), 0.735f - 0.66f * v, -0.070f - 0.14f * v * v - 0.03f * (1 - a * a) + 0.022f * sinf(u * 17) * v };
      }
      float k = 0.75f + 0.3f * sinf((float)i * 2.4f);
      quad(p[0], p[1], p[2], p[3], dim(w, k), dim(w, k)), quad(p[1], p[0], p[3], p[2], dim(w, k * 0.6f), dim(w, k * 0.6f));
    }
  return done();
}
t3_geometry *gm_blade(void) {
  col hot = rgb(3.2f, 1.5f, 0.35f);
  round_(0, -0.10f, 0, 0.014f, 0.014f, 0.16f, 6, 0, rgb(0.15f, 0.07f, 0.03f), rgb(0.2f, 0.1f, 0.04f));
  ball(0, -0.115f, 0, 0.026f, 0.026f, 0.026f, 8, 0, 0, 0, rgb(0.8f, 0.5f, 0.1f), rgb(1, 0.7f, 0.2f));
  box(0, 0.055f, 0, 0.20f, 0.026f, 0.034f, 0, rgb(0.95f, 0.60f, 0.12f));
  box(0, 0.080f, 0, 0.090f, 0.66f, 0.024f, 0, hot);
  round_(0, 0.74f, 0, 0.050f, 0.0f, 0.16f, 4, 0, hot, hot);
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
static v3 unit(v3 v) {
  float l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z) + 1e-6f;
  return (v3){ v.x / l, v.y / l, v.z / l };
}
/* a spray of leaves at o that faces the way `face`, turned roll about it, shading by n */
static void spray(v3 o, float size, v3 face, float roll, v3 n, int cell, col c) {
  v3 f = unit(face), s = unit(cross(fabsf(f.y) > 0.95f ? (v3){ 1, 0, 0 } : (v3){ 0, 1, 0 }, f)), t = cross(f, s);
  float cr = cosf(roll), sr = sinf(roll);
  v3 x = { s.x * cr + t.x * sr, s.y * cr + t.y * sr, s.z * cr + t.z * sr }, y = { t.x * cr - s.x * sr, t.y * cr - s.y * sr, t.z * cr - s.z * sr };
  int i[4];
  for (int k = 0; k < 4; k++) {
    float p = (k & 1 ? 0.5f : -0.5f) * size, q = (k & 2 ? 0.5f : -0.5f) * size;
    uv(cell, k & 1 ? 1 : 0, k & 2 ? 0 : 1);
    i[k] = vert((v3){ o.x + x.x * p + y.x * q, o.y + x.y * p + y.y * q, o.z + x.z * p + y.z * q }, n, c);
  }
  tri(i[0], i[1], i[3]), tri(i[0], i[3], i[2]), tri(i[0], i[3], i[1]), tri(i[0], i[2], i[3]);
}
/* a crown: n sprays over a soft ball about c, rx across and ry up, each facing out of it, dark in its heart and under
 * it. Coarse, for far off: every other one of the very same sprays, and those bigger, so it is the same tree to the eye */
static void crown(v3 c, float rx, float ry, int n, float size, int cell, int cell2, col k) {
  for (int i = 0; i < n; i++) {
    float y = 1 - 1.8f * ((float)i + 0.5f) / (float)n, a = (float)i * 2.39996f + tr(-0.4f, 0.4f), q = sqrtf(1 - y * y), d = tr(0.55f, 1.0f);
    v3 dir = { cosf(a) * q, y, sinf(a) * q }, o = { c.x + dir.x * rx * d, c.y + dir.y * ry * d, c.z + dir.z * rx * d };
    float lit = 0.46f + 0.34f * d + 0.26f * dir.y, hue = tr(0.9f, 1.1f);
    float sz = size * tr(0.8f, 1.15f), j0 = tr(-0.45f, 0.45f), j1 = tr(-0.3f, 0.3f), j2 = tr(-0.45f, 0.45f), roll = tr(0, 6.28f);
    if (gm_coarse && (i & 1)) continue;
    spray(o, sz * (gm_coarse ? 1.30f : 1), (v3){ dir.x + j0, fmaxf(dir.y, 0) + 0.75f + j1, dir.z + j2 }, roll, (v3){ dir.x * 0.9f, dir.y * 0.9f + 0.75f, dir.z * 0.9f }, i % 3 ? cell : cell2, (col){ k.r * lit * hue, k.g * lit, k.b * lit });
  }
}
/* a shrub's lobe: leaves thick over a dark heart that nothing shows through */
static void lobe(v3 c, float rx, float ry, float rz, int n, float size, int cell, col k) {
  if (gm_coarse) n = n * 3 / 5, size *= 1.25f;
  uv(L_PLAIN, 0.5f, 0.5f);
  bool was = gm_coarse;
  gm_coarse = false;
  ball(c.x, c.y, c.z, rx * 0.70f, ry * 0.74f, rz * 0.70f, 7, 0.3f, n, 0.15f, (col){ 0.020f, 0.036f, 0.010f }, (col){ 0.055f, 0.105f, 0.025f });
  gm_coarse = was;
  for (int i = 0; i < n; i++) {
    float y = 1 - 1.45f * ((float)i + 0.5f) / (float)n, a = (float)i * 2.39996f + tr(-0.3f, 0.3f), q = sqrtf(1 - y * y), d = tr(0.80f, 1.06f);
    v3 dir = { cosf(a) * q, y, sinf(a) * q };
    float lit = 0.62f + 0.40f * (dir.y * 0.5f + 0.5f) + tr(-0.10f, 0.10f), hue = tr(0.85f, 1.12f);
    spray((v3){ c.x + dir.x * rx * d, c.y + dir.y * ry * d, c.z + dir.z * rz * d }, size * tr(0.75f, 1.2f), (v3){ dir.x + tr(-0.4f, 0.4f), fmaxf(dir.y, -0.1f) + 0.45f + tr(-0.3f, 0.3f), dir.z + tr(-0.4f, 0.4f) }, tr(0, 6.28f), (v3){ dir.x, dir.y + 0.6f, dir.z }, cell, (col){ k.r * lit * hue, k.g * lit, k.b * lit });
  }
}
/* a blade of grass from (x, z): h tall, w wide at its foot, leaning out the way yaw by lean of its height */
static void blade(float x, float z, float h, float w, float yaw, float lean, col c0, col c1) {
  float sy = sinf(yaw), cy = cosf(yaw), hw = w * 0.5f;
  v3 rt = { cy * hw, 0, -sy * hw }, n = { sy * 0.35f, 1, cy * 0.35f };
  col cm = { c0.r + (c1.r - c0.r) * 0.6f, c0.g + (c1.g - c0.g) * 0.6f, c0.b + (c1.b - c0.b) * 0.6f };
  uv(L_PLAIN, 0.5f, 0.5f);
  v3 b = { x, -0.03f, z }, m = { x + sy * lean * h * 0.38f, h * 0.62f, z + cy * lean * h * 0.38f }, t = { x + sy * lean * h, h * (1 - 0.25f * lean), z + cy * lean * h };
  int b0 = vert((v3){ b.x - rt.x, b.y, b.z - rt.z }, n, c0), b1 = vert((v3){ b.x + rt.x, b.y, b.z + rt.z }, n, c0), ti = vert(t, n, c1);
  if (gm_coarse) { tri(b0, b1, ti), tri(b0, ti, b1); return; }
  int m0 = vert((v3){ m.x - rt.x * 0.8f, m.y, m.z - rt.z * 0.8f }, n, cm), m1 = vert((v3){ m.x + rt.x * 0.8f, m.y, m.z + rt.z * 0.8f }, n, cm);
  tri(b0, b1, m1), tri(b0, m1, m0), tri(m0, m1, ti);
  tri(b0, m1, b1), tri(b0, m0, m1), tri(m0, ti, m1);
}
/* a frond of fern: leaflets either side of a stem that arches over */
static void frond(float yaw, float len, float h, col c) {
  float sy = sinf(yaw), cy = cosf(yaw);
  enum { N = 9 };
  uv(L_PLAIN, 0.5f, 0.5f);
  for (int i = 0; i < N; i++) {
    float t = (float)i / N, t2 = ((float)i + 0.75f) / N, w = 0.36f * len * sinf((0.12f + 0.88f * t) * PI) * tr(0.8f, 1.1f);
    v3 p = { sy * len * t, 0.02f + h * sinf(t * 2.4f), cy * len * t }, q = { sy * len * t2, 0.02f + h * sinf(t2 * 2.4f), cy * len * t2 };
    for (int s = -1; s <= 1; s += 2) {
      v3 o = { q.x + cy * (float)s * w + sy * len * 0.10f, q.y - 0.18f * w, q.z - sy * (float)s * w + cy * len * 0.10f };
      col k = dim(c, 0.55f + 0.65f * t);
      v3 n = { sy * 0.3f, 1, cy * 0.3f };
      int i0 = vert(p, n, dim(k, 0.7f)), i1 = vert(q, n, dim(k, 0.8f)), i2 = vert(o, n, dim(k, 1.2f));
      tri(i0, i1, i2), tri(i0, i2, i1);
    }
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
      crown(t, tr(0.42f, 0.54f), tr(0.30f, 0.40f), 14, 0.50f, L_OAK, L_OAK, (col){ 1.35f, 1.35f, 1.1f });
    }
    break;
  }
  case GM_BIRCH: {
    float lx = tr(-0.16f, 0.16f);
    for (int q = 0; q < 1 + seed % 2; q++) {
      float ox = q * 0.22f;
      limb((v3){ ox, -0.3f, 0 }, (v3){ ox + lx, 2.9f, tr(-0.1f, 0.1f) }, 0.075f, 0.02f, (v3){ tr(-0.08f, 0.08f), 0, tr(-0.08f, 0.08f) }, L_BARK_PALE, w);
      for (int i = 0; i < 5; i++) crown((v3){ ox + lx * (0.4f + 0.14f * (float)i) + tr(-0.18f, 0.18f), 1.25f + 0.42f * (float)i, tr(-0.18f, 0.18f) }, 0.48f - 0.06f * (float)i, 0.36f, 11, 0.52f, L_BIRCH, L_BIRCH, (col){ 1.0f, 1.08f, 0.9f });
    }
    break;
  }
  case GM_APPLE:
    limb((v3){ 0, -0.3f, 0 }, (v3){ tr(-0.15f, 0.15f), 0.78f, 0 }, 0.09f, 0.06f, (v3){ 0.07f, 0, 0.04f }, L_BARK, w);
    for (int i = 0; i < 3; i++) { float a = (float)i * 2.1f + tr(0, 0.5f); crown((v3){ cosf(a) * 0.34f, 1.15f + 0.12f * (float)i, sinf(a) * 0.34f }, 0.48f, 0.40f, 16, 0.46f, seed ? L_OAK2 : L_HAW, seed ? L_OAK2 : L_HAW, (col){ 1.3f, 1.3f, 1.2f }); }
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
        float tip = tr(-0.1f, 0.1f);
        if (gm_coarse && (i + j) % 3 == 1 && n > 4) continue; /* (from afar, two of each three, broader) */
        card((v3){ cosf(a) * 0.04f, y + 0.12f, sinf(a) * 0.04f }, rr * (gm_coarse && n > 4 ? 1.30f : 1.02f), rr * 1.28f, PI * 0.5f - a + PI, 1.02f + 0.1f * t + tip, (v3){ cosf(a) * 0.8f, 0.8f, sinf(a) * 0.8f }, i & 1 ? L_SPRUCE : L_SPRUCE2, (col){ lit * 1.75f, lit * 1.7f, lit * 1.35f }, true);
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
      crown(t, 0.46f, 0.24f, 12, 0.58f, L_PINE, L_PINE, (col){ 1.9f, 1.9f, 1.6f });
    }
    break;
  }
  case GM_WILLOW:
    limb((v3){ 0, -0.3f, 0 }, (v3){ 0.12f, 1.25f, 0 }, 0.17f, 0.11f, (v3){ 0.08f, 0, 0.05f }, L_BARK, w);
    crown((v3){ 0.1f, 2.05f, 0 }, 0.70f, 0.42f, 22, 0.58f, L_BIRCH, L_OAK, (col){ 1.0f, 1.05f, 0.8f });
    for (int i = 0; i < 9; i++) { /* its boughs, hanging all round in curtains of leaves: thick above, and thin below */
      float a = (float)i * 0.698f + tr(-0.15f, 0.15f), q = tr(0.72f, 0.90f), y = tr(1.75f, 1.95f), x = 0.1f + cosf(a) * q, z = sinf(a) * q;
      crown((v3){ x, y, z }, 0.30f, 0.32f, 6, 0.46f, L_BIRCH, L_BIRCH, (col){ 0.95f, 1.05f, 0.75f });
      crown((v3){ x * 1.12f, y - 0.48f, z * 1.12f }, 0.20f, 0.30f, 5, 0.36f, L_BIRCH, L_BIRCH, (col){ 0.80f, 0.95f, 0.62f });
    }
    break;
  case GM_BUSH:
    for (int i = 0; i < 3; i++) {
      float a = (float)i * 2.1f + (float)seed, d = i ? 0.22f : 0, k = i ? tr(0.65f, 0.85f) : 1;
      lobe((v3){ cosf(a) * d, 0.20f * k, sinf(a) * d }, 0.34f * k, 0.29f * k, 0.34f * k, i ? 16 : 28, 0.29f, seed % 2 ? L_HAW : L_OAK, seed % 2 ? (col){ 1.15f, 1.2f, 1.0f } : (col){ 1.45f, 1.5f, 1.2f });
    }
    break;
  case GM_HEDGE: /* a clipped length along x */
    for (int i = 0; i < 4; i++) lobe((v3){ -0.39f + 0.26f * (float)i, 0.17f + tr(-0.015f, 0.015f), tr(-0.02f, 0.02f) }, 0.20f, 0.20f + tr(-0.01f, 0.02f), 0.155f, 15, 0.19f, L_HAW, (col){ 0.95f, 1.1f, 0.9f });
    break;
  case GM_TUFT:
  case GM_LONG: {
    bool tall = kind == GM_LONG;
    int n = tall ? 30 : 22;
    if (gm_coarse) n /= 2;
    for (int i = 0; i < n; i++) {
      float a = tr(0, 2 * PI), d = sqrtf(tr(0, 1)) * (tall ? 0.15f : 0.17f), out = d / 0.17f, h = (tall ? tr(0.20f, 0.36f) : tr(0.07f, 0.17f)) * (1.15f - 0.35f * out), k = tr(0.8f, 1.15f);
      col foot = tall ? (col){ 0.11f * k, 0.15f * k, 0.035f } : (col){ 0.045f * k, 0.125f * k, 0.020f }, tip = tall ? (col){ 0.52f * k, 0.46f * k, 0.16f * k } : (col){ 0.21f * k, 0.40f * k, 0.075f * k };
      float w = (gm_coarse ? 1.9f : 1) * (tall ? 0.015f : 0.019f), yaw = a + tr(-0.7f, 0.7f), lean = (tall ? 0.22f : 0.35f) + 0.50f * out * tr(0.4f, 1.0f);
      blade(cosf(a) * d, sinf(a) * d, h, w, PI * 0.5f - yaw, lean, foot, tip);
      if (tall && !gm_coarse && i % 2) { /* its ear */
        float y = PI * 0.5f - yaw, sy = sinf(y), cy = cosf(y);
        v3 t = { cosf(a) * d + sy * lean * h, h * (1 - 0.25f * lean), sinf(a) * d + cy * lean * h };
        uv(L_PLAIN, 0.5f, 0.5f);
        ball(t.x, t.y, t.z, 0.011f, 0.030f, 0.011f, 4, 0, 0, 0, (col){ 0.40f, 0.31f, 0.10f }, (col){ 0.66f, 0.55f, 0.24f });
      }
    }
    break;
  }
  case GM_FERN:
    for (int i = 0; i < 9; i++) frond((float)i * 0.698f + tr(-0.2f, 0.2f), tr(0.27f, 0.40f), tr(0.10f, 0.20f), (col){ 0.10f, 0.26f * tr(0.85f, 1.1f), 0.035f });
    break;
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
t3_geometry *gm_flowers(void) { /* a drift of wild flowers: daisies and buttercups, a poppy or two, in their own leaves */
  static const col C[4] = { { 0.92f, 0.90f, 0.84f }, { 0.95f, 0.70f, 0.06f }, { 0.80f, 0.10f, 0.06f }, { 0.50f, 0.34f, 0.80f } };
  TR = 4711;
  tr(0, 1);
  for (int i = 0; i < 26; i++) {
    float a = tr(0, 2 * PI), r = sqrtf(tr(0, 1)) * 0.46f * tr(0.5f, 1), x = cosf(a) * r, z = sinf(a) * r, h = tr(0.07f, 0.16f);
    int k = i % 13 == 5 ? 2 : i % 9 == 4 ? 3 : i % 3 == 0 ? 1 : 0;
    float s = k == 2 ? 0.040f : k == 1 ? 0.023f : 0.031f;
    for (int q = 0; q < 3; q++) blade(x, z, h * tr(0.5f, 0.9f), 0.012f, tr(0, 6.28f), tr(0.2f, 0.7f), rgb(0.05f, 0.14f, 0.02f), rgb(0.16f, 0.34f, 0.06f));
    blade(x, z, h, 0.007f, a, 0.02f, rgb(0.06f, 0.16f, 0.03f), rgb(0.12f, 0.26f, 0.05f));
    float tx = tr(-0.35f, 0.35f), tz = tr(-0.35f, 0.35f), t0 = tr(0, 6.28f);
    v3 n = { tx, 1, tz };
    int c = vert((v3){ x, h + 0.006f, z }, n, k == 0 ? C[1] : dim(C[k], k == 2 ? 0.25f : 0.8f));
    enum { P = 5 };
    for (int p = 0; p < P; p++) { /* petals, each a kite */
      float b0 = t0 + ((float)p - 0.42f) / P * 2 * PI, bm = t0 + (float)p / P * 2 * PI, b1 = t0 + ((float)p + 0.42f) / P * 2 * PI;
#define PETAL(b_, r_, y_) (v3){ x + cosf(b_) * (r_), h + (y_) - (cosf(b_) * tx + sinf(b_) * tz) * (r_), z + sinf(b_) * (r_) }
      col pc = dim(C[k], tr(0.85f, 1.05f));
      int i0 = vert(PETAL(b0, s * 0.80f, 0), n, pc), i1 = vert(PETAL(bm, s * 1.15f, 0.004f), n, pc), i2 = vert(PETAL(b1, s * 0.80f, 0), n, pc);
      tri(c, i1, i0), tri(c, i2, i1), tri(c, i0, i1), tri(c, i1, i2);
    }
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
  col wood = rgb(0.36f, 0.20f, 0.09f), in = rgb(0.20f, 0.12f, 0.06f), sail = rgb(0.86f, 0.80f, 0.66f), dyed = rgb(0.50f, 0.17f, 0.09f);
  enum { NT = 12, NA = 8 };
  for (int side = 0; side < 2; side++) { /* the hull's planks, outside and in */
    int base = M.nv;
    for (int j = 0; j <= NT; j++)
      for (int i = 0; i <= NA; i++) {
        float t = (float)j / NT * 2 - 1, an = (float)i / NA * PI, taper = t > 0 ? t : t * 0.86f, w = 0.27f * sqrtf(fmaxf(0, 1 - powf(fabsf(taper), 2.3f))) * (side ? 0.88f : 1), d = (0.20f - 0.06f * t * t) * (side ? 0.42f : 1), y0 = 0.13f + 0.11f * t * t;
        float c = cosf(an), q = sinf(an);
        col k = dim(side ? in : wood, (i & 1 ? 0.86f : 1.0f) * (0.75f + 0.35f * (1 - q)));
        vert((v3){ c * w, y0 - q * d, t * 0.72f }, (v3){ side ? -c : c, side ? q : -q * 0.7f + 0.2f, side ? 0 : t * 0.5f }, k);
      }
    for (int j = 0; j < NT; j++)
      for (int i = 0; i < NA; i++) {
        int p = base + j * (NA + 1) + i, q = p + NA + 1;
        if (side) tri(p, q + 1, q), tri(p, p + 1, q + 1);
        else tri(p, q, q + 1), tri(p, q + 1, p + 1);
      }
  }
  for (int i = -1; i <= 1; i++) box(0, 0.10f, (float)i * 0.30f, 0.44f - 0.06f * (float)(i * i), 0.022f, 0.085f, 0, rgb(0.42f, 0.27f, 0.13f));
  round_(0, -0.02f, 0.14f, 0.024f, 0.014f, 1.50f, 8, 0, in, wood);
  limb((v3){ -0.36f, 1.33f, 0.16f }, (v3){ 0.36f, 1.33f, 0.1601f }, 0.014f, 0.014f, (v3){ 0, 0.01f, 0 }, L_PLAIN, wood);
  enum { NU = 8, NV = 9 };
  for (int side = 0; side < 2; side++) { /* a full sail, a broad stripe across it */
    int base = M.nv;
    for (int j = 0; j <= NV; j++)
      for (int i = 0; i <= NU; i++) {
        float v = (float)j / NV, u = (float)i / NU * 2 - 1, hw = 0.35f + 0.06f * (1 - v), full = 0.22f * sinf(v * PI * 0.92f + 0.1f) * (1 - 0.75f * u * u), foot = j == 0 ? 0.05f * (1 - u * u) : 0;
        col k = dim(j >= 4 && j <= 6 ? dyed : sail, (0.86f + 0.14f * cosf(u * 9)) * (side ? 0.8f : 1));
        vert((v3){ u * hw, 0.36f + 0.96f * v + foot, 0.16f + full + (side ? -0.004f : 0) }, (v3){ u * 0.6f * (side ? -1.0f : 1.0f), 0.15f, side ? -1.0f : 1.0f }, k);
      }
    for (int j = 0; j < NV; j++)
      for (int i = 0; i < NU; i++) {
        int p = base + j * (NU + 1) + i, q = p + NU + 1;
        if (side) tri(p, q + 1, p + 1), tri(p, q, q + 1);
        else tri(p, p + 1, q + 1), tri(p, q + 1, q);
      }
  }
  return done();
}
/* a cap of hair over the skull, combed: from its hem (a share of the way down the head: a fringe before, the nape
 * behind) to the crown */
static void scalp(float fringe, float nape, float thick, float seed, col w) {
  int seg = gm_coarse ? 9 : 34, rows = gm_coarse ? 4 : 7, base = M.nv;
  for (int j = 0; j <= rows; j++)
    for (int i = 0; i <= seg; i++) {
      float ph = (float)(i % seg) / (float)seg * 2 * PI, front = sinf(ph) * 0.5f + 0.5f; /* +z is the face */
      float low = nape + (fringe - nape) * front * front * (3 - 2 * front), v = low * (float)j / (float)rows; /* 0 the crown, 1 the chin */
      float th = v * PI, comb = gm_coarse ? 0.55f * cosf(9 * ph + seed + v * 3) + 0.45f * cosf(14 * ph - seed * 2 + v * 4) : 0.42f * cosf(9 * ph + seed + v * 5) + 0.33f * cosf(17 * ph - seed * 2 + v * 7) + 0.30f * (hashf(i % seg, (int)(seed * 7)) * 2 - 1), r = 1 + thick * (0.9f + 0.35f * comb * (0.4f + 0.6f * (float)j / (float)rows));
      v3 d = { sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
      col c = dim(w, (0.80f + (gm_coarse ? 0.22f : 0.34f) * comb) * (0.72f + 0.34f * (d.y * 0.5f + 0.5f)));
      vert((v3){ d.x * 0.079f * r, 0.886f + d.y * 0.096f * r, -0.006f + d.z * 0.087f * r }, (v3){ d.x + 0.25f * comb * -sinf(ph), d.y, d.z + 0.25f * comb * cosf(ph) }, c);
    }
  for (int j = 0; j < rows; j++)
    for (int i = 0; i < seg; i++) {
      int p = base + j * (seg + 1) + i, q = p + seg + 1;
      tri(p, p + 1, q + 1), tri(p, q + 1, q);
      if (j == rows - 1) tri(p, q + 1, p + 1), tri(p, q, q + 1);
    }
}
t3_geometry *gm_hair(int kind) {
  col w = rgb(1, 1, 1);
  int at = M.nv;
  switch (kind) {
  case 0: /* short */
  case 4: /* and a beard */
    scalp(0.36f, 0.62f, 0.13f, 1.0f, w);
    if (kind == 4) LOFT(12, 2.0f, w, { 0.748f, 0.012f, 0.012f, 0.056f, 0.1f, 0.6f }, { 0.765f, 0.038f, 0.034f, 0.046f, 0.1f, 0.75f }, { 0.795f, 0.058f, 0.058f, 0.026f, 0.08f, 0.85f }, { 0.820f, 0.072f, 0.074f, 0.010f, 0.05f, 0.8f }, { 0.838f, 0.077f, 0.0805f, 0.001f, 0.02f, 0.7f });
    break;
  case 1: /* long, down the back, parted before the face */
    scalp(0.30f, 0.80f, 0.16f, 2.2f, w);
    LOFT(14, 4.0f, w, { 0.590f, 0.030f, 0.016f, -0.088f, 0.1f, 0.55f }, { 0.640f, 0.066f, 0.030f, -0.090f, 0.12f, 0.72f }, { 0.720f, 0.084f, 0.040f, -0.078f, 0.12f, 0.85f }, { 0.800f, 0.088f, 0.052f, -0.056f, 0.10f, 0.95f }, { 0.870f, 0.086f, 0.060f, -0.040f, 0.06f, 1.0f });
    for (int i = -1; i <= 1; i += 2) ball((float)i * 0.080f, 0.835f, 0.018f, 0.020f, 0.075f, 0.026f, 7, 0.1f, 4, 0, dim(w, 0.65f), dim(w, 0.95f));
    break;
  case 2: /* drawn up in a bun */
    scalp(0.31f, 0.66f, 0.11f, 3.1f, w);
    ball(0, 0.968f, -0.062f, 0.044f, 0.040f, 0.042f, 9, 0.10f, 2, 0, dim(w, 0.7f), dim(w, 1.05f));
    for (int i = -1; i <= 1; i += 2) ball((float)i * 0.080f, 0.850f, 0.026f, 0.010f, 0.036f, 0.012f, 5, 0, 0, 0, dim(w, 0.7f), dim(w, 0.9f)); /* a wisp */
    break;
  default: /* a straw hat, its brim dipped, over short hair */
    LOFT(20, 1.0f, rgb(0.86f, 0.70f, 0.38f), { 0.906f, 0.002f, 0.002f, -0.006f, 0, 0.45f }, { 0.900f, 0.158f, 0.164f, -0.006f, 0.02f, 0.62f }, { 0.904f, 0.164f, 0.170f, -0.006f, 0.02f, 0.95f }, { 0.916f, 0.120f, 0.126f, -0.006f, 0.01f, 1.0f }, { 0.926f, 0.094f, 0.100f, -0.006f, 0, 0.92f });
    LOFT(16, 0, rgb(0.15f, 0.085f, 0.045f), { 0.922f, 0.096f, 0.102f, -0.006f, 0, 1 }, { 0.946f, 0.092f, 0.098f, -0.006f, 0, 1.1f });
    LOFT(16, 2.0f, rgb(0.92f, 0.77f, 0.45f), { 0.944f, 0.091f, 0.097f, -0.006f, 0.01f, 0.9f }, { 0.978f, 0.083f, 0.089f, -0.006f, 0.02f, 1.0f }, { 1.000f, 0.062f, 0.066f, -0.006f, 0.02f, 1.06f }, { 1.006f, 0.030f, 0.032f, -0.006f, 0, 0.98f }, { 1.005f, 0.002f, 0.002f, -0.006f, 0, 0.9f });
    LOFT(12, 1.5f, rgb(0.20f, 0.12f, 0.06f), { 0.840f, 0.074f, 0.060f, -0.028f, 0.05f, 0.6f }, { 0.862f, 0.083f, 0.070f, -0.026f, 0.05f, 0.9f }, { 0.910f, 0.084f, 0.074f, -0.022f, 0.03f, 1.0f });
    break;
  }
  tip_from(at, 0.80f, LOOK_UP), drawn_in(at);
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
  for (int i = 0; i < 9; i++) { float t = (float)i / 8; ball(0, 0.02f + 0.10f * t * t, -0.03f - 0.15f * t, 0.020f + 0.016f * sinf(t * 2.6f), 0.026f + 0.012f * sinf(t * 2.6f), 0.036f, 7, 0, 0, 0, i >= 7 ? w : k, i >= 7 ? w : k); }
  return done();
}
/* the line's sag, x along it from its middle */
static float line_y(float x) { return 0.765f - 0.060f * (1 - x * x / (0.95f * 0.95f)); }
t3_geometry *gm_washing(void) { /* along x: two posts and a line; a bench at one end, a ball left out, the basket */
  col wood = rgb(0.28f, 0.18f, 0.10f);
  for (int i = -1; i <= 1; i += 2) {
    round_((float)i * 0.95f, -0.3f, 0, 0.034f, 0.026f, 1.10f, 7, 0, dim(wood, 0.8f), dim(wood, 1.15f));
    round_((float)i * 0.95f, 0.75f, 0, 0.034f, 0.030f, 0.05f, 7, 0, wood, dim(wood, 1.3f));
    limb((v3){ (float)i * 0.95f, 0.50f, 0 }, (v3){ (float)i * 1.20f, -0.1f, 0.02f }, 0.006f, 0.006f, (v3){ 0, 0, 0 }, L_PLAIN, rgb(0.50f, 0.44f, 0.32f)); /* its stay */
  }
  for (int i = 0; i < 14; i++) {
    float x0 = -0.95f + 1.9f * (float)i / 14, x1 = -0.95f + 1.9f * (float)(i + 1) / 14;
    limb((v3){ x0, line_y(x0), 0 }, (v3){ x1, line_y(x1), 0.0001f }, 0.007f, 0.007f, (v3){ 0, 0, 0 }, L_PLAIN, rgb(0.55f, 0.50f, 0.40f));
  }
  round_(-0.45f, 0, 0.42f, 0.10f, 0.14f, 0.13f, 10, 0, rgb(0.28f, 0.17f, 0.07f), rgb(0.50f, 0.34f, 0.15f)); /* the basket, what is left in it */
  ball(-0.45f, 0.13f, 0.42f, 0.12f, 0.05f, 0.12f, 9, 0.35f, 5, 0.3f, rgb(0.55f, 0.53f, 0.48f), rgb(0.78f, 0.76f, 0.70f));
  box(1.45f, 0.17f, 0, 0.62f, 0.035f, 0.20f, 0.2f, dim(wood, 1.5f));
  for (int i = -1; i <= 1; i += 2) box(1.45f + 0.22f * (float)i, -0.2f, -0.04f * (float)i, 0.05f, 0.38f, 0.16f, 0.2f, wood);
  ball(1.15f, 0.06f, 0.5f, 0.06f, 0.06f, 0.06f, 8, 0, 0, 0, rgb(0.45f, 0.10f, 0.08f), rgb(0.60f, 0.16f, 0.12f));
  return done();
}
/* a cloth that hangs from (x0, y0) to (x1, y1), h long, w1 the share of its width at the hem: it falls in folds, the
 * deeper the lower, and sags between its pegs */
static void hung(float x0, float y0, float x1, float y1, float h, float w1, float seed, col c) {
  enum { NX = 10, NY = 6 };
  for (int side = 0; side < 2; side++) {
    int base = M.nv;
    for (int j = 0; j <= NY; j++)
      for (int i = 0; i <= NX; i++) {
        float u = (float)i / NX, t = (float)j / NY, xm = (x0 + x1) * 0.5f, k = 1 + (w1 - 1) * t;
        float ph = u * 14.0f * (x1 - x0) / 0.36f + seed, deep = 0.007f + 0.026f * t;
        float z = cosf(ph) * deep + 0.014f * sinf(u * 5 + seed * 3) * t, dz = -sinf(ph) * deep * 14.0f / 0.36f;
        float peg = sinf(u * PI) * 0.022f * (1 - t * 0.7f), hem = j == NY ? 0.008f * cosf(ph * 0.7f + 1) : 0;
        float shade = 0.80f + 0.20f * cosf(ph) * (0.4f + 0.6f * t);
        if (j == NY) shade *= 0.86f;
        vert((v3){ xm + (x0 + (x1 - x0) * u - xm) * k, y0 + (y1 - y0) * u - peg - h * t + hem, z + (side ? -0.002f : 0.002f) }, (v3){ -dz * (side ? -0.6f : 0.6f), 0.2f, side ? -1.0f : 1.0f }, dim(c, shade));
      }
    for (int j = 0; j < NY; j++)
      for (int i = 0; i < NX; i++) {
        int p = base + j * (NX + 1) + i, q = p + NX + 1;
        if (side) tri(p, p + 1, q + 1), tri(p, q + 1, q);
        else tri(p, q + 1, p + 1), tri(p, q, q + 1);
      }
  }
}
t3_geometry *gm_wash(void) { /* what hangs on the line: y 0 at the posts' tops, so it swings the more the lower */
  col linen = rgb(0.80f, 0.77f, 0.69f), blue = rgb(0.13f, 0.22f, 0.40f), rust = rgb(0.42f, 0.16f, 0.09f), cream = rgb(0.72f, 0.64f, 0.46f), moss = rgb(0.22f, 0.27f, 0.13f);
#define L_(x) (line_y(x) - 0.765f)
#define HUNG(a, b, h, w, seed, c) hung(a, L_(a), b, L_(b), h, w, seed, c)
  HUNG(-0.88f, -0.46f, 0.50f, 0.97f, 1, linen); /* a sheet */
  HUNG(-0.36f, -0.12f, 0.27f, 1.12f, 2, blue);  /* a shirt, and its sleeves */
  hung(-0.43f, L_(-0.40f) - 0.012f, -0.35f, L_(-0.36f) - 0.004f, 0.21f, 0.8f, 3, dim(blue, 0.9f)), hung(-0.13f, L_(-0.12f) - 0.004f, -0.05f, L_(-0.08f) - 0.012f, 0.21f, 0.8f, 4, dim(blue, 0.9f));
  HUNG(0.04f, 0.21f, 0.09f, 1.0f, 5, moss); /* breeches */
  hung(0.035f, L_(0.1f) - 0.08f, 0.125f, L_(0.1f) - 0.08f, 0.24f, 0.8f, 6, moss), hung(0.125f, L_(0.1f) - 0.08f, 0.215f, L_(0.1f) - 0.08f, 0.24f, 0.8f, 7, moss);
  HUNG(0.30f, 0.50f, 0.30f, 1.25f, 8, rust); /* a child's smock */
  for (int i = 0; i < 4; i++) HUNG(0.555f + 0.075f * (float)i, 0.605f + 0.075f * (float)i, 0.12f + 0.01f * (float)(i & 1), 0.8f, (float)i, i < 2 ? cream : dim(linen, 0.8f)); /* stockings */
#undef HUNG
#undef L_
  for (int i = 0; i < 9; i++) { /* pegs */
    static const float P[9] = { -0.87f, -0.47f, -0.35f, -0.13f, 0.05f, 0.20f, 0.31f, 0.49f, 0.58f };
    box(P[i], line_y(P[i]) - 0.765f - 0.014f, 0, 0.010f, 0.034f, 0.022f, 0, rgb(0.46f, 0.32f, 0.17f));
  }
  return done();
}
t3_geometry *gm_sheep(void) {
  col w = rgb(0.86f, 0.82f, 0.72f), k = rgb(0.07f, 0.06f, 0.055f);
  ball(0, 0.38f, 0, 0.16f, 0.16f, 0.24f, 12, 0.10f, 31, 0, dim(w, 0.6f), w);
  for (int i = 0; i < 26; i++) { /* the fleece, in tufts */
    float y = 1 - 1.7f * ((float)i + 0.5f) / 26, a = (float)i * 2.39996f, q = sqrtf(1 - y * y);
    ball(cosf(a) * q * 0.135f, 0.38f + y * 0.135f, sinf(a) * q * 0.215f, 0.055f, 0.050f, 0.058f, 6, 0.15f, i, 0, dim(w, 0.68f), dim(w, 0.94f + 0.06f * y));
  }
  ball(0, 0.535f, 0.235f, 0.045f, 0.030f, 0.045f, 6, 0.2f, 3, 0, dim(w, 0.8f), w);
  for (int i = -1; i <= 1; i += 2) ball((float)i * 0.072f, 0.475f, 0.250f, 0.036f, 0.014f, 0.018f, 5, 0, 0, 0, k, dim(k, 1.6f));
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
t3_geometry *gm_ladder(void) {
  col w = rgb(0.46f, 0.31f, 0.16f);
  for (int i = -1; i <= 1; i += 2) limb((v3){ (float)i * 0.085f, -0.04f, 0.36f }, (v3){ (float)i * 0.075f, 1.35f, 0 }, 0.016f, 0.014f, (v3){ 0, 0, 0 }, L_PLAIN, w);
  for (int i = 0; i < 8; i++) { float t = (0.6f + (float)i) / 8.2f; box(0, -0.04f + 1.39f * t, 0.36f * (1 - t), 0.16f, 0.020f, 0.022f, 0, dim(w, i & 1 ? 1.1f : 0.95f)); }
  return done();
}
t3_geometry *gm_planks(void) {
  for (int i = 0; i < 7; i++) box(0.04f * (hashf(i, 3) - 0.5f), 0.035f * (float)(i / 3), -0.10f + 0.095f * (float)(i % 3) + 0.03f * (float)(i / 3), 0.62f + 0.1f * hashf(i, 5), 0.032f, 0.085f, 0.06f * (hashf(i, 9) - 0.5f), dim(rgb(0.52f, 0.36f, 0.19f), 0.85f + 0.3f * hashf(i, 2)));
  return done();
}
t3_geometry *gm_patch(void) {
  for (int i = 0; i < 4; i++) box(0.02f * (hashf(i, 4) - 0.5f), -0.02f, -0.15f + 0.10f * (float)i, 0.40f + 0.06f * hashf(i, 8), 0.045f, 0.092f, 0.05f * (hashf(i, 1) - 0.5f), dim(rgb(0.62f, 0.44f, 0.24f), 0.85f + 0.3f * hashf(i, 6)));
  for (int i = 0; i < 8; i++) box((i & 1 ? 0.15f : -0.15f), 0.024f, -0.15f + 0.10f * (float)(i / 2), 0.014f, 0.008f, 0.014f, 0, rgb(0.08f, 0.08f, 0.09f));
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
  enum { N = 12, NY = 4 };
  for (int side = 0; side < 2; side++) {
    int base = M.nv;
    for (int i = 0; i <= N; i++)
      for (int j = 0; j <= NY; j++) {
        float x = (float)i / N, t = (float)j / NY * 2 - 1, y = t * 0.30f * (1 - 0.22f * x), notch = i == N ? (1 - fabsf(t)) * 0.16f : 0; /* (its fly cut in a swallow's tail) */
        float k = (j == 0 || j == NY ? 0.72f : 1.0f) * (i == 0 ? 0.6f : 1.0f);
        vert((v3){ x - notch, y - 0.05f * x * x, side ? -0.004f : 0.004f }, (v3){ 0, 0.25f, side ? -1.0f : 1.0f }, rgb(k, k, k));
      }
    for (int i = 0; i < N; i++)
      for (int j = 0; j < NY; j++) {
        int p = base + i * (NY + 1) + j, b = p + 1, c = p + NY + 1, d = c + 1;
        if (side) tri(p, b, d), tri(p, d, c);
        else tri(p, d, b), tri(p, c, d);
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
