/* Groundswell's 3D view (view.h).
 *
 *   the land     GS_CHUNKS x GS_CHUNKS meshes, each a chunk of the world two quads a tile. The shown heights ease
 *                toward the lattice's (smoothed one half tile, so flats stay flat and ridges round off), so a raised
 *                point swells up out of the ground. Drawn by shaders/gsland.mjs: grass on the flats (a lighter green
 *                on ground flat enough to settle), rock on the slopes, sand at the shore, snow on the peaks, crops in
 *                rows on a settlement's fields; the `gs` attribute carries crop, wet and flat a vertex.
 *   the water    a mesh a chunk over the lattice points, its surface each wet tile's level, the land cutting the
 *                shore; shaders/gswater.mjs tints it by depth, moves its ripples with the flow, foams the shore and
 *                fast water. The open sea round the world is four sheets of the same water.
 *   walkers      instanced bodies, heads and legs, the faction's colour on the tunic, larger the more people they
 *                carry; settlements a set of instanced parts a tier; trees instanced on rough dry ground.
 *   readability  the cursor's ring on the lattice point A and B shape, the settle preview (the 5 x 5 square round
 *                the tile under the cursor: green fields, dim red where the ground is not level), the ways of the
 *                walkers near the cursor as dots to where they are going (coloured by what they are doing), the
 *                rally flag and its ghost. */
#include "view.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/environment.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/surface.h"
#include "three.h"

#define PI 3.14159265f
#define SUB 2
#define RP (GS_W * SUB + 1)        /* shown height samples a side */
#define CV (GS_CHUNK * SUB + 1)    /* vertices a land chunk side */
#define WV (GS_CHUNK + 1)          /* vertices a water chunk side */
#define OFF (GS_W * 0.5f)          /* tile units to world metres: x - OFF */
#define VIEW_R 44.0f               /* instances are kept within this many tiles of the view's middle */
#define MAX_TREES 4000
#define MAX_BLD GS_MAX_SETTLE
#define MAX_DOTS 700
#define MAX_PUFF 400
#define MAX_RING 48
#define FOV 30.0f

static const t3_color FACTION[GS_FACTIONS] = { { 0.22f, 0.50f, 1.0f }, { 0.92f, 0.24f, 0.16f } };
static const t3_color ROOF[GS_FACTIONS] = { { 0.20f, 0.33f, 0.62f }, { 0.66f, 0.24f, 0.14f } };

typedef struct { float x, y, z, vx, vy, vz, t, life, size; t3_color c; bool add; } puff;
typedef struct { float x, y, z, t, life, r; t3_color c; } ring;

static struct {
  cw_node root, cam, sun;
  float RH[RP][RP], TH[RP][RP];
  uint8_t anim[GS_CHUNKS][GS_CHUNKS];
  t3_geometry *land_geo[GS_CHUNKS][GS_CHUNKS], *water_geo[GS_CHUNKS][GS_CHUNKS];
  t3_mesh *land[GS_CHUNKS][GS_CHUNKS], *water[GS_CHUNKS][GS_CHUNKS];
  t3_material *land_mat, *water_mat;
  t3_texture *noise, *ripples, *soft;
  uint32_t land_ver_seen, settle_ver_seen;
  bool first;
  /* instanced things */
  t3_instanced_mesh *body, *head, *legs, *banner;
  t3_instanced_mesh *wall, *roof, *tower, *troof, *pole, *pennant;
  t3_instanced_mesh *trunk, *crown, *pine;
  t3_instanced_mesh *dots, *rings_im, *puff_add, *puff_dust;
  t3_mesh *cursor_ring, *cursor_beam, *flag_pole, *flag_cloth, *ghost_pole, *ghost_cloth, *preview;
  t3_geometry *preview_geo;
  /* trees: the tiles that have one, rebuilt when the land or the settlements change or the view moves */
  int ntrees;
  float tree_cx, tree_cz;
  uint32_t tree_land, tree_settle;
  /* settlements' shown size (a new one rises, a new tier swells) */
  float bscale[GS_MAX_SETTLE];
  int32_t bborn[GS_MAX_SETTLE], btier_t[GS_MAX_SETTLE];
  puff puffs[MAX_PUFF];
  int npuff;
  ring rings[MAX_RING];
  int nring;
  /* the camera */
  float yaw, eye[3], at[3], cam_y;
  float time, sun_dir[4];
  uint32_t rng;
  int c_land, c_water, c_walkers, c_bld, c_trees;
} V;

static float frand(void) {
  V.rng = V.rng * 1664525u + 1013904223u;
  return (float)(V.rng >> 8) / 16777216.0f;
}
static t3_color rgb(float r, float g, float b) { return (t3_color){ r, g, b }; }
static float hash2(int x, int z) {
  uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)z * 19349663u);
  h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
  return (float)(h & 0xffff) / 65535.0f;
}
static float vnoise(float x, float z) {
  int ix = (int)floorf(x), iz = (int)floorf(z);
  float fx = x - (float)ix, fz = z - (float)iz;
  fx = fx * fx * (3 - 2 * fx), fz = fz * fz * (3 - 2 * fz);
  float a = hash2(ix, iz), b = hash2(ix + 1, iz), c = hash2(ix, iz + 1), d = hash2(ix + 1, iz + 1);
  return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ── the shown ground ────────────────────────────────────────────────── */
float gv_ground(float x, float z) {
  float fx = x * SUB, fz = z * SUB;
  if (fx < 0) fx = 0;
  if (fz < 0) fz = 0;
  if (fx > RP - 1.001f) fx = RP - 1.001f;
  if (fz > RP - 1.001f) fz = RP - 1.001f;
  int ix = (int)fx, iz = (int)fz;
  float tx = fx - (float)ix, tz = fz - (float)iz;
  /* the mesh's own triangles (grid(): two a quad, the diagonal alternating), so what stands here stands on the picture */
  float h00 = V.RH[iz][ix], h10 = V.RH[iz][ix + 1], h01 = V.RH[iz + 1][ix], h11 = V.RH[iz + 1][ix + 1];
  if (((ix + iz) & 1) == 0) /* the diagonal from (1, 0) to (0, 1) */
    return tx + tz <= 1 ? h00 + (h10 - h00) * tx + (h01 - h00) * tz : h11 + (h01 - h11) * (1 - tx) + (h10 - h11) * (1 - tz);
  return tz >= tx ? h00 + (h11 - h01) * tx + (h01 - h00) * tz : h00 + (h10 - h00) * tx + (h11 - h10) * tz; /* (0, 0) to (1, 1) */
}

/* how far the worst home's, tree's and walker's foot stands over the shown land (metres, above 0 floats), over the
 * whole world: each as its instance was put this frame (the matrices), at its base's corners. lift is added (the gate's control) */
static float base_gap(const t3_instanced_mesh *im, float hx, float hy, float hz, float lift) {
  float worst = -1;
  const float *m = (const float *)im->instance_matrix->array;
  for (int i = 0; i < im->count; i++, m += 16)
    for (int c = 0; c < 4; c++) {
      float lx = c & 1 ? hx : -hx, lz = c & 2 ? hz : -hz;
      float x = m[0] * lx + m[4] * hy + m[8] * lz + m[12], y = m[1] * lx + m[5] * hy + m[9] * lz + m[13], z = m[2] * lx + m[6] * hy + m[10] * lz + m[14];
      float gap = y + lift - gv_ground(x + OFF, z + OFF);
      if (gap > worst) worst = gap;
    }
  return worst;
}
static float TENT_WORST;
void gv_grounding(float lift, float *tents, float *walls, float *towers, float *trees, float *legs, int *checked) {
  *tents = TENT_WORST + lift;
  *walls = -1;
  /* the walls that stand on the ground (a hall's chimney is a wall part that stands on its roof: shorter than 0.2 m wide) */
  const float *m = (const float *)V.wall->instance_matrix->array;
  for (int i = 0; i < V.wall->count; i++, m += 16) {
    float sx = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]), sz = sqrtf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    if (sx < 0.13f && sz < 0.13f) continue;
    for (int c = 0; c < 4; c++) {
      float lx = c & 1 ? 0.5f : -0.5f, lz = c & 2 ? 0.5f : -0.5f;
      float gap = m[13] + lift - gv_ground(m[0] * lx + m[8] * lz + m[12] + OFF, m[2] * lx + m[10] * lz + m[14] + OFF);
      if (gap > *walls) *walls = gap;
    }
  }
  *towers = base_gap(V.tower, 1, 0, 1, lift);
  *trees = base_gap(V.trunk, 0.05f, 0, 0.05f, lift);
  *legs = -1; /* a walking leg swings clear of the ground by design: the hip's height over the ground less the leg */
  const float *l = (const float *)V.legs->instance_matrix->array;
  for (int i = 0; i < V.legs->count; i++, l += 16) {
    float sc = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
    float gap = l[13] - 0.17f * sc + lift - gv_ground(l[12] + OFF, l[14] + OFF);
    if (gap > *legs) *legs = gap;
  }
  *checked = V.c_bld + V.trunk->count + V.c_walkers;
}

/* the lattice heights at a shown sample, bilinear */
static float bil(const gs_world *g, int i, int j) {
  i = clampi(i, 0, RP - 1), j = clampi(j, 0, RP - 1);
  int x0 = i / SUB, z0 = j / SUB;
  float fx = (float)(i % SUB) / SUB, fz = (float)(j % SUB) / SUB;
  int x1 = x0 + (fx > 0), z1 = z0 + (fz > 0);
  return ((float)g->h[z0][x0] * (1 - fx) * (1 - fz) + (float)g->h[z0][x1] * fx * (1 - fz) + (float)g->h[z1][x0] * (1 - fx) * fz +
          (float)g->h[z1][x1] * fx * fz);
}
static void target_chunk(const gs_world *g, int cx, int cz) {
  static const float W3[3] = { 1, 2, 1 };
  for (int j = cz * GS_CHUNK * SUB; j <= (cz + 1) * GS_CHUNK * SUB; j++)
    for (int i = cx * GS_CHUNK * SUB; i <= (cx + 1) * GS_CHUNK * SUB; i++) {
      float s = 0;
      for (int b = -1; b <= 1; b++)
        for (int a = -1; a <= 1; a++) s += W3[a + 1] * W3[b + 1] * bil(g, i + a, j + b);
      V.TH[j][i] = s / 16.0f * GV_UNIT;
    }
}

/* ── the land's meshes ───────────────────────────────────────────────── */
static t3_geometry *grid(int n, bool land) {
  t3_geometry *geo = t3_geometry_new();
  int nv = n * n;
  float *zero = calloc((size_t)nv * 4, sizeof(float));
  t3_geometry_set_attribute(geo, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
  t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
  if (land) t3_geometry_set_named_attribute(geo, "gs", t3_attribute_new(T3_FLOAT32, zero, nv, 4));
  else t3_geometry_set_named_attribute(geo, "wd", t3_attribute_new(T3_FLOAT32, zero, nv, 4));
  free(zero);
  uint16_t *idx = malloc(sizeof(uint16_t) * (size_t)(n - 1) * (n - 1) * 6);
  int k = 0;
  for (int j = 0; j + 1 < n; j++)
    for (int i = 0; i + 1 < n; i++) {
      uint16_t v0 = (uint16_t)(j * n + i), v1 = (uint16_t)(v0 + 1), v2 = (uint16_t)(v0 + n), v3 = (uint16_t)(v2 + 1);
      if (((i + j) & 1) == 0) idx[k++] = v0, idx[k++] = v2, idx[k++] = v1, idx[k++] = v1, idx[k++] = v2, idx[k++] = v3;
      else idx[k++] = v0, idx[k++] = v2, idx[k++] = v3, idx[k++] = v0, idx[k++] = v3, idx[k++] = v1;
    }
  t3_geometry_set_index(geo, t3_attribute_new(T3_UINT16, idx, k, 1));
  free(idx);
  return geo;
}

/* the tiles touching a shown sample (1, 2 or 4) */
static int sample_tiles(int i, int j, int *tx, int *tz) {
  int xs[2], zs[2], nx = 0, nz = 0, n = 0;
  if (i % SUB == 0) {
    if (i / SUB - 1 >= 0) xs[nx++] = i / SUB - 1;
    if (i / SUB < GS_W) xs[nx++] = i / SUB;
  } else xs[nx++] = i / SUB;
  if (j % SUB == 0) {
    if (j / SUB - 1 >= 0) zs[nz++] = j / SUB - 1;
    if (j / SUB < GS_W) zs[nz++] = j / SUB;
  } else zs[nz++] = j / SUB;
  for (int a = 0; a < nx; a++)
    for (int b = 0; b < nz; b++) tx[n] = xs[a], tz[n] = zs[b], n++;
  return n;
}

static void build_land(const gs_world *g, int cx, int cz) {
  t3_geometry *geo = V.land_geo[cz][cx];
  float *pos = t3_attribute_f32(geo->attributes[T3_ATTR_POSITION]);
  float *nor = t3_attribute_f32(geo->attributes[T3_ATTR_NORMAL]);
  t3_attribute *ga = t3_geometry_get_named_attribute(geo, "gs");
  float *gs = t3_attribute_f32(ga);
  int i0 = cx * GS_CHUNK * SUB, j0 = cz * GS_CHUNK * SUB;
  float step = 1.0f / SUB;
  for (int b = 0; b < CV; b++)
    for (int a = 0; a < CV; a++) {
      int i = i0 + a, j = j0 + b, k = b * CV + a;
      float y = V.RH[j][i];
      pos[k * 3] = (float)i * step - OFF, pos[k * 3 + 1] = y, pos[k * 3 + 2] = (float)j * step - OFF;
      int il = i > 0 ? i - 1 : i, ir = i < RP - 1 ? i + 1 : i, jd = j > 0 ? j - 1 : j, ju = j < RP - 1 ? j + 1 : j;
      float dx = (V.RH[j][ir] - V.RH[j][il]) / ((float)(ir - il) * step), dz = (V.RH[ju][i] - V.RH[jd][i]) / ((float)(ju - jd) * step);
      float l = sqrtf(dx * dx + 1 + dz * dz);
      nor[k * 3] = -dx / l, nor[k * 3 + 1] = 1 / l, nor[k * 3 + 2] = -dz / l;
      int tx[4], tz[4], n = sample_tiles(i, j, tx, tz);
      float crop = 0, wet = 0, flat = 0, owner = 0;
      for (int t = 0; t < n; t++) {
        int c = g->claim[tz[t]][tx[t]];
        if (c) crop += 1, owner += (float)g->st[c - 1].faction;
        if (g->occ[tz[t]][tx[t]]) crop += 0.6f;
        float w = g->w[tz[t]][tx[t]];
        wet += w > 0.02f ? 1 : 0;
        flat += gs_flat(g, tx[t], tz[t]) && g->h[tz[t]][tx[t]] >= 1 && w < GS_WET ? 1 : 0;
      }
      gs[k * 4] = fminf(1, crop / (float)n), gs[k * 4 + 1] = wet / (float)n, gs[k * 4 + 2] = flat / (float)n;
      gs[k * 4 + 3] = crop > 0 ? owner / fmaxf(1, crop) : 0;
    }
  geo->attributes[T3_ATTR_POSITION]->version++;
  geo->attributes[T3_ATTR_NORMAL]->version++;
  ga->version++;
  t3_geometry_compute_bounding_sphere(geo);
  V.c_land++;
}

/* ── the water's meshes ──────────────────────────────────────────────── */
static void build_water(const gs_world *g, int cx, int cz) {
  t3_geometry *geo = V.water_geo[cz][cx];
  float *pos = t3_attribute_f32(geo->attributes[T3_ATTR_POSITION]);
  float *nor = t3_attribute_f32(geo->attributes[T3_ATTR_NORMAL]);
  t3_attribute *wa = t3_geometry_get_named_attribute(geo, "wd");
  float *wd = t3_attribute_f32(wa);
  bool any = false;
  static float S[WV][WV];
  for (int b = 0; b < WV; b++)
    for (int a = 0; a < WV; a++) {
      int px = cx * GS_CHUNK + a, pz = cz * GS_CHUNK + b, k = b * WV + a;
      /* the wet tiles round the point: their surface, flow and depth */
      float s = 0, vx = 0, vz = 0, n = 0, lo = 1e9f;
      for (int dz = -1; dz <= 0; dz++)
        for (int dx = -1; dx <= 0; dx++) {
          int tx = px + dx, tz = pz + dz;
          if (tx < 0 || tz < 0 || tx >= GS_W || tz >= GS_W) { s += GS_SEA, n += 1; continue; }
          float gr = g->gr[tz][tx];
          if (gr < lo) lo = gr;
          if (g->w[tz][tx] > 0.012f) s += gr + g->w[tz][tx], vx += g->vx[tz][tx], vz += g->vz[tz][tx], n += 1;
        }
      /* the ground under the point, softened over its neighbours (the tint of the sea bed's steps smooths out) */
      float ground = 0;
      for (int dz = -1; dz <= 1; dz++)
        for (int dx = -1; dx <= 1; dx++)
          ground += (float)g->h[clampi(pz + dz, 0, GS_P - 1)][clampi(px + dx, 0, GS_P - 1)] * (float)((dx ? 1 : 2) * (dz ? 1 : 2)) / 16.0f;
      float y, dep;
      if (n > 0) {
        y = s / n * GV_UNIT, dep = y - ground * GV_UNIT, any = true;
        vx /= n, vz /= n;
      } else y = lo * GV_UNIT - 0.35f, dep = 0;
      S[b][a] = y;
      pos[k * 3] = (float)px - OFF, pos[k * 3 + 1] = y, pos[k * 3 + 2] = (float)pz - OFF;
      float sp = sqrtf(vx * vx + vz * vz);
      if (sp > 0.25f) vx *= 0.25f / sp, vz *= 0.25f / sp, sp = 0.25f;
      wd[k * 4] = dep, wd[k * 4 + 1] = vx, wd[k * 4 + 2] = vz, wd[k * 4 + 3] = sp;
    }
  for (int b = 0; b < WV; b++)
    for (int a = 0; a < WV; a++) {
      int k = b * WV + a, al = a > 0 ? a - 1 : a, ar = a < WV - 1 ? a + 1 : a, bd = b > 0 ? b - 1 : b, bu = b < WV - 1 ? b + 1 : b;
      float dx = (S[b][ar] - S[b][al]) / (float)(ar - al), dz = (S[bu][a] - S[bd][a]) / (float)(bu - bd);
      /* only gentle slopes shade: a shore vertex pulled under the land is no slope of the water's */
      dx = fmaxf(-0.6f, fminf(0.6f, dx)), dz = fmaxf(-0.6f, fminf(0.6f, dz));
      float l = sqrtf(dx * dx + 1 + dz * dz);
      nor[k * 3] = -dx / l, nor[k * 3 + 1] = 1 / l, nor[k * 3 + 2] = -dz / l;
    }
  geo->attributes[T3_ATTR_POSITION]->version++;
  geo->attributes[T3_ATTR_NORMAL]->version++;
  wa->version++;
  t3_geometry_compute_bounding_sphere(geo);
  V.water[cz][cx]->base.visible = any;
  V.c_water++;
}

/* ── textures ────────────────────────────────────────────────────────── */
static t3_texture *noise_texture(void) {
  enum { R = 256 };
  uint8_t *px = malloc(R * R * 4);
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float v = 0, amp = 0.5f, tot = 0;
      for (int o = 0; o < 5; o++) {
        int per = 8 << o;
        float fx = (float)x / R * per, fy = (float)y / R * per;
        int ix = (int)fx, iy = (int)fy;
        float tx = fx - ix, ty = fy - iy;
        tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty);
        float a = hash2(ix % per + o * 101, iy % per), b = hash2((ix + 1) % per + o * 101, iy % per), c = hash2(ix % per + o * 101, (iy + 1) % per),
              d = hash2((ix + 1) % per + o * 101, (iy + 1) % per);
        v += (a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty) * amp, tot += amp, amp *= 0.55f;
      }
      v = (v / tot - 0.5f) * 1.9f + 0.5f;
      v = v < 0 ? 0 : v > 1 ? 1 : v;
      uint8_t *p = px + (y * R + x) * 4;
      p[0] = p[1] = p[2] = (uint8_t)lroundf(v * 255), p[3] = 255;
    }
  t3_texture *t = t3_data_texture_new(R, R, px);
  free(px);
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->mag_filter = T3_LINEAR, t->min_filter = T3_LINEAR_MIPMAP_LINEAR;
  t->generate_mipmaps = true;
  return t;
}
static t3_texture *ripple_texture(void) {
  enum { R = 128 };
  uint8_t *px = malloc(R * R * 4);
  static float hgt[R][R];
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float hv = 0, amp = 1;
      for (int o = 0; o < 3; o++) {
        int per = 6 << o;
        float fx = (float)x / R * per, fy = (float)y / R * per;
        int ix = (int)fx, iy = (int)fy;
        float tx = fx - ix, ty = fy - iy;
        tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty);
        float a = hash2(ix % per + 50 * o, iy % per + 7), b = hash2((ix + 1) % per + 50 * o, iy % per + 7), c = hash2(ix % per + 50 * o, (iy + 1) % per + 7),
              d = hash2((ix + 1) % per + 50 * o, (iy + 1) % per + 7);
        hv += (a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty) * amp, amp *= 0.5f;
      }
      hgt[y][x] = hv * 1.6f;
    }
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float dx = hgt[y][(x + 1) % R] - hgt[y][(x + R - 1) % R], dy = hgt[(y + 1) % R][x] - hgt[(y + R - 1) % R][x];
      float nx = -dx * 0.9f, ny = -dy * 0.9f, nz = 1, l = sqrtf(nx * nx + ny * ny + nz * nz);
      uint8_t *p = px + (y * R + x) * 4;
      p[0] = (uint8_t)lroundf((nx / l * 0.5f + 0.5f) * 255), p[1] = (uint8_t)lroundf((ny / l * 0.5f + 0.5f) * 255);
      p[2] = (uint8_t)lroundf((nz / l * 0.5f + 0.5f) * 255), p[3] = 255;
    }
  t3_texture *t = t3_data_texture_new(R, R, px);
  free(px);
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->mag_filter = T3_LINEAR, t->min_filter = T3_LINEAR_MIPMAP_LINEAR;
  t->generate_mipmaps = true;
  return t;
}
static t3_texture *soft_texture(void) {
  enum { R = 64 };
  uint8_t *px = malloc(R * R * 4);
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float dx = ((float)x + 0.5f) / R * 2 - 1, dy = ((float)y + 0.5f) / R * 2 - 1, d = sqrtf(dx * dx + dy * dy);
      float a = d >= 1 ? 0 : (1 - d * d) * (1 - d * d);
      uint8_t *p = px + (y * R + x) * 4;
      p[0] = p[1] = p[2] = 255, p[3] = (uint8_t)lroundf(a * 255);
    }
  t3_texture *t = t3_data_texture_new(R, R, px);
  free(px);
  t->mag_filter = T3_LINEAR, t->min_filter = T3_LINEAR_MIPMAP_LINEAR;
  t->generate_mipmaps = true;
  return t;
}

/* ── helpers for the scene ───────────────────────────────────────────── */
static cw_node holder(const char *name) {
  cw_node n = cw_node_new("Node3D", name);
  cw_node_add_child(V.root, n);
  return n;
}
static t3_mesh *mesh_in(cw_node n, t3_geometry *geo, t3_material *mat, bool cast) {
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast, m->base.receive_shadow = true;
  t3_object_add(cw_node3d_object(n), m);
  t3_release(m);
  return m;
}
static t3_instanced_mesh *inst(const char *name, t3_geometry *geo, t3_material *mat, int count, bool cast) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(geo, mat, count);
  im->mesh.base.cast_shadow = cast, im->mesh.base.receive_shadow = true, im->mesh.base.frustum_culled = false;
  for (int i = 0; i < count; i++) t3_instanced_mesh_set_color_at(im, i, rgb(1, 1, 1));
  im->count = 0;
  t3_object_add(cw_node3d_object(holder(name)), im);
  t3_release(im);
  return im;
}
static t3_instanced_mesh *inst_lit(const char *name, t3_geometry *geo, float rough, int count, bool cast) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->roughness = rough;
  t3_instanced_mesh *im = inst(name, geo, m, count, cast);
  t3_release(m), t3_release(geo);
  return im;
}
static t3_instanced_mesh *inst_glow(const char *name, t3_geometry *geo, int count, int blending, t3_texture *map) {
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->transparent = true, m->depth_write = false, m->blending = blending;
  if (map) t3_material_set_map(m, map);
  t3_instanced_mesh *im = inst(name, geo, m, count, false);
  im->mesh.base.receive_shadow = false, im->mesh.base.render_order = 3;
  t3_release(m), t3_release(geo);
  return im;
}
static void put(t3_instanced_mesh *im, int i, float x, float y, float z, float sx, float sy, float sz, float ry, t3_color c) {
  t3_mat4 m;
  t3_quat q = t3_quat_from_euler((t3_euler){ 0, ry, 0, 0 });
  t3_mat4_compose(&m, (t3_vec3){ x - OFF, y, z - OFF }, q, (t3_vec3){ sx, sy, sz });
  t3_instanced_mesh_set_matrix_at(im, i, &m);
  t3_instanced_mesh_set_color_at(im, i, c);
}
static void put_q(t3_instanced_mesh *im, int i, float x, float y, float z, t3_quat q, float sx, float sy, float sz, t3_color c) {
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ x - OFF, y, z - OFF }, q, (t3_vec3){ sx, sy, sz });
  t3_instanced_mesh_set_matrix_at(im, i, &m);
  t3_instanced_mesh_set_color_at(im, i, c);
}
static void upload(t3_instanced_mesh *im) {
  im->instance_matrix->version++;
  if (im->instance_color) im->instance_color->version++;
}
static bool near_view(float x, float z, float r) {
  float dx = x - V.at[0] - OFF, dz = z - V.at[2] - OFF;
  return dx * dx + dz * dz < r * r;
}

/* ── walkers ─────────────────────────────────────────────────────────── */
static void frame_walkers(const gs_world *g, float alpha) {
  int n = 0, nl = 0, nb = 0;
  for (int i = 0; i < g->nwk && n < GS_MAX_WALKERS; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive) continue;
    float x = w->px + (w->x - w->px) * alpha, z = w->pz + (w->z - w->pz) * alpha;
    if (!near_view(x, z, VIEW_R)) continue;
    float y = gv_ground(x, z);
    float s = 1.35f * (1.0f + 0.14f * log2f((float)w->str));
    if (s > 2.6f) s = 2.6f;
    bool moving = fabsf(w->x - w->px) + fabsf(w->z - w->pz) > 1e-5f;
    bool fight = w->state == GS_W_BATTLE || w->state == GS_W_SIEGE;
    float ph = V.time * (fight ? 14.0f : 9.0f) + (float)(w->id % 97) * 0.7f;
    float swing = moving || fight ? sinf(ph) * 0.55f : 0;
    float bob = moving ? fabsf(sinf(ph)) * 0.025f * s : 0;
    float yaw = w->face;
    if (fight) yaw += sinf(ph * 0.5f) * 0.4f;
    t3_quat q = t3_quat_from_euler((t3_euler){ 0, yaw, 0, 0 });
    /* the tunic, the head, the legs from the hip */
    put_q(V.body, n, x, y + 0.24f * s + bob, z, q, s, s, s, FACTION[w->faction]);
    put_q(V.head, n, x, y + 0.45f * s + bob, z, q, s, s, s, rgb(0.93f, 0.74f, 0.58f));
    float hip = y + 0.16f * s + bob, side = 0.045f * s;
    float cs = cosf(yaw), sn = sinf(yaw);
    for (int l = 0; l < 2; l++) {
      float o = l ? side : -side, sw = l ? swing : -swing;
      t3_quat lq = t3_quat_multiply(q, t3_quat_from_euler((t3_euler){ sw, 0, 0, 0 }));
      put_q(V.legs, nl++, x + cs * o, hip, z - sn * o, lq, s, s, s, rgb(0.25f, 0.2f, 0.16f));
    }
    if (w->leader) {
      put_q(V.banner, nb++, x, y + 0.5f * s, z, q, s, s, s, rgb(1.0f, 0.82f, 0.3f));
    }
    n++;
  }
  V.body->count = V.head->count = n, V.legs->count = nl, V.banner->count = nb;
  upload(V.body); upload(V.head); upload(V.legs); upload(V.banner);
  V.c_walkers = n;
}

/* ── settlements ─────────────────────────────────────────────────────── */
typedef struct { float w, h, d, rr, rh; } tier_shape;
static const tier_shape TS[GS_TIERS + 1] = {
  { 0, 0, 0, 0, 0 },
  { 0.0f, 0.0f, 0.0f, 0.36f, 0.48f },   /* camp: a tent */
  { 0.50f, 0.28f, 0.46f, 0.44f, 0.30f }, /* lodge */
  { 0.70f, 0.36f, 0.56f, 0.56f, 0.36f }, /* homestead */
  { 0.86f, 0.52f, 0.80f, 0.68f, 0.46f }, /* hall */
  { 0.74f, 0.95f, 0.74f, 0.60f, 0.48f }, /* citadel: the keep (its curtain wall and towers below) */
};
static void frame_buildings(const gs_world *g, float dt) {
  int nw = 0, nr = 0, nt = 0, ntr = 0, np = 0;
  float tent = -1;
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive) { V.bscale[i] = 0; continue; }
    /* a new settlement rises; a new tier swells and settles */
    if (V.bborn[i] != s->born) V.bborn[i] = s->born, V.bscale[i] = 0.05f, V.btier_t[i] = s->tier_t;
    float grow = V.bscale[i];
    V.bscale[i] = fminf(1, grow + dt * 1.6f);
    float age = (float)((int32_t)g->tick - s->tier_t) / GS_TPS;
    float swell = age < 0.9f ? 1 + 0.12f * sinf(age / 0.9f * PI) : 1;
    float x = (float)s->tx + 0.5f, z = (float)s->tz + 0.5f;
    if (!near_view(x, z, VIEW_R)) continue;
    float y = gv_ground(x, z) - 0.02f;
    const tier_shape *t = &TS[s->tier];
    float k = V.bscale[i] * swell;
    float ry = hash2(s->tx, s->tz) > 0.5f ? 0 : PI * 0.5f;
    t3_color wallc = s->tier >= 4 ? rgb(0.62f, 0.60f, 0.56f) : rgb(0.55f, 0.40f, 0.26f);
    if (s->tier == 1) {
      put(V.roof, nr++, x, y - 0.1f, z, t->rr * k, t->rh * k + 0.1f, t->rr * k, ry + PI * 0.25f, rgb(0.86f, 0.80f, 0.66f));
      for (int q = 0; q < 4; q++) { /* (the grounding check: the tent's four corners) */
        float gap = y - 0.1f - gv_ground(x + (q < 2 ? 0.25f : -0.25f), z + (q & 1 ? 0.25f : -0.25f));
        if (gap > tent) tent = gap;
      }
    } else {
      put(V.wall, nw++, x, y - 0.3f, z, t->w * k, t->h * k + 0.3f, t->d * k, ry, wallc); /* (walls reach into the ground) */
      put(V.roof, nr++, x, y + t->h * k, z, t->rr * k, t->rh * k, t->rr * k, ry + PI * 0.25f, ROOF[s->faction]);
      if (s->tier == 3) put(V.wall, nw++, x + 0.32f * k, y - 0.3f, z + 0.18f * k, 0.28f * k, 0.24f * k + 0.3f, 0.30f * k, ry, wallc);
      if (s->tier == 4) put(V.wall, nw++, x + 0.26f * k, y + t->h * k, z - 0.2f * k, 0.1f * k, 0.38f * k, 0.1f * k, ry, rgb(0.4f, 0.38f, 0.36f));
      if (s->tier == 5) {
        /* the curtain wall: four low walls, a tower at each corner */
        float c = 0.78f * k, th = 0.32f * k, l = 1.56f * k;
        put(V.wall, nw++, x, y - 0.4f, z - c, l, th + 0.4f, 0.12f * k, 0, wallc);
        put(V.wall, nw++, x, y - 0.4f, z + c, l, th + 0.4f, 0.12f * k, 0, wallc);
        put(V.wall, nw++, x - c, y - 0.4f, z, 0.12f * k, th + 0.4f, l, 0, wallc);
        put(V.wall, nw++, x + c, y - 0.4f, z, 0.12f * k, th + 0.4f, l, 0, wallc);
        for (int q = 0; q < 4; q++) {
          float ox = q & 1 ? c : -c, oz = q & 2 ? c : -c;
          put(V.tower, nt++, x + ox, y - 0.5f, z + oz, 0.17f * k, 0.62f * k + 0.5f, 0.17f * k, 0, wallc);
          put(V.troof, ntr++, x + ox, y + 0.62f * k, z + oz, 0.22f * k, 0.3f * k, 0.22f * k, 0, ROOF[s->faction]);
        }
      }
    }
    /* the people's pennant: taller the bigger the place */
    float ph = y + (s->tier == 1 ? t->rh : t->h + t->rh) * k;
    put(V.pole, np, x, ph - 0.05f, z, 1, 0.3f + 0.05f * (float)s->tier, 1, 0, rgb(0.3f, 0.25f, 0.2f));
    float wave = sinf(V.time * 3.0f + (float)i) * 0.25f;
    put(V.pennant, np++, x, ph + 0.17f + 0.05f * (float)s->tier, z, 1, 1, 1, wave + 0.6f, FACTION[s->faction]);
  }
  V.wall->count = nw, V.roof->count = nr, V.tower->count = nt, V.troof->count = ntr, V.pole->count = V.pennant->count = np;
  upload(V.wall); upload(V.roof); upload(V.tower); upload(V.troof); upload(V.pole); upload(V.pennant);
  V.c_bld = np;
  TENT_WORST = tent;
}

/* ── trees ───────────────────────────────────────────────────────────── */
static void frame_trees(const gs_world *g) {
  float cx = V.at[0] + OFF, cz = V.at[2] + OFF;
  bool moved = fabsf(cx - V.tree_cx) > 6 || fabsf(cz - V.tree_cz) > 6;
  if (!moved && V.tree_land == g->land_ver && V.tree_settle == g->settle_ver && !V.first) return;
  V.tree_cx = cx, V.tree_cz = cz, V.tree_land = g->land_ver, V.tree_settle = g->settle_ver;
  int n = 0, np = 0, nt = 0;
  int x0 = clampi((int)(cx - VIEW_R), 1, GS_W - 2), x1 = clampi((int)(cx + VIEW_R), 1, GS_W - 2);
  int z0 = clampi((int)(cz - VIEW_R), 1, GS_W - 2), z1 = clampi((int)(cz + VIEW_R), 1, GS_W - 2);
  for (int z = z0; z <= z1 && nt < MAX_TREES; z++)
    for (int x = x0; x <= x1 && nt < MAX_TREES; x++) {
      if (g->occ[z][x] || g->claim[z][x] || g->w[z][x] > 0.01f) continue;
      float gr = g->gr[z][x];
      if (gr < 1.25f) continue;
      float hsh = hash2(x * 3 + 7, z * 5 + 1);
      float dens = gs_flat(g, x, z) ? 0.06f : 0.26f;
      if (hsh > dens) continue;
      bool yard = false; /* a tile round a settlement is its yard */
      for (int dz = -1; dz <= 1 && !yard; dz++)
        for (int dx = -1; dx <= 1; dx++)
          if (g->occ[z + dz][x + dx]) { yard = true; break; }
      if (yard) continue;
      float jx = (hash2(x, z * 7) - 0.5f) * 0.55f, jz = (hash2(x * 11, z) - 0.5f) * 0.55f;
      float px = (float)x + 0.5f + jx, pz = (float)z + 0.5f + jz, y = gv_ground(px, pz) - 0.04f;
      float sz = 0.75f + hash2(x * 13, z * 17) * 0.6f;
      bool pine = gr > 4.5f || hash2(x * 5, z * 3) < 0.3f;
      put(V.trunk, nt++, px, y, pz, sz, sz, sz, 0, rgb(0.33f, 0.24f, 0.16f));
      if (pine) put(V.pine, np++, px, y + 0.22f * sz, pz, sz, sz * (0.9f + hash2(x, z) * 0.4f), sz, hsh * 6, rgb(0.13f + 0.05f * hsh, 0.27f, 0.14f));
      else put(V.crown, n++, px, y + 0.42f * sz, pz, sz, sz * 0.85f, sz, hsh * 6, rgb(0.22f + 0.12f * hsh, 0.40f + 0.1f * hsh, 0.12f));
    }
  V.crown->count = n, V.pine->count = np, V.trunk->count = nt;
  upload(V.crown); upload(V.pine); upload(V.trunk);
  V.ntrees = nt, V.c_trees = nt;
}

/* ── the cursor, the flag, the preview, the ways ─────────────────────── */
static void set_obj(t3_mesh *m, float x, float y, float z, float s, float ry, bool vis) {
  m->base.visible = vis;
  if (!vis) return;
  t3_object_set_position(m, x - OFF, y, z - OFF);
  t3_object_set_scale(m, s, s, s);
  t3_object_set_rotation(m, 0, ry, 0);
}
static void frame_preview(const gs_world *g, const gv_ui *ui) {
  int tx = (int)ui->cur_x, tz = (int)ui->cur_z;
  bool show = ui->cursor && tx >= 2 && tz >= 2 && tx < GS_W - 2 && tz < GS_W - 2 && gs_flat(g, tx, tz) && g->h[tz][tx] >= 1 && gs_dry(g, tx, tz) &&
              !g->occ[tz][tx];
  V.preview->base.visible = show;
  if (!show) return;
  float *pos = t3_attribute_f32(V.preview_geo->attributes[T3_ATTR_POSITION]);
  float *col = t3_attribute_f32(V.preview_geo->attributes[T3_ATTR_COLOR]);
  int h = g->h[tz][tx], k = 0;
  float pulse = 0.75f + 0.25f * sinf(V.time * 2.5f);
  for (int dz = -2; dz <= 2; dz++)
    for (int dx = -2; dx <= 2; dx++) {
      int x = tx + dx, z = tz + dz;
      bool field = gs_flat(g, x, z) && g->h[z][x] == h && gs_dry(g, x, z) && !g->occ[z][x];
      bool taken = field && g->claim[z][x] && !(dx == 0 && dz == 0);
      t3_color c = dx == 0 && dz == 0 ? rgb(1.0f, 0.9f, 0.5f) : taken ? rgb(0.9f, 0.75f, 0.3f) : field ? rgb(0.45f, 1.0f, 0.45f) : rgb(1.0f, 0.35f, 0.25f);
      float a = (field ? 0.55f : 0.32f) * pulse;
      for (int b = 0; b < 3; b++)
        for (int a2 = 0; a2 < 3; a2++) {
          float fx = (float)x + 0.06f + 0.44f * (float)a2, fz = (float)z + 0.06f + 0.44f * (float)b;
          pos[k * 3] = fx - OFF, pos[k * 3 + 1] = gv_ground(fx, fz) + 0.05f, pos[k * 3 + 2] = fz - OFF;
          col[k * 3] = c.r * a, col[k * 3 + 1] = c.g * a, col[k * 3 + 2] = c.b * a;
          k++;
        }
    }
  V.preview_geo->attributes[T3_ATTR_POSITION]->version++;
  V.preview_geo->attributes[T3_ATTR_COLOR]->version++;
  t3_geometry_compute_bounding_sphere(V.preview_geo);
}

static t3_color intent_colour(int state) {
  switch (state) {
  case GS_W_SETTLE: return rgb(0.45f, 1.0f, 0.5f);
  case GS_W_FLAG: case GS_W_LEAD: return rgb(1.0f, 0.82f, 0.3f);
  case GS_W_GATHER: return rgb(0.4f, 0.9f, 1.0f);
  case GS_W_HUNT: case GS_W_BATTLE: case GS_W_SIEGE: return rgb(1.0f, 0.35f, 0.25f);
  default: return rgb(0.75f, 0.75f, 0.8f);
  }
}
static void frame_ways(const gs_world *g, const gv_ui *ui, float alpha) {
  int n = 0;
  for (int f = 0; f < ui->nfocus; f++) {
    const gs_walker *w = &g->wk[ui->focus_walkers[f]];
    if (!w->alive) continue;
    t3_color c = intent_colour(w->state);
    float lx = w->px + (w->x - w->px) * alpha, lz = w->pz + (w->z - w->pz) * alpha;
    for (int i = w->path_i; i < w->path_n && n < MAX_DOTS - 1; i++) {
      float x = (float)(w->path[i] % GS_W) + 0.5f, z = (float)(w->path[i] / GS_W) + 0.5f;
      /* two dots a step, so the way reads as a line */
      float mx = (lx + x) * 0.5f, mz = (lz + z) * 0.5f;
      float fade = 1.0f - 0.6f * (float)(i - w->path_i) / (float)(GS_PATH);
      t3_color cc = rgb(c.r * fade, c.g * fade, c.b * fade);
      put(V.dots, n++, mx, gv_ground(mx, mz) + 0.05f, mz, 0.05f, 1, 0.05f, 0, cc);
      put(V.dots, n++, x, gv_ground(x, z) + 0.05f, z, 0.07f, 1, 0.07f, 0, cc);
      lx = x, lz = z;
    }
  }
  V.dots->count = n;
  upload(V.dots);
}

/* ── effects ─────────────────────────────────────────────────────────── */
static void add_puff(float x, float y, float z, float vx, float vy, float vz, float life, float size, t3_color c, bool add) {
  if (V.npuff >= MAX_PUFF) return;
  V.puffs[V.npuff++] = (puff){ x, y, z, vx, vy, vz, 0, life, size, c, add };
}
static void add_ring(float x, float y, float z, float r, float life, t3_color c) {
  if (V.nring >= MAX_RING) return;
  V.rings[V.nring++] = (ring){ x, y, z, 0, life, r, c };
}
void gv_events(const gs_world *g) {
  for (int i = 0; i < g->nev; i++) {
    const gs_event *e = &g->ev[i];
    float x = (float)e->x + 0.5f, z = (float)e->z + 0.5f;
    switch (e->kind) {
    case GS_EV_SHAPE: {
      float px = (float)e->x, pz = (float)e->z, y = (float)g->h[e->z][e->x] * GV_UNIT;
      for (int k = 0; k < 5; k++)
        add_puff(px + (frand() - 0.5f) * 1.2f, y, pz + (frand() - 0.5f) * 1.2f, (frand() - 0.5f) * 0.4f, 0.25f + frand() * 0.3f, (frand() - 0.5f) * 0.4f,
                 0.8f + frand() * 0.4f, 0.35f + frand() * 0.25f, rgb(0.52f, 0.44f, 0.32f), false);
      break;
    }
    case GS_EV_SETTLE:
      add_ring(x, gv_ground(x, z) + 0.06f, z, 1.2f, 1.1f, e->b ? FACTION[1] : rgb(1.0f, 0.85f, 0.45f));
      for (int k = 0; k < 8; k++)
        add_puff(x + (frand() - 0.5f) * 0.6f, gv_ground(x, z) + 0.2f, z + (frand() - 0.5f) * 0.6f, 0, 0.5f + frand() * 0.4f, 0, 1.0f, 0.12f,
                 rgb(1.0f, 0.85f, 0.45f), true);
      break;
    case GS_EV_TIER:
      if (e->b > e->c) {
        add_ring(x, gv_ground(x, z) + 0.06f, z, 2.6f, 1.4f, rgb(1.0f, 0.9f, 0.55f));
        for (int k = 0; k < 16; k++) {
          float a = (float)k / 16 * 2 * PI;
          add_puff(x + cosf(a) * 0.5f, gv_ground(x, z) + 0.3f, z + sinf(a) * 0.5f, cosf(a) * 0.4f, 0.7f + frand() * 0.4f, sinf(a) * 0.4f, 1.3f, 0.14f,
                   rgb(1.0f, 0.9f, 0.55f), true);
        }
      }
      break;
    case GS_EV_RUIN:
      for (int k = 0; k < 14; k++)
        add_puff(x + (frand() - 0.5f) * 0.8f, gv_ground(x, z) + 0.2f, z + (frand() - 0.5f) * 0.8f, (frand() - 0.5f) * 0.6f, 0.3f + frand() * 0.5f,
                 (frand() - 0.5f) * 0.6f, 1.6f, 0.5f + frand() * 0.3f, rgb(0.45f, 0.42f, 0.38f), false);
      break;
    case GS_EV_DROWN:
    case GS_EV_FLOOD:
      for (int k = 0; k < (e->kind == GS_EV_DROWN ? 8 : 3); k++)
        add_puff(x + (frand() - 0.5f) * 0.7f, GS_SEA * GV_UNIT + 0.1f, z + (frand() - 0.5f) * 0.7f, 0, 0.6f + frand() * 0.4f, 0, 0.7f, 0.12f,
                 rgb(0.8f, 0.92f, 1.0f), true);
      break;
    case GS_EV_BATTLE:
    case GS_EV_FALL:
      for (int k = 0; k < 6; k++)
        add_puff(x + (frand() - 0.5f) * 0.4f, gv_ground(x, z) + 0.35f, z + (frand() - 0.5f) * 0.4f, (frand() - 0.5f) * 1.2f, 0.6f + frand() * 0.6f,
                 (frand() - 0.5f) * 1.2f, 0.5f, 0.09f, rgb(1.0f, 0.6f, 0.25f), true);
      break;
    case GS_EV_LEADER: add_ring(x, gv_ground(x, z) + 0.06f, z, 1.8f, 1.4f, rgb(1.0f, 0.82f, 0.3f)); break;
    default: break;
    }
  }
  /* battles keep throwing a spark or two */
  for (int i = 0; i < g->nwk; i += 1) {
    const gs_walker *w = &g->wk[i];
    if (w->alive && (w->state == GS_W_BATTLE || w->state == GS_W_SIEGE) && (g->tick + (uint32_t)i) % 20 == 0)
      add_puff(w->x, gv_ground(w->x, w->z) + 0.35f, w->z, (frand() - 0.5f), 0.8f, (frand() - 0.5f), 0.4f, 0.07f, rgb(1.0f, 0.7f, 0.3f), true);
  }
}
static void frame_effects(float dt) {
  int na = 0, nd = 0;
  float yaw = gv_yaw(), pitch = 0.82f;
  t3_quat bq = t3_quat_from_euler((t3_euler){ -pitch, yaw, 0, T3_YXZ });
  for (int i = 0; i < V.npuff;) {
    puff *p = &V.puffs[i];
    p->t += dt;
    if (p->t >= p->life) { V.puffs[i] = V.puffs[--V.npuff]; continue; }
    p->x += p->vx * dt, p->y += p->vy * dt, p->z += p->vz * dt;
    p->vy -= p->add ? 0 : 0.1f * dt;
    float k = p->t / p->life, a = sinf(k * PI); /* swells and fades: never a flash */
    float s = p->size * (p->add ? 1 - 0.5f * k : 0.6f + 0.8f * k);
    t3_color c = rgb(p->c.r * a, p->c.g * a, p->c.b * a);
    if (p->add) put_q(V.puff_add, na++, p->x, p->y, p->z, bq, s, s, s, c);
    else put_q(V.puff_dust, nd++, p->x, p->y, p->z, bq, s * (0.5f + 0.5f * a), s * (0.5f + 0.5f * a), s, p->c); /* dust: grows, then shrinks away */
    i++;
  }
  V.puff_add->count = na, V.puff_dust->count = nd;
  upload(V.puff_add); upload(V.puff_dust);
  int nr = 0;
  for (int i = 0; i < V.nring;) {
    ring *r = &V.rings[i];
    r->t += dt;
    if (r->t >= r->life) { V.rings[i] = V.rings[--V.nring]; continue; }
    float k = r->t / r->life, a = sinf(k * PI) * 0.9f, s = r->r * (0.3f + 0.7f * sqrtf(k));
    put(V.rings_im, nr++, r->x, r->y, r->z, s, 1, s, 0, rgb(r->c.r * a, r->c.g * a, r->c.b * a));
    i++;
  }
  V.rings_im->count = nr;
  upload(V.rings_im);
}

/* ── the camera ──────────────────────────────────────────────────────── */
float gv_yaw(void) { return V.yaw; }
#define PITCH 0.86f
#define DIST 42.0f
static void frame_camera(const gv_ui *ui, float dt) {
  float goal = PI * 0.25f + (float)ui->quarter * PI * 0.5f;
  V.yaw += (goal - V.yaw) * fminf(1, dt * 7);
  float ground = gv_ground(ui->cam_x, ui->cam_z);
  if (ground < GS_SEA * GV_UNIT) ground = GS_SEA * GV_UNIT;
  V.cam_y += (ground - V.cam_y) * fminf(1, dt * 2.5f);
  V.at[0] = ui->cam_x - OFF, V.at[1] = V.cam_y, V.at[2] = ui->cam_z - OFF;
  V.eye[0] = V.at[0] + sinf(V.yaw) * cosf(PITCH) * DIST;
  V.eye[1] = V.at[1] + sinf(PITCH) * DIST;
  V.eye[2] = V.at[2] + cosf(V.yaw) * cosf(PITCH) * DIST;
  cw_node3d_set_position(V.cam, (t3_vec3){ V.eye[0], V.eye[1], V.eye[2] });
  cw_node3d_look_at(V.cam, (t3_vec3){ V.at[0], V.at[1], V.at[2] }, (t3_vec3){ 0, 1, 0 });
  /* the sun's shadow camera follows the view */
  if (cw_node_valid(V.sun)) {
    cw_node3d_set_position(V.sun, (t3_vec3){ V.at[0] + V.sun_dir[0] * 60, V.at[1] + V.sun_dir[1] * 60, V.at[2] + V.sun_dir[2] * 60 });
    cw_node3d_look_at(V.sun, (t3_vec3){ V.at[0], V.at[1], V.at[2] }, (t3_vec3){ 0, 1, 0 });
  }
}
static void basis(float f[3], float r[3], float u[3]) {
  f[0] = V.at[0] - V.eye[0], f[1] = V.at[1] - V.eye[1], f[2] = V.at[2] - V.eye[2];
  float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
  f[0] /= fl, f[1] /= fl, f[2] /= fl;
  r[0] = -f[2], r[1] = 0, r[2] = f[0];
  float rl = sqrtf(r[0] * r[0] + r[2] * r[2]);
  r[0] /= rl, r[2] /= rl;
  u[0] = r[1] * f[2] - r[2] * f[1], u[1] = r[2] * f[0] - r[0] * f[2], u[2] = r[0] * f[1] - r[1] * f[0];
}
bool gv_project(float x, float y, float z, float *sx, float *sy) {
  float f[3], r[3], u[3];
  basis(f, r, u);
  float d[3] = { x - OFF - V.eye[0], y - V.eye[1], z - OFF - V.eye[2] };
  float cz = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
  if (cz < 0.1f) return false;
  float cx = d[0] * r[0] + d[1] * r[1] + d[2] * r[2], cy = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
  float th = tanf(FOV * PI / 180 * 0.5f);
  *sx = 960 + cx / (cz * th * (16.0f / 9)) * 960;
  *sy = 540 - cy / (cz * th) * 540;
  return true;
}
bool gv_pick(float sx, float sy, float *ox, float *oz) {
  float f[3], r[3], u[3];
  basis(f, r, u);
  float th = tanf(FOV * PI / 180 * 0.5f);
  float a = (sx - 960) / 960 * th * (16.0f / 9), b = -(sy - 540) / 540 * th;
  float d[3] = { f[0] + r[0] * a + u[0] * b, f[1] + r[1] * a + u[1] * b, f[2] + r[2] * a + u[2] * b };
  float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  d[0] /= dl, d[1] /= dl, d[2] /= dl;
  for (float t = DIST * 0.5f; t < DIST * 2.5f; t += 0.08f) {
    float x = V.eye[0] + d[0] * t + OFF, y = V.eye[1] + d[1] * t, z = V.eye[2] + d[2] * t + OFF;
    if (x < 0 || z < 0 || x >= GS_W || z >= GS_W) continue;
    if (y <= fmaxf(gv_ground(x, z), GS_SEA * GV_UNIT)) { *ox = x, *oz = z; return true; }
  }
  return false;
}

/* ── the frame ───────────────────────────────────────────────────────── */
void gv_reset(void) {
  V.first = true;
  V.npuff = V.nring = 0;
  memset(V.bborn, 0xff, sizeof V.bborn);
}
void gv_counts(int *land_chunks, int *water_chunks, int *walkers, int *buildings, int *trees) {
  *land_chunks = V.c_land, *water_chunks = V.c_water, *walkers = V.c_walkers, *buildings = V.c_bld, *trees = V.c_trees;
}

void gv_frame(const gs_world *g, const gv_ui *ui, float alpha, float dt) {
  V.time += dt;
  V.c_land = V.c_water = 0;
  {
    cw_sky_state sky;
    cw_sky_get_state(cw_scene_app_tree(), &sky);
    if (sky.active) V.sun_dir[0] = sky.sun_direction.x, V.sun_dir[1] = sky.sun_direction.y, V.sun_dir[2] = sky.sun_direction.z;
    V.sun_dir[3] = V.time;
    cw_surface_set_global("gswater", "sun", V.sun_dir, 4);
  }
  /* the land: new targets for the chunks the rules changed; the shown heights ease to them */
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      gs_world *gw = (gs_world *)g; /* the view takes the rules' dirty marks (the only write it makes) */
      if (gw->land_dirty[cz][cx] || V.first) {
        gw->land_dirty[cz][cx] = 0;
        target_chunk(g, cx, cz);
        V.anim[cz][cx] = 1;
      }
    }
  if (V.first) memcpy(V.RH, V.TH, sizeof V.RH);
  static uint8_t rebuild[GS_CHUNKS][GS_CHUNKS];
  memset(rebuild, 0, sizeof rebuild);
  float k = fminf(1, dt * 7.0f);
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      if (!V.anim[cz][cx]) continue;
      float most = 0;
      for (int j = cz * GS_CHUNK * SUB; j <= (cz + 1) * GS_CHUNK * SUB; j++)
        for (int i = cx * GS_CHUNK * SUB; i <= (cx + 1) * GS_CHUNK * SUB; i++) {
          float d = V.TH[j][i] - V.RH[j][i];
          if (fabsf(d) < 0.002f) V.RH[j][i] = V.TH[j][i];
          else V.RH[j][i] += d * k, most = fmaxf(most, fabsf(d));
        }
      if (most == 0) V.anim[cz][cx] = 0;
      /* this chunk and its neighbours (their edge vertices and normals share these samples) */
      for (int dz = -1; dz <= 1; dz++)
        for (int dx = -1; dx <= 1; dx++) {
          int nx = cx + dx, nz = cz + dz;
          if (nx >= 0 && nz >= 0 && nx < GS_CHUNKS && nz < GS_CHUNKS) rebuild[nz][nx] = 1;
        }
    }
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++)
      if (rebuild[cz][cx]) build_land(g, cx, cz);
  /* the water */
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      gs_world *gw = (gs_world *)g;
      if (gw->water_dirty[cz][cx] || V.first) gw->water_dirty[cz][cx] = 0, build_water(g, cx, cz);
    }
  frame_camera(ui, dt);
  frame_walkers(g, alpha);
  frame_buildings(g, dt);
  bool land_moving = false;
  for (int cz = 0; cz < GS_CHUNKS && !land_moving; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++)
      if (V.anim[cz][cx]) { land_moving = true; break; }
  if (land_moving) V.tree_land = ~g->land_ver; /* the trees follow the swelling land */
  frame_trees(g);
  frame_preview(g, ui);
  frame_ways(g, ui, alpha);
  frame_effects(dt);
  /* the cursor: a ring on the point A and B shape and a soft beam over it */
  {
    float px = (float)ui->pt_x, pz = (float)ui->pt_z, y = gv_ground(px, pz);
    float pulse = ui->shaping ? 1.0f + 0.12f * sinf(V.time * 12) : 1.0f + 0.05f * sinf(V.time * 3);
    set_obj(V.cursor_ring, px, y + 0.06f, pz, pulse, V.time * 0.6f, ui->cursor);
    set_obj(V.cursor_beam, px, y, pz, 1, 0, ui->cursor);
    t3_material *rm = V.cursor_ring->materials[0];
    rm->color = ui->shaping > 0 ? rgb(1.0f, 0.85f, 0.4f) : ui->shaping < 0 ? rgb(0.5f, 0.8f, 1.0f) : rgb(1.0f, 1.0f, 1.0f);
  }
  {
    bool fs = g->flag_set[0];
    float fx = (float)g->flag_x[0] + 0.5f, fz = (float)g->flag_z[0] + 0.5f;
    float wave = sinf(V.time * 3.2f) * 0.2f;
    set_obj(V.flag_pole, fx, fs ? gv_ground(fx, fz) : 0, fz, 1, 0, fs);
    set_obj(V.flag_cloth, fx, fs ? gv_ground(fx, fz) + 1.05f : 0, fz, 1, wave, fs);
    float gx = floorf(ui->cur_x) + 0.5f, gz = floorf(ui->cur_z) + 0.5f;
    set_obj(V.ghost_pole, gx, gv_ground(gx, gz), gz, 1, 0, ui->placing_flag);
    set_obj(V.ghost_cloth, gx, gv_ground(gx, gz) + 1.05f, gz, 1, wave, ui->placing_flag);
  }
  V.first = false;
}

/* ── start up ────────────────────────────────────────────────────────── */
void gv_init(cw_node root) {
  memset(&V, 0, sizeof V);
  V.rng = 777;
  V.root = root;
  V.first = true;
  V.yaw = PI * 0.25f;
  memset(V.bborn, 0xff, sizeof V.bborn);
  V.cam = cw_node_get(root, "Main/Camera");
  V.sun = cw_node_get(root, "Main/Sun");
  V.sun_dir[0] = 0.5f, V.sun_dir[1] = 0.7f, V.sun_dir[2] = 0.3f;
  V.noise = noise_texture();
  V.ripples = ripple_texture();
  V.soft = soft_texture();
  /* the land */
  {
    static const cw_surface_param lp[] = { { "noise", CW_SURFACE_TEXTURE } };
    cw_surface_register(&(cw_surface_desc){ .name = "gsland", .params = lp, .param_count = 1 });
    V.land_mat = t3_mesh_standard_material_new(0xffffff);
    V.land_mat->roughness = 0.94f;
    cw_surface_apply(V.land_mat, "gsland");
    cw_surface_set_texture(V.land_mat, "gsland", "noise", V.noise);
    cw_node n = holder("Land");
    for (int cz = 0; cz < GS_CHUNKS; cz++)
      for (int cx = 0; cx < GS_CHUNKS; cx++) {
        V.land_geo[cz][cx] = grid(CV, true);
        V.land[cz][cx] = mesh_in(n, V.land_geo[cz][cx], V.land_mat, true);
        t3_release(V.land_geo[cz][cx]);
      }
    /* under the world's rim: a skirt of sea bed out to the open sea's edge */
    t3_geometry *bed = t3_plane_geometry_new(1400, 1400, 1, 1);
    t3_geometry_rotate_x(bed, -PI * 0.5f);
    t3_geometry_translate(bed, 0, (float)GS_HMIN * GV_UNIT - 0.2f, 0);
    float *zero = calloc(4 * 4, sizeof(float));
    for (int i = 0; i < 4; i++) zero[i * 4 + 1] = 1; /* wet sea bed */
    t3_geometry_set_named_attribute(bed, "gs", t3_attribute_new(T3_FLOAT32, zero, 4, 4));
    free(zero);
    t3_mesh *bm = mesh_in(n, bed, V.land_mat, false);
    bm->base.frustum_culled = false;
    t3_release(bed);
  }
  /* the water and the open sea */
  {
    static const cw_surface_param wp[] = {
      { "shallow", CW_SURFACE_COLOR, .value = { 0.32f, 0.78f, 0.78f, 1 } },
      { "deep", CW_SURFACE_COLOR, .value = { 0.03f, 0.16f, 0.30f, 1 } },
      { "sun", CW_SURFACE_VEC4, .value = { 0.5f, 0.7f, 0.3f, 0 } },
      { "noise", CW_SURFACE_TEXTURE },
      { "ripples", CW_SURFACE_TEXTURE },
    };
    cw_surface_register(&(cw_surface_desc){ .name = "gswater", .params = wp, .param_count = 5 });
    V.water_mat = t3_mesh_standard_material_new(0xffffff);
    V.water_mat->roughness = 0.12f, V.water_mat->metalness = 0;
    V.water_mat->transparent = true, V.water_mat->depth_write = true;
    cw_surface_apply(V.water_mat, "gswater");
    cw_surface_set_texture(V.water_mat, "gswater", "noise", V.noise);
    cw_surface_set_texture(V.water_mat, "gswater", "ripples", V.ripples);
    cw_node n = holder("Water");
    for (int cz = 0; cz < GS_CHUNKS; cz++)
      for (int cx = 0; cx < GS_CHUNKS; cx++) {
        V.water_geo[cz][cx] = grid(WV, false);
        V.water[cz][cx] = mesh_in(n, V.water_geo[cz][cx], V.water_mat, false);
        V.water[cz][cx]->base.render_order = 1;
        t3_release(V.water_geo[cz][cx]);
      }
    /* the open sea: four sheets round the world */
    /* a hair lower than the world's own water and a tile under it, so no crack shows where the meshes meet */
    const float S = GS_SEA * GV_UNIT - 0.012f, E = 700, H = OFF - 1.0f;
    const float rects[4][4] = { { -E, -E, E, -H }, { -E, H, E, E }, { -E, -H, -H, H }, { H, -H, E, H } };
    for (int r = 0; r < 4; r++) {
      t3_geometry *geo = t3_geometry_new();
      float p[12] = { rects[r][0], S, rects[r][1], rects[r][2], S, rects[r][1], rects[r][0], S, rects[r][3], rects[r][2], S, rects[r][3] };
      float nrm[12] = { 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0 };
      float wd[16] = { 4, 0, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0 };
      uint16_t idx[6] = { 0, 2, 1, 1, 2, 3 };
      t3_geometry_set_attribute(geo, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, p, 4, 3));
      t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nrm, 4, 3));
      t3_geometry_set_named_attribute(geo, "wd", t3_attribute_new(T3_FLOAT32, wd, 4, 4));
      t3_geometry_set_index(geo, t3_attribute_new(T3_UINT16, idx, 6, 1));
      t3_mesh *m = mesh_in(n, geo, V.water_mat, false);
      m->base.render_order = 1, m->base.frustum_culled = false;
      t3_release(geo);
    }
  }
  /* walkers */
  {
    t3_geometry *b = t3_cylinder_geometry_new(0.065f, 0.105f, 0.26f, 7, 1, false);
    V.body = inst_lit("Walkers", b, 0.85f, GS_MAX_WALKERS, true);
    t3_geometry *h = t3_icosahedron_geometry_new(0.075f, 1);
    V.head = inst_lit("Heads", h, 0.7f, GS_MAX_WALKERS, true);
    t3_geometry *l = t3_box_geometry_new(0.045f, 0.17f, 0.05f, 1, 1, 1);
    t3_geometry_translate(l, 0, -0.085f, 0);
    V.legs = inst_lit("Legs", l, 0.9f, GS_MAX_WALKERS * 2, true);
    t3_geometry *ban = t3_box_geometry_new(0.02f, 0.5f, 0.02f, 1, 1, 1);
    t3_geometry_translate(ban, 0.09f, 0.25f, 0);
    V.banner = inst_lit("Leader", ban, 0.6f, 4, true);
  }
  /* settlements */
  {
    t3_geometry *w = t3_box_geometry_new(1, 1, 1, 1, 1, 1);
    t3_geometry_translate(w, 0, 0.5f, 0);
    V.wall = inst_lit("Walls", w, 0.9f, MAX_BLD * 5, true);
    t3_geometry *r = t3_cone_geometry_new(1, 1, 4, 1, false);
    t3_geometry_translate(r, 0, 0.5f, 0);
    V.roof = inst_lit("Roofs", r, 0.8f, MAX_BLD, true);
    t3_geometry *t = t3_cylinder_geometry_new(1, 1, 1, 8, 1, false);
    t3_geometry_translate(t, 0, 0.5f, 0);
    V.tower = inst_lit("Towers", t, 0.9f, 4 * 64, true);
    t3_geometry *tr = t3_cone_geometry_new(1, 1, 8, 1, false);
    t3_geometry_translate(tr, 0, 0.5f, 0);
    V.troof = inst_lit("TowerRoofs", tr, 0.8f, 4 * 64, true);
    t3_geometry *p = t3_cylinder_geometry_new(0.012f, 0.012f, 1, 4, 1, false);
    t3_geometry_translate(p, 0, 0.5f, 0);
    V.pole = inst_lit("Poles", p, 0.8f, MAX_BLD, false);
    t3_geometry *pe = t3_box_geometry_new(0.2f, 0.11f, 0.01f, 1, 1, 1);
    t3_geometry_translate(pe, 0.1f, 0, 0);
    V.pennant = inst_lit("Pennants", pe, 0.7f, MAX_BLD, false);
  }
  /* trees */
  {
    t3_geometry *tk = t3_cylinder_geometry_new(0.03f, 0.05f, 0.36f, 5, 1, false);
    t3_geometry_translate(tk, 0, 0.18f, 0);
    V.trunk = inst_lit("Trunks", tk, 0.95f, MAX_TREES, true);
    t3_geometry *cr = t3_icosahedron_geometry_new(0.26f, 1);
    V.crown = inst_lit("Crowns", cr, 0.9f, MAX_TREES, true);
    t3_geometry *pn = t3_cone_geometry_new(0.2f, 0.7f, 7, 1, false);
    t3_geometry_translate(pn, 0, 0.35f, 0);
    V.pine = inst_lit("Pines", pn, 0.9f, MAX_TREES, true);
  }
  /* the ways, rings and puffs */
  {
    t3_geometry *d = t3_circle_geometry_new(1, 10);
    t3_geometry_rotate_x(d, -PI * 0.5f);
    V.dots = inst_glow("Ways", d, MAX_DOTS, T3_ADDITIVE_BLENDING, NULL);
    t3_geometry *rg = t3_ring_geometry_new(0.93f, 1.0f, 48, 1);
    t3_geometry_rotate_x(rg, -PI * 0.5f);
    V.rings_im = inst_glow("Rings", rg, MAX_RING, T3_ADDITIVE_BLENDING, NULL);
    t3_geometry *q = t3_plane_geometry_new(1, 1, 1, 1);
    V.puff_add = inst_glow("Sparkles", q, MAX_PUFF, T3_ADDITIVE_BLENDING, V.soft);
    t3_geometry *q2 = t3_plane_geometry_new(1, 1, 1, 1);
    V.puff_dust = inst_glow("Dust", q2, MAX_PUFF, T3_NORMAL_BLENDING, V.soft);
    V.puff_dust->mesh.materials[0]->opacity = 0.5f;
  }
  /* the cursor and the flag */
  {
    cw_node n = holder("Cursor");
    t3_geometry *rg = t3_ring_geometry_new(0.28f, 0.38f, 32, 1);
    t3_geometry_rotate_x(rg, -PI * 0.5f);
    t3_material *rm = t3_mesh_basic_material_new(0xffffff);
    rm->transparent = true, rm->depth_write = false, rm->depth_test = false, rm->opacity = 0.9f;
    V.cursor_ring = mesh_in(n, rg, rm, false);
    V.cursor_ring->base.render_order = 5;
    t3_release(rg), t3_release(rm);
    t3_geometry *bg = t3_cylinder_geometry_new(0.03f, 0.03f, 2.2f, 6, 1, true);
    t3_geometry_translate(bg, 0, 1.1f, 0);
    t3_material *bm = t3_mesh_basic_material_new(0xfff0c0);
    bm->transparent = true, bm->depth_write = false, bm->blending = T3_ADDITIVE_BLENDING, bm->opacity = 0.35f;
    V.cursor_beam = mesh_in(n, bg, bm, false);
    V.cursor_beam->base.render_order = 4;
    t3_release(bg), t3_release(bm);
    t3_geometry *pg = t3_cylinder_geometry_new(0.025f, 0.03f, 1.3f, 6, 1, false);
    t3_geometry_translate(pg, 0, 0.65f, 0);
    t3_geometry *cg = t3_box_geometry_new(0.5f, 0.3f, 0.02f, 1, 1, 1);
    t3_geometry_translate(cg, 0.25f, 0, 0);
    t3_material *pm = t3_mesh_standard_material_new(0x5a4630);
    t3_material *cm = t3_mesh_standard_material_new(0xffd24d);
    cm->emissive = rgb(0.35f, 0.25f, 0.05f), cm->side = T3_DOUBLE_SIDE;
    V.flag_pole = mesh_in(n, pg, pm, true);
    V.flag_cloth = mesh_in(n, cg, cm, true);
    t3_material *gm = t3_mesh_basic_material_new(0xffd24d);
    gm->transparent = true, gm->opacity = 0.45f, gm->depth_write = false;
    V.ghost_pole = mesh_in(n, pg, gm, false);
    V.ghost_cloth = mesh_in(n, cg, gm, false);
    t3_release(pg), t3_release(cg), t3_release(pm), t3_release(cm), t3_release(gm);
  }
  /* the settle preview: 25 tiles, 3 x 3 vertices each */
  {
    enum { NV = 25 * 9 };
    V.preview_geo = t3_geometry_new();
    float *zero = calloc(NV * 3, sizeof(float));
    t3_geometry_set_attribute(V.preview_geo, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, zero, NV, 3));
    t3_geometry_set_attribute(V.preview_geo, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, zero, NV, 3));
    free(zero);
    uint16_t idx[25 * 8 * 3];
    int k = 0;
    for (int t = 0; t < 25; t++)
      for (int b = 0; b < 2; b++)
        for (int a = 0; a < 2; a++) {
          uint16_t v0 = (uint16_t)(t * 9 + b * 3 + a), v1 = (uint16_t)(v0 + 1), v2 = (uint16_t)(v0 + 3), v3 = (uint16_t)(v2 + 1);
          idx[k++] = v0, idx[k++] = v2, idx[k++] = v1, idx[k++] = v1, idx[k++] = v2, idx[k++] = v3;
        }
    t3_geometry_set_index(V.preview_geo, t3_attribute_new(T3_UINT16, idx, k, 1));
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    m->vertex_colors = true, m->transparent = true, m->depth_write = false, m->blending = T3_ADDITIVE_BLENDING;
    V.preview = mesh_in(holder("Preview"), V.preview_geo, m, false);
    V.preview->base.render_order = 2, V.preview->base.receive_shadow = false, V.preview->base.frustum_culled = false;
    t3_release(m), t3_release(V.preview_geo);
  }
}
