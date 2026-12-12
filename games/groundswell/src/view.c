/* Groundswell's 3D view (view.h).
 *
 *   the land     GS_CHUNKS x GS_CHUNKS meshes, each a chunk of the world. The lattice, softened, is a smooth field of
 *                levels (RH), and the ground is that field cut as terraces (cut()): a tile between two levels is flat, a
 *                steep bank, flat again, so every level is a step you can see. The mesh's vertices slide to the banks'
 *                feet and lips, so those run in clean lines whichever way they go. The field eases toward the lattice's,
 *                so a raised point swells up out of the ground; only the part of a mesh that moved is written and sent.
 *                Drawn by shaders/gsland.mjs; the `gs` attribute carries the field and the way it climbs, and how open
 *                to the sky a vertex is.
 *   the water    a mesh a chunk over the lattice points, its surface each wet tile's level, the land cutting the
 *                shore; shaders/gswater.mjs tints it by depth, moves its ripples with the flow, rolls swells in to
 *                the shore. The open sea round the world is four sheets of the same water.
 *   the reach    where each god may shape, as a texture over the world that both of those read: the land past the
 *                player's drains of colour and a blue line marks it; the rival's a red one.
 *   walkers      instanced people (models.c), a band of several for a walker that carries many; settlements a model a
 *                tier, the roofs and the cloths in their people's colour; trees and boulders on the wild ground.
 *   readability  the cursor's ring on the lattice point A and B shape, the level ground near it lit (green at the
 *                cursor's own height), the square a home there would have or the level tool would level, the ways of
 *                the walkers near the cursor as dots to where they are going (coloured by what they are doing), the
 *                rally flags, and the rival's hand where it is at work. */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/environment.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/surface.h"
#include "fx.h"
#include "models.h"
#include "powers.h"
#include "three.h"
#include "worlds.h"

#define PI 3.14159265f
#define SUB 3
#define RP (GS_W * SUB + 1)        /* shown field samples a side */
#define MS 4                       /* the land's vertices a tile */
#define CV (GS_CHUNK * MS + 1)     /* vertices a land chunk side */
#define WV (GS_CHUNK + 1)          /* vertices a water chunk side */
#define OFF (GS_W * 0.5f)          /* tile units to world metres: x - OFF */
static float Z = 1; /* the eye's distance against the normal view's: 0.40 close to 1.8 wide */
#define VIEW_R (31.0f * (Z > 0.75f ? Z : 0.75f))               /* instances are kept within this many tiles of the view's middle */
#define MAX_TREES 10000            /* of everything that grows, drawn at once */
/* what grows: each kind's shapes */
static const struct { int kind, seed; const char *name; } GROWS[] = { { GM_OAK, 0, "Oak" }, { GM_OAK, 1, "Oak2" }, { GM_OAK, 2, "Oak3" }, { GM_BIRCH, 0, "Birch" }, { GM_BIRCH, 1, "Birch2" }, { GM_APPLE, 0, "Apple" }, { GM_APPLE, 1, "Apple2" }, { GM_SPRUCE, 0, "Spruce" }, { GM_SPRUCE, 1, "Spruce2" }, { GM_PINE, 0, "Pine" }, { GM_PINE, 1, "Pine2" }, { GM_WILLOW, 0, "Willow" }, { GM_BUSH, 0, "Bush" }, { GM_BUSH, 1, "Bush2" }, { GM_TUFT, 0, "Tuft" }, { GM_TUFT, 1, "Tuft2" }, { GM_LONG, 0, "LongGrass" }, { GM_FERN, 0, "Fern" }, { GM_STUMP, 0, "Stump" }, { GM_WHEAT, 0, "Wheat" }, { GM_VEG, 0, "Greens" }, { GM_FENCE, 0, "Fences" }, { GM_HEDGE, 0, "Hedges" } };
enum { GROWN = (int)(sizeof GROWS / sizeof GROWS[0]), FIRST_LOW = 12, FIRST_GRASS = 14 };
static t3_instanced_mesh *GROW[GROWN];
static t3_geometry *GROW_GEO[GROWN][2]; /* for near, and for further off (they change places in the midst of a step of the view, while all of it is on the move) */
static bool low_of(int k) { return k == 12 || k == 13 || k == 22; }
static t3_material *LEAVES; /* what they are all painted with */
static int grow_cap(int k) { return k == 22 ? 700 : k < FIRST_LOW ? 900 : k < FIRST_GRASS ? 1500 : k < 18 ? 3000 : k == 18 ? 200 : k < 21 ? 4200 : 900; }
#define MAX_PEOPLE 1400            /* drawn at once */
#define PT 512                      /* the paths' texture, texels a side: a window on the world round the view, */
#define PT_TILES 128                /* this many tiles wide, wrapping (what is further is out of sight) */
#define MAX_HOMES 200               /* of a tier, drawn at once */
#define MAX_DOTS 500
#define MAX_PUFF 700
#define MAX_RING 48
#define GLOW_R 4                   /* the level ground lit round the cursor (tiles) */
#define FOV 18.0f                 /* a long lens, as a model is photographed */
#define PITCH 0.82f
/* how big things are: a level's height and a person's (metres: a tile is a metre whatever they are), the homes' models
 * (across, and up), the trees', how far off the eye is, how many of a home's people are out */
static struct { float unit, person, home, homey, tree, dist, out; } SC = { 0.78f, 0.60f, 1.0f, 1.0f, 1.45f, 48.5f, 1.6f };
#define GV_UNIT SC.unit
#define PERSON SC.person
#define HOME_S SC.home
#define DIST SC.dist
void gv_scale(int which) {
  static const float S[3][7] = { { 0.60f, 1.27f, 1.0f, 1.0f, 1.0f, 59.0f, 1.0f }, { 0.68f, 0.96f, 1.12f, 1.25f, 1.25f, 52.0f, 1.3f }, { 0.78f, 0.74f, 1.0f, 1.0f, 1.45f, 50.0f, 1.6f } };
  const float *s = S[which < 0 ? 0 : which > 2 ? 2 : which];
  SC.unit = s[0], SC.person = s[1], SC.home = s[2], SC.homey = s[3], SC.tree = s[4], SC.dist = s[5], SC.out = s[6];
}

static const t3_color FACTION[GS_FACTIONS] = { { 0.015f, 0.26f, 1.0f }, { 1.0f, 0.050f, 0.020f } };

typedef struct { float x, y, z, vx, vy, vz, t, life, size; t3_color c; bool add; } puff;
typedef struct { float x, y, z, t, life, r; t3_color c; } ring;
typedef struct { int i0, i1, j0, j1; bool on; } rect; /* shown samples still moving */

static struct {
  cw_node root, cam, sun;
  float RH[RP][RP], TH[RP][RP];
  float RO[RP][RP], TO[RP][RP], RC[RP][RP], TC[RP][RP], RM[RP][RP], TM[RP][RP]; /* how much of it is a mountain's bare rock (0..1), how deep in a tear, how much a mountain stands over the field (levels) */
  bool heaving;
  rect anim[GS_CHUNKS][GS_CHUNKS];
  uint32_t chunk_ver[GS_CHUNKS][GS_CHUNKS]; /* counts the chunk's changes (the trees on it follow) */
  t3_geometry *land_geo[GS_CHUNKS][GS_CHUNKS], *water_geo[GS_CHUNKS][GS_CHUNKS];
  t3_mesh *land[GS_CHUNKS][GS_CHUNKS], *water[GS_CHUNKS][GS_CHUNKS];
  t3_material *land_mat, *water_mat;
  t3_texture *noise, *sea, *ripples, *soft, *reach, *paths;
  uint8_t reach_px[GS_W * GS_W * 4];
  int reach_wait;
  float reach_show;
  bool first;
  /* instanced things */
  t3_instanced_mesh *body, *smock, *sash, *head, *armour, *cape, *blade, *arms, *sleeve, *legs, *shins, *gown, *hair[5], *spear, *hoe, *sheaf, *pack, *bucket, *blob, *fork, *dog, *tail, *washing, *wash, *ladder, *planks, *patch, *bell, *bellpost, *doorway, *sheep, *hen, *stick, *grave, *flowers, *gull, *wing, *boat;
  t3_instanced_mesh *pole, *cloth;
  t3_instanced_mesh *rock;
  t3_instanced_mesh *dots, *rings_im, *puff_add, *puff_dust;
  t3_mesh *cursor_ring, *cursor_beam, *ghost_pole, *ghost_cloth, *glow, *zone, *hand, *hand_ring, *hand_beam;
  t3_geometry *glow_geo, *zone_geo;
  /* trees: rebuilt when the land or the homes under the view change, or the view moves */
  int ntrees;
  float tree_cx, tree_cz;
  uint32_t tree_key;
  /* settlements' shown size (a new one rises, a new tier swells) */
  float bscale[GS_MAX_SETTLE];
  int32_t bborn[GS_MAX_SETTLE];
  puff puffs[MAX_PUFF];
  int npuff;
  ring rings[MAX_RING];
  int nring;
  /* the camera */
  float yaw, eye[3], at[3], cam_y;
  float hand_a, hand_dip, beacon_a;
  float time, sun_dir[4];
  uint32_t rng;
  int c_land, c_water, c_walkers, c_villagers, c_bld, c_trees;
} V;

/* the homes' models, a mesh a material: three kinds of each tier (b and c; a camp has the one), a home's by where it stands */
enum { KINDS = 3 };
static int kind_of(const gs_settle *s);
enum { H_PARTS = 12 };
static struct { t3_instanced_mesh *part[H_PARTS]; bool trim[H_PARTS], roof[H_PARTS]; int n; } HM[GS_TIERS + 1][KINDS];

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
#define FOOT 0.32f /* a bank's foot and lip: how far through the climb from one level to the next */
#define LIP 0.66f
/* the terrace's height (levels) at a field's value */
static float cut(float b) {
  if (b < 0) return b; /* (under the sea, no steps: its bed shelves away) */
  float f = floorf(b), t = (b - f - FOOT) / (LIP - FOOT);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return f + t * t * (3 - 2 * t);
}
/* the field at a place, and the way it climbs (levels a tile): the samples' quadratic B-spline, and a little wander, so
 * a bank's edge is no ruled line (level ground is far enough from a bank's foot for it to stay level) */
static float field(float x, float z, float *gx, float *gz) {
  float fx = x * SUB, fz = z * SUB;
  fx = fx < 0 ? 0 : fx > RP - 1 ? RP - 1 : fx, fz = fz < 0 ? 0 : fz > RP - 1 ? RP - 1 : fz;
  int ix = (int)(fx + 0.5f), iz = (int)(fz + 0.5f);
  float tx = fx - (float)ix, tz = fz - (float)iz;
  float wx[3] = { 0.5f * (0.5f - tx) * (0.5f - tx), 0.75f - tx * tx, 0.5f * (0.5f + tx) * (0.5f + tx) }, wz[3] = { 0.5f * (0.5f - tz) * (0.5f - tz), 0.75f - tz * tz, 0.5f * (0.5f + tz) * (0.5f + tz) };
  float dx[3] = { tx - 0.5f, -2 * tx, tx + 0.5f }, dz[3] = { tz - 0.5f, -2 * tz, tz + 0.5f }, b = 0, bx = 0, bz = 0;
  for (int q = 0; q < 3; q++) {
    int j = iz + q - 1;
    const float *row = V.RH[j < 0 ? 0 : j > RP - 1 ? RP - 1 : j];
    float s = 0, d = 0;
    for (int k = 0; k < 3; k++) {
      int i = ix + k - 1;
      float h = row[i < 0 ? 0 : i > RP - 1 ? RP - 1 : i];
      s += h * wx[k], d += h * dx[k];
    }
    b += s * wz[q], bx += d * wz[q], bz += s * dz[q];
  }
  if (gx) *gx = bx * SUB, *gz = bz * SUB;
  return b + (vnoise(x * 1.7f + 31, z * 1.7f + 17) - 0.5f) * 0.13f;
}
/* what the powers have made of it there: the rock's share and the tear's depth */
static float over(float a[RP][RP], float x, float z) {
  float fx = x * SUB, fz = z * SUB;
  int ix = clampi((int)fx, 0, RP - 2), iz = clampi((int)fz, 0, RP - 2);
  const float *q = &a[iz][ix];
  if (q[0] == 0 && q[1] == 0 && q[RP] == 0 && q[RP + 1] == 0) return 0;
  float tx = fx - (float)ix, tz = fz - (float)iz;
  return (q[0] * (1 - tx) + q[1] * tx) * (1 - tz) + (q[RP] * (1 - tx) + q[RP + 1] * tx) * tz;
}
/* the shown height (levels) where the field is b: the terraces, or a mountain's own rough side; less a tear, and the
 * waves of the ground as a power moves it */
static float tall(float b, float x, float z) {
  float y = cut(b), r = over(V.RO, x, z), c = over(V.RC, x, z);
  if (r > 0) {
    y = y * (1 - r) + (b + over(V.RM, x, z)) * r;
  }
  if (V.heaving) y += fx_heave(x, z) / GV_UNIT;
  return y - c;
}
float gv_ground(float x, float z) {
  float fx = x * SUB, fz = z * SUB;
  if (fx < 0) fx = 0;
  if (fz < 0) fz = 0;
  if (fx > RP - 1.001f) fx = RP - 1.001f;
  if (fz > RP - 1.001f) fz = RP - 1.001f;
  /* level ground, as most is: no more to work out */
  const float *q = &V.RH[(int)fz][(int)fx];
  float near = floorf(q[0] + 0.5f);
  if (fabsf(q[0] - near) < 0.10f && fabsf(q[1] - near) < 0.10f && fabsf(q[RP] - near) < 0.10f && fabsf(q[RP + 1] - near) < 0.10f && !V.heaving && !V.RO[(int)fz][(int)fx] && !V.RC[(int)fz][(int)fx] && !V.RO[(int)fz + 1][(int)fx + 1] && !V.RC[(int)fz + 1][(int)fx + 1]) return near * GV_UNIT;
  return tall(field(x, z, NULL, NULL), x, z) * GV_UNIT;
}

static bool CARRIED[MAX_PEOPLE]; /* a person drawn in somebody's arms, or going down in a bog */
/* how far the worst home's, tree's and walker's foot stands over the shown land (metres, above 0 floats), of all that
 * is drawn: each as its instance was put this frame (the matrices), at its base. lift is added (the gate's control) */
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
void gv_grounding(float lift, float *homes, float *trees, float *legs, float *deep, int *checked) {
  *homes = -1;
  for (int t = 1; t <= GS_TIERS; t++) {
    float feet[8][2];
    int nf = gm_home_feet(t, feet, 8);
    float sink = t == 1 ? 0.1f : 1.0f; /* how far its walls reach into the ground (models.c) */
    for (int kd = 0; kd < KINDS; kd++) {
    if (!HM[t][kd].n) continue;
    const t3_instanced_mesh *im = HM[t][kd].part[0];
    const float *m = (const float *)im->instance_matrix->array;
    for (int i = 0; i < im->count; i++, m += 16)
      for (int c = 0; c < nf; c++) {
        float gapv = m[13] - sink * m[5] + lift - gv_ground(m[0] * feet[c][0] + m[8] * feet[c][1] + m[12] + OFF, m[2] * feet[c][0] + m[10] * feet[c][1] + m[14] + OFF);
        if (gapv > *homes) *homes = gapv;
      }
    }
  }
  *trees = -1;
  for (int k = 0; k < FIRST_LOW; k++) *trees = fmaxf(*trees, base_gap(GROW[k], 0.08f, -0.3f, 0.08f, lift));
  *trees = fmaxf(*trees, base_gap(V.rock, 0.08f, -0.10f, 0.08f, lift));
  *legs = *deep = -1; /* a person's: the lower of the two boots' soles over the ground under it, as they are drawn (one leg of a stride is always in the air), and how far under it either goes */
  const float *l = (const float *)V.shins->instance_matrix->array;
  for (int i = 0; i + 1 < V.shins->count; i += 2) {
    float low = 99;
    for (int k = 0; k < 2; k++, l += 16)
      for (int c = 0; c < 2; c++) {
        float z = c ? GM_TOE : GM_HEEL;
        low = fminf(low, l[9] * z - l[5] * GM_SOLE + l[13] + lift - gv_ground(l[8] * z - l[4] * GM_SOLE + l[12] + OFF, l[10] * z - l[6] * GM_SOLE + l[14] + OFF));
      }
    if (!CARRIED[i / 2]) *legs = fmaxf(*legs, low), *deep = fmaxf(*deep, -low);
  }
  *checked = V.c_bld + V.ntrees + V.shins->count / 2;
}

/* the lattice heights at a shown sample, bilinear */
static float bil(const gs_world *g, int i, int j) {
  i = clampi(i, 0, RP - 1), j = clampi(j, 0, RP - 1);
  int x0 = i / SUB, z0 = j / SUB, rx = i % SUB, rz = j % SUB, x1 = x0 + (rx > 0), z1 = z0 + (rz > 0);
  float fx = (float)rx / SUB, fz = (float)rz / SUB;
  return (float)g->h[z0][x0] * (1 - fx) * (1 - fz) + (float)g->h[z0][x1] * fx * (1 - fz) + (float)g->h[z1][x0] * (1 - fx) * fz + (float)g->h[z1][x1] * fx * fz;
}
/* softened over the samples round it: a bank that runs across the lattice's grain is no staircase */
static float soft(const gs_world *g, int i, int j) {
  float b = 0;
  for (int dj = -1; dj <= 1; dj++)
    for (int di = -1; di <= 1; di++) b += bil(g, i + di, j + dj);
  return b / 9;
}
/* a chunk's new targets; the samples that must move */
static void target_chunk(const gs_world *g, int cx, int cz) {
  rect *r = &V.anim[cz][cx];
  int i0 = cx * GS_CHUNK * SUB, j0 = cz * GS_CHUNK * SUB;
  for (int j = j0; j <= j0 + GS_CHUNK * SUB; j++)
    for (int i = i0; i <= i0 + GS_CHUNK * SUB; i++) {
      float y = soft(g, i, j);
      V.TO[j][i] = fx_rocky(g, (float)i / SUB, (float)j / SUB), V.TC[j][i] = fx_carve(g, (float)i / SUB, (float)j / SUB) / GV_UNIT;
      { /* a mountain: rough, and as tall as it should look */
        float x = (float)i / SUB, z = (float)j / SUB;
        V.TM[j][i] = V.TO[j][i] > 0 ? (vnoise(x * 1.26f, z * 1.26f) - 0.5f) * 0.55f + (vnoise(x * 0.45f + 7, z * 0.45f) - 0.5f) * 0.7f + fx_cone(x, z) : 0;
      }
      V.TH[j][i] = y;
      if (y == V.RH[j][i] && V.TO[j][i] == V.RO[j][i] && V.TC[j][i] == V.RC[j][i] && V.TM[j][i] == V.RM[j][i]) continue;
      if (!r->on) *r = (rect){ i, i, j, j, true };
      if (i < r->i0) r->i0 = i;
      if (i > r->i1) r->i1 = i;
      if (j < r->j0) r->j0 = j;
      if (j > r->j1) r->j1 = j;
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

static float rh(int i, int j) { return cut(V.RH[clampi(j, 0, RP - 1)][clampi(i, 0, RP - 1)]); }
/* a chunk's vertices over samples i0..i1 x j0..j1 (the chunk's own cut of them): places, normals, the sky each sees */
static void land_verts(int cx, int cz, int i0, int i1, int j0, int j1) {
  int ci = cx * GS_CHUNK * MS, cj = cz * GS_CHUNK * MS;
  i0 = clampi(i0 * MS / SUB - 1, ci, ci + CV - 1), i1 = clampi(i1 * MS / SUB + 1, ci, ci + CV - 1), j0 = clampi(j0 * MS / SUB - 1, cj, cj + CV - 1), j1 = clampi(j1 * MS / SUB + 1, cj, cj + CV - 1);
  t3_geometry *geo = V.land_geo[cz][cx];
  t3_attribute *pa = geo->attributes[T3_ATTR_POSITION], *na = geo->attributes[T3_ATTR_NORMAL], *ga = t3_geometry_get_named_attribute(geo, "gs");
  float *pos = t3_attribute_f32(pa), *nor = t3_attribute_f32(na), *gs = t3_attribute_f32(ga);
  const float step = 1.0f / MS;
  for (int j = j0; j <= j1; j++)
    for (int i = i0; i <= i1; i++) {
      int k = (j - cj) * CV + (i - ci);
      float x = (float)i * step, z = (float)j * step, gx, gz, b = field(x, z, &gx, &gz), l2 = gx * gx + gz * gz;
      /* near a bank's foot or its lip the vertex slides onto it, up or down the climb */
      if (l2 > 0.12f && b > 0) {
        float t = b - floorf(b), to = t < (FOOT + LIP) * 0.5f ? FOOT + 0.03f : LIP - 0.03f, s = (to - t) / l2, far = s * s * l2;
        if (far < 0.14f * 0.14f) x += gx * s, z += gz * s, b = field(x, z, &gx, &gz);
      }
      float y = tall(b, x, z), rk = over(V.RO, x, z), cv = over(V.RC, x, z);
      pos[k * 3] = x - OFF, pos[k * 3 + 1] = y * GV_UNIT, pos[k * 3 + 2] = z - OFF;
      float t = (b - floorf(b) - FOOT) / (LIP - FOOT), st = b < 0 ? GV_UNIT : t <= 0 || t >= 1 ? 0 : 6 * t * (1 - t) / (LIP - FOOT) * GV_UNIT, dx = gx * st, dz = gz * st, l = sqrtf(dx * dx + 1 + dz * dz);
      if (rk > 0 || cv > 0) { /* (no bank's slope: its own) */
        const float e = 0.17f;
        dx = (tall(field(x + e, z, NULL, NULL), x + e, z) - tall(field(x - e, z, NULL, NULL), x - e, z)) * GV_UNIT / (2 * e);
        dz = (tall(field(x, z + e, NULL, NULL), x, z + e) - tall(field(x, z - e, NULL, NULL), x, z - e)) * GV_UNIT / (2 * e);
        l = sqrtf(dx * dx + 1 + dz * dz);
      }
      nor[k * 3] = -dx / l, nor[k * 3 + 1] = 1 / l, nor[k * 3 + 2] = -dz / l;
      int ri = i * SUB / MS, rj = j * SUB / MS;
      float round = (rh(ri - 1, rj) + rh(ri + 1, rj) + rh(ri, rj - 1) + rh(ri, rj + 1) + rh(ri - 2, rj) + rh(ri + 2, rj) + rh(ri, rj - 2) + rh(ri, rj + 2)) * 0.125f;
      gs[k * 4] = gx * (1 - rk), gs[k * 4 + 1] = 1.0f - (rk > 0 ? 0 : (round - y) * 0.80f) - 4 * cv, gs[k * 4 + 2] = b, gs[k * 4 + 3] = gz * (1 - rk);
    }
  int start = (j0 - cj) * CV, count = (j1 - j0 + 1) * CV;
  t3_attribute_add_update_range(pa, start, count), t3_attribute_add_update_range(na, start, count), t3_attribute_add_update_range(ga, start, count);
  pa->version++, na->version++, ga->version++;
  V.c_land++;
}
/* ── the water's meshes ──────────────────────────────────────────────── */
static void bound(t3_geometry *geo, int cx, int cz);
/* the flow as it is shown: the rules' own, eased in and out over a second or so. Water pushed aside by land raised
 * fast runs fast for a moment, and its foam would whiten a whole strait from one frame to the next (a flash): shown
 * eased, it swells and fades. A chunk still easing is drawn again. */
static float FLOW[GS_W][GS_W][2];
static bool near_view(float x, float z, float r);
static void ease_flow(const gs_world *g, float dt) {
  gs_world *gw = (gs_world *)g;
  float k = 1.0f - expf(-dt / 0.9f);
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      if (!V.first && !near_view(((float)cx + 0.5f) * GS_CHUNK, ((float)cz + 0.5f) * GS_CHUNK, VIEW_R + 24)) continue; /* (out of sight it waits, as the water does) */
      float most = 0;
      for (int z = cz * GS_CHUNK; z < (cz + 1) * GS_CHUNK; z++)
        for (int x = cx * GS_CHUNK; x < (cx + 1) * GS_CHUNK; x++) {
          float *f = FLOW[z][x], dx = g->vx[z][x] - f[0], dz = g->vz[z][x] - f[1];
          if (V.first) { f[0] = g->vx[z][x], f[1] = g->vz[z][x]; continue; }
          f[0] += dx * k, f[1] += dz * k;
          most = fmaxf(most, fmaxf(fabsf(dx), fabsf(dz)));
        }
      if (most > 0.006f) gw->water_dirty[cz][cx] = 1;
    }
}
static void build_water(const gs_world *g, int cx, int cz) {
  /* a chunk with a shore in it is drawn twice as fine: the water's edge, and the foam that follows it */
  static t3_geometry *FINE[GS_CHUNKS][GS_CHUNKS];
  bool shore = false;
  for (int b = -1; b <= GS_CHUNK + 1 && !shore; b++)
    for (int a = -1; a <= GS_CHUNK + 1; a++) if (g->h[clampi(cz * GS_CHUNK + b, 0, GS_P - 1)][clampi(cx * GS_CHUNK + a, 0, GS_P - 1)] >= 1) { shore = true; break; }
  enum { FV = GS_CHUNK * 2 + 1 };
  if (shore && !FINE[cz][cx]) FINE[cz][cx] = grid(FV, false), bound(FINE[cz][cx], cx, cz);
  t3_geometry *geo = shore ? FINE[cz][cx] : V.water_geo[cz][cx];
  V.water[cz][cx]->geometry = geo;
  const int W = shore ? FV : WV;
  const float unit = shore ? 0.5f : 1.0f;
  float *pos = t3_attribute_f32(geo->attributes[T3_ATTR_POSITION]);
  float *nor = t3_attribute_f32(geo->attributes[T3_ATTR_NORMAL]);
  t3_attribute *wa = t3_geometry_get_named_attribute(geo, "wd");
  float *wd = t3_attribute_f32(wa);
  bool any = false;
  static float S[FV][FV];
  float run = fx_tide(g);
  /* what is whole to a tile's corner is worked out once for it, though the water is drawn finer: the bed broadly, the bore */
  static float BROAD[GS_CHUNK + 1][GS_CHUNK + 1], UP[GS_CHUNK + 1][GS_CHUNK + 1], COV[GS_CHUNK + 1][GS_CHUNK + 1]; /* COV: how much of the ground about it is under water, while the sea is over the land */
  {
    static const float G5[5] = { 1 / 16.0f, 4 / 16.0f, 6 / 16.0f, 4 / 16.0f, 1 / 16.0f };
    static float ROW[GS_CHUNK + 9][GS_CHUNK + 1];
    for (int b = -4; b <= GS_CHUNK + 4; b++)
      for (int a = 0; a <= GS_CHUNK; a++) {
        int pz = clampi(cz * GS_CHUNK + b, 0, GS_P - 1);
        float v = 0;
        for (int d = -2; d <= 2; d++) v += (float)g->h[pz][clampi(cx * GS_CHUNK + a + d * 2, 0, GS_P - 1)] * G5[d + 2];
        ROW[b + 4][a] = v;
      }
    for (int b = 0; b <= GS_CHUNK; b++)
      for (int a = 0; a <= GS_CHUNK; a++) {
        float v = 0;
        for (int d = -2; d <= 2; d++) v += ROW[b + 4 + d * 2][a] * G5[d + 2];
        BROAD[b][a] = v, UP[b][a] = 0, COV[b][a] = 1;
        if (run <= 0) continue;
        int px = cx * GS_CHUNK + a, pz = cz * GS_CHUNK + b;
        bool bank = false;
        for (int q = 0; q < 4; q++) bank = bank || g->gr[clampi(pz - (q >> 1), 0, GS_W - 1)][clampi(px - (q & 1), 0, GS_W - 1)] > GS_TIDE_H - 0.1f; /* (none of it over ground it does not reach) */
        {
          static const float R4[4] = { 0.15f, 0.35f, 0.35f, 0.15f };
          float c = 0;
          for (int q = 0; q < 16; q++) c += R4[q & 3] * R4[q >> 2] * fminf(1, g->w[clampi(pz + (q >> 2) - 2, 0, GS_W - 1)][clampi(px + (q & 3) - 2, 0, GS_W - 1)] * 8);
          COV[b][a] = c;
        }
        if (!bank) UP[b][a] = fmaxf(fmaxf(fx_bore(g, px, pz), fx_bore(g, px - 1, pz)), fmaxf(fx_bore(g, px, pz - 1), fx_bore(g, px - 1, pz - 1)));
      }
  }
  for (int b = 0; b < W; b++)
    for (int a = 0; a < W; a++) {
      float X_ = (float)(cx * GS_CHUNK) + (float)a * unit, Z_ = (float)(cz * GS_CHUNK) + (float)b * unit;
      int px = (int)X_, pz = (int)Z_, k = b * W + a;
      /* the wet tiles round the point: their surface, flow and depth. Where none touches it, the nearest's surface runs on
       * in under the land, so the water's edge is where the land comes up through it */
      float s = 0, vx = 0, vz = 0, n = 0, lo = 1e9f, wet = 0;
      for (int tz = (int)floorf(Z_ - 0.75f); tz <= (int)floorf(Z_ + 0.7f); tz++)
        for (int tx = (int)floorf(X_ - 0.75f); tx <= (int)floorf(X_ + 0.7f); tx++) {
          if (tx < 0 || tz < 0 || tx >= GS_W || tz >= GS_W) { s += GS_SEA, n += 1, wet += 2; continue; }
          float gr = g->gr[tz][tx];
          if (gr < lo) lo = gr;
          if (g->w[tz][tx] > 0.012f) s += gr + g->w[tz][tx], vx += FLOW[tz][tx][0], vz += FLOW[tz][tx][1], wet += g->w[tz][tx], n += 1;
        }
      float ground = field(X_, Z_, NULL, NULL); /* (the land's own smooth lie: it runs out from the shore in no steps and no squares) */
      bool under = false;
      if (n < 1 && shore) {
        float s2 = 0, n2 = 0;
        for (int tz = pz - 2; tz <= pz + 1; tz++)
          for (int tx = px - 2; tx <= px + 1; tx++) if (tx >= 0 && tz >= 0 && tx < GS_W && tz < GS_W && g->w[tz][tx] > 0.012f) s2 += g->gr[tz][tx] + g->w[tz][tx], n2 += 1;
        if (n2 > 0 && s2 / n2 < lo - 0.05f) s = s2, n = n2, under = true;
      }
      /* and over a wider round, for the water's colour: no step of the bed shows in it */
      float broad = BROAD[pz - cz * GS_CHUNK][px - cx * GS_CHUNK], y, dep;
      if (n > 0) {
        y = s / n * GV_UNIT, dep = y - ground * GV_UNIT, any = any || !under;
        if (!under && fabsf(s / n - GS_SEA) > 0.1f) dep = fmaxf(dep, wet / n * 0.6f * GV_UNIT); /* (a pond's, or a stream's) */
        vx /= n, vz /= n;
      } else y = lo * GV_UNIT - 0.35f, dep = 0;
      {
        float bl = n > 0 ? fx_boil(g, (float)px, (float)pz) : 0; /* the sea boils where the hill will come */
        if (bl > 0.01f) {
          /* long streaks that wheel about where it will rise, few and far between */
          float qx = X_ - GS_MID, qz = Z_ - GS_MID, r = sqrtf(qx * qx + qz * qz) + 0.01f, an = atan2f(qz, qx), k1 = fabsf(an) / PI * 9, st = vnoise(k1 + r * 0.30f + (an < 0 ? 40 : 0), r * 0.42f - V.time * 0.22f);
          st = fmaxf(0, st - 0.64f) * 5.5f * fminf(1, (PI - fabsf(an)) * 4) * fminf(1, fabsf(an) * 4); /* (thin: a streak of churned water, never a white blot) */
          y += bl * (vnoise(X_ * 0.55f + V.time * 1.3f, Z_ * 0.55f - V.time) - 0.4f) * 0.55f, vx += -qz / r * bl * st * 0.055f, vz += qx / r * bl * st * 0.055f;
        }
      }
      if (run > 0 && n > 0 && !under) {
        float up = UP[pz - cz * GS_CHUNK][px - cx * GS_CHUNK];
        if (up > 0.02f) y += up * 0.30f, dep += up * 0.3f, up *= 0.35f + 1.1f * vnoise((float)px * 0.8f, (float)pz * 0.8f), vx += up * 0.13f, vz += up * 0.10f;
      }
      if (run > 0 && n > 0) y += run * (0.10f * sinf((float)px * 0.9f + (float)pz * 0.55f - V.time * 2.6f) + 0.06f * sinf((float)pz * 1.4f - (float)px * 0.5f - V.time * 3.4f));
      if (run > 0 && shore) { /* where the tide's edge lies over the land: a wandering line, no tile's corner in it */
        float u = X_ - (float)(cx * GS_CHUNK), v = Z_ - (float)(cz * GS_CHUNK);
        int i0 = clampi((int)u, 0, GS_CHUNK - 1), j0 = clampi((int)v, 0, GS_CHUNK - 1);
        u -= (float)i0, v -= (float)j0;
        float cov = (COV[j0][i0] * (1 - u) + COV[j0][i0 + 1] * u) * (1 - v) + (COV[j0 + 1][i0] * (1 - u) + COV[j0 + 1][i0 + 1] * u) * v;
        if (cov > 0.01f && cov < 0.985f) {
          float gy = ground * GV_UNIT, edge = (cov - 0.42f + 0.34f * (vnoise(X_ * 1.1f + 7, Z_ * 1.1f) - 0.5f)) * 0.75f;
          if (n <= 0 || under) { /* (a point with no water: the sheet runs on over the ground to where it thins out) */
            float level = g->sea * GV_UNIT;
            if (gy < level + 0.10f) y = fmaxf(level - 0.25f * (1 - cov), gy + 0.02f), any = true, n = 1, dep = edge;
          } else if (gy > -0.2f) dep = fminf(dep, edge + fmaxf(0, cov - 0.8f) * 8), y = fmaxf(y, fminf(gy + 0.02f, y + 0.12f));
        }
      }
      if (run > 0 && ground > 0.6f) y = fminf(y, 1.93f * GV_UNIT); /* (none of it slops up over a bank it has come against) */
      S[b][a] = y;
      pos[k * 3] = X_ - OFF, pos[k * 3 + 1] = y, pos[k * 3 + 2] = Z_ - OFF;
      float sp = sqrtf(vx * vx + vz * vz);
      if (sp > 0.25f) vx *= 0.25f / sp, vz *= 0.25f / sp, sp = 0.25f;
      wd[k * 4] = dep, wd[k * 4 + 1] = vx, wd[k * 4 + 2] = vz, wd[k * 4 + 3] = n > 0 ? fmaxf(fmaxf(dep, 0) * 0.25f, y - broad * GV_UNIT) : 0;
    }
  for (int b = 0; b < W; b++)
    for (int a = 0; a < W; a++) {
      int k = b * W + a, al = a > 0 ? a - 1 : a, ar = a < W - 1 ? a + 1 : a, bd = b > 0 ? b - 1 : b, bu = b < W - 1 ? b + 1 : b;
      float dx = (S[b][ar] - S[b][al]) / ((float)(ar - al) * unit), dz = (S[bu][a] - S[bd][a]) / ((float)(bu - bd) * unit);
      /* only gentle slopes shade: a shore vertex pulled under the land is no slope of the water's */
      dx = fmaxf(-0.6f, fminf(0.6f, dx)), dz = fmaxf(-0.6f, fminf(0.6f, dz));
      float l = sqrtf(dx * dx + 1 + dz * dz);
      nor[k * 3] = -dx / l, nor[k * 3 + 1] = 1 / l, nor[k * 3 + 2] = -dz / l;
    }
  geo->attributes[T3_ATTR_POSITION]->version++;
  geo->attributes[T3_ATTR_NORMAL]->version++;
  wa->version++;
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
/* gradient noise that tiles, its lattice turned and scaled by the whole numbers (a, b) so no two octaves' grids line up
 * with each other or with the picture's sides; u and v 0..1 across the tile */
static float turned_noise(float u, float v, int a, int b, int seed) {
  float X = (float)a * u + (float)b * v, Y = -(float)b * u + (float)a * v, fx = floorf(X), fy = floorf(Y), tx = X - fx, ty = Y - fy, g[4];
  int N = a * a + b * b;
  for (int k = 0; k < 4; k++) {
    int i = (int)fx + (k & 1), j = (int)fy + (k >> 1), p = ((a * i - b * j) % N + N) % N, q = ((b * i + a * j) % N + N) % N; /* (the same lattice point, whichever tile it is met in) */
    float an = hash2(p * 7 + seed * 131, q * 3 + seed) * 2 * PI;
    g[k] = cosf(an) * (tx - (float)(k & 1)) + sinf(an) * (ty - (float)(k >> 1));
  }
  float wx = tx * tx * tx * (tx * (tx * 6 - 15) + 10), wy = ty * ty * ty * (ty * (ty * 6 - 15) + 10);
  return g[0] + (g[1] - g[0]) * wx + (g[2] - g[0]) * wy + (g[0] - g[1] - g[2] + g[3]) * wx * wy;
}
static t3_texture *tile_texture(int R, const uint8_t *px) {
  t3_texture *t = t3_data_texture_new(R, R, px);
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->mag_filter = T3_LINEAR, t->min_filter = T3_LINEAR_MIPMAP_LINEAR;
  t->generate_mipmaps = true;
  return t;
}
/* two fields of soft noise (red, green): what the sea's colour, gusts and waves wander by */
static t3_texture *sea_texture(void) {
  enum { R = 256 };
  static const int8_t O[5][2] = { { 3, 1 }, { 4, -5 }, { 11, 3 }, { 13, -17 }, { 31, 12 } };
  uint8_t *px = malloc(R * R * 4);
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      uint8_t *p = px + (y * R + x) * 4;
      for (int c = 0; c < 2; c++) {
        float f = 0, amp = 1;
        for (int o = 0; o < 5; o++) f += turned_noise((float)x / R, (float)y / R, O[o][c], O[o][!c], o + 9 * c) * amp, amp *= 0.5f;
        f = 0.5f + f * 0.55f;
        p[c] = (uint8_t)lroundf((f < 0 ? 0 : f > 1 ? 1 : f) * 255);
      }
      p[2] = 0, p[3] = 255;
    }
  t3_texture *t = tile_texture(R, px);
  free(px);
  return t;
}
static t3_texture *ripple_texture(void) {
  enum { R = 128 };
  static const int8_t O[4][2] = { { 5, 2 }, { 7, -8 }, { 18, 7 }, { 23, -29 } };
  uint8_t *px = malloc(R * R * 4);
  static float hgt[R][R];
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float hv = 0, amp = 1;
      for (int o = 0; o < 4; o++) hv += turned_noise((float)x / R, (float)y / R, O[o][0], O[o][1], 40 + o) * amp, amp *= 0.5f;
      hgt[y][x] = hv * 2.6f;
    }
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float dx = hgt[y][(x + 1) % R] - hgt[y][(x + R - 1) % R], dy = hgt[(y + 1) % R][x] - hgt[(y + R - 1) % R][x];
      float nx = -dx * 0.9f, ny = -dy * 0.9f, nz = 1, l = sqrtf(nx * nx + ny * ny + nz * nz);
      uint8_t *p = px + (y * R + x) * 4;
      p[0] = (uint8_t)lroundf((nx / l * 0.5f + 0.5f) * 255), p[1] = (uint8_t)lroundf((ny / l * 0.5f + 0.5f) * 255);
      p[2] = (uint8_t)lroundf((nz / l * 0.5f + 0.5f) * 255), p[3] = 255;
    }
  t3_texture *t = tile_texture(R, px);
  free(px);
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
static t3_instanced_mesh *inst_lit(const char *name, t3_geometry *geo, float rough, int count, bool cast, bool vcol, const float *sway) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->roughness = rough;
  m->vertex_colors = vcol;
  if (sway) cw_surface_apply(m, "gssway"), cw_surface_set(m, "gssway", "wind", sway, 4);
  t3_instanced_mesh *im = inst(name, geo, m, count, cast);
  if (!sway) t3_release(m); /* (the surface's table keeps a swaying one) */
  t3_release(geo);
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
  if (!im->count) return;
  t3_attribute_add_update_range(im->instance_matrix, 0, im->count);
  if (im->instance_color) t3_attribute_add_update_range(im->instance_color, 0, im->count);
  im->instance_matrix->version++;
  if (im->instance_color) im->instance_color->version++;
}
static bool near_view(float x, float z, float r) {
  float dx = x - V.at[0] - OFF, dz = z - V.at[2] - OFF;
  return dx * dx + dz * dz < r * r;
}

/* a home's door looks one of the two ways the view can see it, a little off square */
static float home_turn(const gs_settle *s) { return (hash2(s->tx * 7, s->tz * 13) < 0.5f ? 0 : PI * 0.5f) + (hash2(s->tx * 3, s->tz * 5) - 0.5f) * 0.16f; }

/* ── the homes' models (assets-src/homes.py): a mesh a material ───────── */
static const char *const HMAT[] = { "plaster", "rubble", "dressed", "clay", "thatch", "slate", "timber", "glass", "trim", "plain" };
enum { HMATS = 10 };
static t3_material *HMATERIAL[HMATS];
static t3_texture *cloth_texture(int k);
static t3_texture *photo(const char *name, char k) {
  char path[64];
  snprintf(path, sizeof path, "tex/%s_%c.jpg", name, k);
  t3_texture *t = cw_res_texture(cw_res_load(path, CW_RES_TEXTURE));
  if (t) t->wrap_s = t->wrap_t = T3_REPEAT, t->anisotropy = 4;
  return t;
}
static void home_materials(void) {
  for (int i = 0; i < HMATS; i++) {
    t3_material *m = t3_mesh_standard_material_new(0xffffff);
    m->vertex_colors = true, m->roughness = 0.95f;
    if (i <= 6) { /* the photographed ones */
      t3_material_set_map(m, photo(HMAT[i], 'c'));
      t3_material_set_texture(m, T3_NORMAL_MAP, photo(HMAT[i], 'n'));
      t3_material_set_texture(m, T3_ROUGHNESS_MAP, photo(HMAT[i], 'p'));
      m->roughness = 1.0f;
      m->normal_scale = (t3_vec2){ 1.2f, 1.2f };
    } else if (i == 7) m->roughness = 0.25f, m->emissive = rgb(0.20f, 0.11f, 0.035f);
    if (i == 8) t3_material_set_map(m, cloth_texture(0)), t3_material_set_texture(m, T3_NORMAL_MAP, cloth_texture(1)), t3_material_set_texture(m, T3_ROUGHNESS_MAP, photo("plaster", 'p')), m->roughness = 1.0f;
    cw_surface_apply(m, "gsghost");
    static const t3_color LIME[HMATS] = { { 1.42f, 1.34f, 1.16f }, { 1.85f, 1.62f, 1.24f }, { 2.10f, 1.80f, 1.32f }, { 1.34f, 1.02f, 0.80f }, { 1.9f, 1.65f, 1.05f }, { 1.45f, 1.42f, 1.42f }, { 1.5f, 1.25f, 0.95f }, { 1, 1, 1 }, { 1, 1, 1 }, { 1.2f, 1.1f, 0.95f } };
    m->color = LIME[i]; /* sun-bleached: honey stone, clean limewash, warm tile */
    HMATERIAL[i] = m;
  }
}
/* dyed cloth that hangs in folds, for the homes' banners and awnings: its colour (k 0) or its normals */
static t3_texture *cloth_texture(int k) {
  enum { R = 128 };
  uint8_t *px = malloc(R * R * 4);
  for (int y = 0; y < R; y++)
    for (int x = 0; x < R; x++) {
      float u = (float)x / R * 2 * PI, v = (float)y / R * 2 * PI, f = cosf(u * 5 + 0.8f * sinf(v) + 1.1f * sinf(u)), df = -sinf(u * 5 + 0.8f * sinf(v) + 1.1f * sinf(u));
      float weave = ((x ^ y) & 1 ? 1.0f : 0.94f) * (0.92f + 0.08f * hash2(x / 2, y));
      uint8_t *p = px + (y * R + x) * 4;
      p[3] = 255;
      if (!k) p[0] = p[1] = p[2] = (uint8_t)(255 * weave * (0.80f + 0.18f * f));
      else p[0] = (uint8_t)(127 - 70 * df), p[1] = 127, p[2] = 225;
    }
  t3_texture *t = t3_data_texture_new(R, R, px);
  free(px);
  t->wrap_s = t->wrap_t = T3_REPEAT, t->mag_filter = T3_LINEAR, t->min_filter = T3_LINEAR_MIPMAP_LINEAR, t->generate_mipmaps = true, t->anisotropy = 4;
  return t;
}
static int kind_of(const gs_settle *s) {
  int k = (int)(hash2(s->tx * 13 + 5, s->tz * 7 + 3) * 2.999f);
  return HM[s->tier][k].n ? k : 0;
}
static struct { int tier, kind; } HLOAD;
/* places on a home's model, read off it as it loads: on its roofs, at its windows (each with the way it faces) */
enum { SPOTS = 16 };
typedef struct { t3_vec3 at, out; } spot;
static struct { spot roof[SPOTS], win[SPOTS]; int nroof, nwin; float ext[2], eave[2]; /* how far its roofs reach across and deep, and how high their edges are there */ } ON[GS_TIERS + 1][KINDS];
static void spots_of(t3_geometry *geo, spot *out, int *n, bool roof) {
  const t3_attribute *pa = geo->attributes[T3_ATTR_POSITION], *ia = geo->index;
  if (!pa || pa->type != T3_FLOAT32) return;
  int tris = (ia ? ia->count : pa->count) / 3;
  const float *p = (const float *)pa->array;
  /* the biggest faces first, no two near each other */
  for (int pass = 0; pass < SPOTS && *n < SPOTS; pass++) {
    float best = 0;
    spot bs = { { 0 } };
    for (int t = 0; t < tris; t++) {
      int ix[3];
      for (int c = 0; c < 3; c++) ix[c] = !ia ? t * 3 + c : ia->type == T3_UINT16 ? ((const uint16_t *)ia->array)[t * 3 + c] : (int)((const uint32_t *)ia->array)[t * 3 + c];
      const float *A = p + ix[0] * pa->item_size, *B = p + ix[1] * pa->item_size, *C = p + ix[2] * pa->item_size;
      float u[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] }, w[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] };
      t3_vec3 nn = { u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0] };
      float area = sqrtf(nn.x * nn.x + nn.y * nn.y + nn.z * nn.z);
      if (area < 1e-6f) continue;
      nn.x /= area, nn.y /= area, nn.z /= area;
      if (roof ? nn.y < 0.25f || nn.y > 0.97f : fabsf(nn.y) > 0.35f) continue;
      float r1 = hash2(t * 7 + pass, 3), r2 = hash2(5, t * 3 + pass);
      if (r1 + r2 > 1) r1 = 1 - r1, r2 = 1 - r2;
      r1 = 0.15f + 0.5f * r1, r2 = 0.15f + 0.5f * r2;
      if (r1 + r2 > 0.85f) r1 *= 0.7f, r2 *= 0.7f;
      t3_vec3 at = { A[0] + u[0] * r1 + w[0] * r2, A[1] + u[1] * r1 + w[1] * r2, A[2] + u[2] * r1 + w[2] * r2 };
      bool close = false;
      for (int k = 0; k < *n && !close; k++) { float dx = out[k].at.x - at.x, dy = out[k].at.y - at.y, dz = out[k].at.z - at.z; close = dx * dx + dy * dy + dz * dz < 0.22f * 0.22f; }
      float sc = fminf(area, 0.6f) * (0.6f + 0.4f * hash2(t, pass));
      if (!close && sc > best) best = sc, bs.at = at, bs.out = nn;
    }
    if (best <= 0) return;
    out[(*n)++] = bs;
  }
}
/* a spot's place in the world (tiles; y in metres), and whether it faces the eye. false: there is none */
static bool spot_at(const gs_settle *s, bool roof, int k, float *x, float *y, float *z, float *ox, float *oy, float *oz) {
  int kd = kind_of(s), n = roof ? ON[s->tier][kd].nroof : ON[s->tier][kd].nwin;
  if (!n) return false;
  const spot *q = (roof ? ON[s->tier][kd].roof : ON[s->tier][kd].win) + k % n;
  float ry = home_turn(s), c = cosf(ry), sn = sinf(ry);
  *x = (float)s->tx + 0.5f + (q->at.x * c + q->at.z * sn) * HOME_S, *z = (float)s->tz + 0.5f + (-q->at.x * sn + q->at.z * c) * HOME_S;
  *y = gv_ground((float)s->tx + 0.5f, (float)s->tz + 0.5f) + q->at.y * SC.homey;
  *ox = q->out.x * c + q->out.z * sn, *oy = q->out.y, *oz = -q->out.x * sn + q->out.z * c;
  return (*ox + *oz) * 0.5f + *oy * 0.7f > 0.1f;
}
/* where a kind's flag stands (across, its mast's foot, toward the door's side), and its chimney's top */
static const float MAST[GS_TIERS + 1][KINDS][3] = { { { 0 } }, { { 0, 0.9f, 0 } }, { { 0, 1.86f, 0 }, { 0.15f, 1.70f, 0 }, { -0.07f, 1.72f, 0 } }, { { 0, 2.16f, -0.27f }, { -0.05f, 2.30f, -0.03f }, { 0.36f, 2.10f, 0.13f } }, { { -1.02f, 3.93f, 0.52f }, { -0.92f, 3.83f, 0.60f }, { 0.08f, 3.62f, -0.72f } }, { { 0, 5.38f, 0 }, { 0, 5.58f, -0.15f }, { -0.75f, 4.77f, 0.45f } } };
/* its door (across, and out to the front) */
static const float DOOR[GS_TIERS + 1][KINDS][2] = { { { 0 } }, { { 0.1f, 0.75f } }, { { 0.15f, 0.50f }, { 0.10f, 0.46f }, { -0.10f, 0.44f } }, { { -0.42f, 0.28f }, { -0.02f, 0.50f }, { 0.20f, 0.62f } }, { { 0.25f, 0.62f }, { 0.42f, 0.60f }, { -0.74f, 0.75f } }, { { 0, 2.0f }, { 0, 2.0f }, { 0, 2.0f } } };
static void door_at(const gs_settle *s, float out, float across, float *x, float *z) {
  const float *d = DOOR[s->tier][kind_of(s)];
  float ry = home_turn(s), c = cosf(ry), n = sinf(ry), a = d[0] + across, f = d[1] + out;
  *x = (float)s->tx + 0.5f + (a * c + f * n) * HOME_S, *z = (float)s->tz + 0.5f + (-a * n + f * c) * HOME_S;
}
static const float HEARTH[GS_TIERS + 1][KINDS][3] = { { { 0 } }, { { 0 } }, { { -0.50f, 1.95f, -0.22f }, { 0.62f, 1.98f, -0.16f }, { 0.25f, 2.02f, -0.10f } }, { { -0.62f, 2.55f, -0.42f }, { 0.70f, 2.66f, -0.06f }, { 0.40f, 2.50f, 0.10f } }, { { 0.95f, 3.45f, -0.30f }, { 1.08f, 3.40f, -0.05f }, { -0.90f, 2.90f, -0.35f } }, { { 0 } } };
static void home_mesh(t3_object *o, void *u) {
  (void)u;
  if (o->type != T3_MESH) return;
  const char *name = o->name ? o->name : "";
  int k = -1;
  for (int i = 0; i < HMATS; i++) {
    size_t l = strlen(HMAT[i]);
    if (!strncmp(name, HMAT[i], l) || (o->parent && o->parent->name && !strncmp(o->parent->name, HMAT[i], l))) k = i;
  }
  int t = HLOAD.tier, kd = HLOAD.kind, n = HM[t][kd].n;
  if (k < 0 || n >= H_PARTS) return;
  t3_mesh *m = (t3_mesh *)o;
  /* (a .glb's colours are bytes or shorts; the programs read floats) */
  t3_attribute *ca = m->geometry->attributes[T3_ATTR_COLOR];
  if (ca && (ca->type != T3_FLOAT32 || ca->item_size != 3)) {
    float *f = malloc(sizeof(float) * 3 * (size_t)ca->count);
    for (int i = 0; i < ca->count; i++)
      for (int c = 0; c < 3; c++) {
        int at = i * ca->item_size + c;
        f[i * 3 + c] = ca->type == T3_FLOAT32 ? ((const float *)ca->array)[at] : ca->type == T3_UINT16 ? (float)((const uint16_t *)ca->array)[at] / 65535.0f : (float)((const uint8_t *)ca->array)[at] / 255.0f;
      }
    t3_geometry_set_attribute(m->geometry, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, f, ca->count, 3));
    free(f);
  }
  t3_instanced_mesh *im = inst(HMAT[k], m->geometry, HMATERIAL[k], MAX_HOMES, k != 7);
  HM[t][kd].part[n] = im, HM[t][kd].trim[n] = k == 8, HM[t][kd].roof[n] = k >= 3 && k <= 5, HM[t][kd].n++;
  im->mesh.base.layers |= GV_DEPTH_FIRST;
  if (k >= 3 && k <= 5) spots_of(m->geometry, ON[t][kd].roof, &ON[t][kd].nroof, true);
  if (k >= 3 && k <= 5) { /* its roofs' edges */
    const t3_attribute *pa = m->geometry->attributes[T3_ATTR_POSITION];
    if (pa->type == T3_FLOAT32)
      for (int axis = 0; axis < 2; axis++)
        for (int i = 0; i < pa->count; i++) {
          const float *p = (const float *)pa->array + i * pa->item_size;
          float far = p[axis * 2];
          if (p[1] > 0.5f && far > ON[t][kd].ext[axis] + 0.02f) ON[t][kd].ext[axis] = far, ON[t][kd].eave[axis] = p[1];
          else if (p[1] > 0.5f && far > ON[t][kd].ext[axis] - 0.02f) ON[t][kd].eave[axis] = fmaxf(ON[t][kd].eave[axis], p[1]);
        }
  }
  if (k == 7) spots_of(m->geometry, ON[t][kd].win, &ON[t][kd].nwin, false);
}
/* A home is a mesh a material, and each was a draw of its own into the sun's shadow map, where the material is nothing:
 * the first of a home's parts that cast one casts for them all, with their triangles in one geometry (the same
 * triangles under the same instances: the same shadow), and the others cast none. A dozen draws there for every
 * hundred before */
static void home_shadow(int t, int kd) {
  int nv = 0, ni = 0, first = -1;
  for (int q = 0; q < HM[t][kd].n; q++) {
    const t3_mesh *m = &HM[t][kd].part[q]->mesh;
    if (!m->base.cast_shadow) continue;
    const t3_geometry *g = m->geometry;
    if (!g->attributes[T3_ATTR_POSITION] || !g->attributes[T3_ATTR_NORMAL] || g->attributes[T3_ATTR_POSITION]->type != T3_FLOAT32 || g->attributes[T3_ATTR_NORMAL]->type != T3_FLOAT32 ||
        g->attributes[T3_ATTR_POSITION]->item_size != 3 || g->attributes[T3_ATTR_NORMAL]->item_size != 3 || (g->index && g->index->type == T3_FLOAT32)) return; /* (not as expected: each casts its own, as before) */
    if (first < 0) first = q;
    nv += g->attributes[T3_ATTR_POSITION]->count, ni += g->index ? g->index->count : g->attributes[T3_ATTR_POSITION]->count;
  }
  if (first < 0 || !nv) return;
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nor = malloc(sizeof(float) * 3 * (size_t)nv);
  uint32_t *idx = malloc(sizeof(uint32_t) * (size_t)ni);
  int v = 0, k = 0, casting = 0;
  for (int q = 0; q < HM[t][kd].n; q++) {
    t3_mesh *m = &HM[t][kd].part[q]->mesh;
    if (!m->base.cast_shadow) continue;
    const t3_geometry *g = m->geometry;
    int n = g->attributes[T3_ATTR_POSITION]->count;
    memcpy(pos + v * 3, g->attributes[T3_ATTR_POSITION]->array, sizeof(float) * 3 * (size_t)n);
    memcpy(nor + v * 3, g->attributes[T3_ATTR_NORMAL]->array, sizeof(float) * 3 * (size_t)n);
    if (g->index)
      for (int i = 0; i < g->index->count; i++) idx[k++] = (uint32_t)v + (g->index->type == T3_UINT16 ? ((const uint16_t *)g->index->array)[i] : ((const uint32_t *)g->index->array)[i]);
    else
      for (int i = 0; i < n; i++) idx[k++] = (uint32_t)(v + i);
    v += n, casting++;
    if (q != first) m->base.cast_shadow = false;
  }
  if (casting > 1) {
    t3_geometry *all = t3_geometry_new();
    t3_geometry_set_attribute(all, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, pos, nv, 3));
    t3_geometry_set_attribute(all, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nor, nv, 3));
    t3_geometry_set_index(all, t3_attribute_new(T3_UINT32, idx, ni, 1));
    t3_geometry_compute_bounding_sphere(all);
    all->version += 3000 + (uint32_t)(t * KINDS + kd); /* (on GL an instanced mesh tells its geometries apart by their versions) */
    t3_mesh_set_shadow_geometry(&HM[t][kd].part[first]->mesh, all);
    t3_release(all);
  }
  free(pos), free(nor), free(idx);
}
static t3_instanced_mesh *TOWER[2];
static void home_models(void) {
  home_materials();
  for (int q = 0; q < 2; q++) { /* a citadel's tower, for when it falls */
    t3_geometry *geo = q ? t3_cone_geometry_new(0.54f, 1.15f, 20, 1, false) : t3_cylinder_geometry_new(0.45f, 0.47f, 2.2f, 20, 4, false);
    t3_geometry_translate(geo, 0, q ? 2.2f + 0.575f : 1.1f, 0);
    int nv = geo->attributes[T3_ATTR_POSITION]->count;
    float *white = malloc(sizeof(float) * 3 * (size_t)nv), *uv = t3_attribute_f32(geo->attributes[T3_ATTR_UV]);
    for (int i = 0; i < nv * 3; i++) white[i] = 0.9f;
    for (int i = 0; i < nv; i++) uv[i * 2] *= 3, uv[i * 2 + 1] *= q ? 1.5f : 2.2f;
    t3_geometry_set_attribute(geo, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, white, nv, 3));
    free(white);
    TOWER[q] = inst(q ? "TowerCaps" : "Towers", geo, HMATERIAL[q ? 5 : 2], 64, true);
    t3_release(geo);
  }
  for (int t = 1; t <= GS_TIERS; t++) {
    for (int k = 0; k < (t == 1 ? 1 : KINDS); k++) {
      static const char *const SUFFIX[KINDS] = { "", "b", "c" };
      char path[48];
      snprintf(path, sizeof path, "models/home%d%s.glb", t, SUFFIX[k]);
      const cw_gltf *g = cw_res_gltf(cw_res_load(path, CW_RES_GLTF));
      if (!g) continue;
      HLOAD.tier = t, HLOAD.kind = k;
      t3_object_traverse(g->gltf->scene, home_mesh, NULL);
      home_shadow(t, k);
    }
  }
}


static int BANNERS; /* the bands' banners this frame */
static void add_puff(float x, float y, float z, float vx, float vy, float vz, float life, float size, t3_color c, bool add);
static void add_ring(float x, float y, float z, float r, float life, t3_color c);
/* ── people ──────────────────────────────────────────────────────────── */
enum { CARRY_NONE, CARRY_SPEAR, CARRY_HOE, CARRY_SHEAF, CARRY_PACK, CARRY_BUCKET, CARRY_FORK };
typedef struct { float x, z, yaw, step; /* how far through a stride (radians); < 0 standing */ int faction, carry, work; /* work: 1 hoeing, 2 fighting */ float s; uint32_t id; bool home; /* one of a home's, not a walker */ bool posed; float pose; /* held still for a look: its clock */ float scare; /* 0..1: hands thrown up */ bool pipe, mourn, hold, point, hammer, join, hug; /* join: arms out to either side; hug: round another */ /* at what it looks at */ float lift; /* carried, this high */ float down; /* 0..1: fallen, and lying where it fell */ bool kneel, rank; /* in the ranks: its place is its own */ bool gilt; /* a champion, in gold */ } figure;
#define STARTS 6
static struct { float x, z, t; } START[STARTS]; /* where the land has just moved, and how long ago: those near throw up their hands */
static const gs_world *WG; /* the world being drawn */
static int START_I;
static float startled(float x, float z) {
  float a = 0;
  for (int i = 0; i < STARTS; i++) {
    float age = V.time - START[i].t, dx = x - START[i].x, dz = z - START[i].z;
    if (START[i].t <= 0 || age > 1.1f || dx * dx + dz * dz > 3.4f * 3.4f) continue;
    a = fmaxf(a, sinf(age / 1.1f * PI));
  }
  return a;
}
void gv_startle(float x, float z) { START[START_I].x = x, START[START_I].z = z, START[START_I].t = V.time, START_I = (START_I + 1) % STARTS; }
/* a stride's phase (radians) for each metre walked, for one this tall: so a foot stays where it was set down */
#define PACE(s_) (5.4f / (PERSON * (s_)))
#define HEROES 4
static bool OLD_POSE;
static struct { t3_instanced_mesh *im; t3_geometry *geo[3]; } FOLK[14]; /* a person's parts: fine, coarse, and for the wide view, where a person is ten pixels tall */
static t3_geometry *CROWD_HEAD; /* (and a head between the two) */
static int P_BELL, P_DOORWAY, P_STICK, P_DOG, P_SHEEP, P_HEN;
static int P_SASH, P_LADDER, P_PATCH;
static int P_HERO, P_N, P_SPEAR, P_HOE, P_SHEAF, P_PACK, P_BUCKET, P_FORK, P_SMOCK, P_BLUE, P_GOWN, P_HAIR[5];
/* nobody stands in anybody: each gives way a little to those already placed this frame (in the same order every frame,
 * so it is a smooth giving way) */
#define SPOT_MAX 1600
static struct { float x, z; int16_t next; } SPOT[SPOT_MAX];
static int16_t SPOT_AT[32][32];
static int SPOT_N;
static void elbow_room(float *x, float *z) {
  const float R = 0.58f;
  float px = 0, pz = 0;
  int cx = (int)*x, cz = (int)*z;
  for (int b = cz - 1; b <= cz + 1; b++)
    for (int a = cx - 1; a <= cx + 1; a++)
      for (int k = SPOT_AT[b & 31][a & 31]; k >= 0; k = SPOT[k].next) {
        float dx = *x - SPOT[k].x, dz = *z - SPOT[k].z, d2 = dx * dx + dz * dz;
        if (d2 > R * R) continue;
        float d = sqrtf(d2) + 1e-4f;
        px += dx / d * (R - d), pz += dz / d * (R - d);
      }
  float l = sqrtf(px * px + pz * pz);
  if (l > 0.65f) px *= 0.65f / l, pz *= 0.65f / l;
  *x += px, *z += pz;
  if (SPOT_N >= SPOT_MAX) return;
  SPOT[SPOT_N].x = *x, SPOT[SPOT_N].z = *z, SPOT[SPOT_N].next = SPOT_AT[(int)*z & 31][(int)*x & 31];
  SPOT_AT[(int)*z & 31][(int)*x & 31] = (int16_t)SPOT_N++;
}
/* nobody walks along a bank's face: those on it go to its foot or its lip, the sooner the nearer to one they are (so a
 * way that crosses one is over it in a few steps) */
static void off_the_bank(float *x, float *z) {
  float gx, gz, b = field(*x, *z, &gx, &gz), l2 = gx * gx + gz * gz, t = b - floorf(b), lo = FOOT - 0.05f, hi = LIP + 0.05f, mid = (lo + hi) * 0.5f;
  if (b < 0.2f || l2 < 0.2f || t < lo || t > hi || V.heaving || over(V.RO, *x, *z) > 0 || over(V.RC, *x, *z) > 0) return;
  float w = fminf(1, fabsf(t - mid) / (mid - lo) * 2.2f), k = ((t < mid ? lo : hi) - t) * w / l2;
  *x += gx * k, *z += gz * k;
}
/* from hanging straight down to pointing that way */
static t3_quat hang(float x, float y, float z) {
  float l = sqrtf(x * x + y * y + z * z) + 1e-6f;
  x /= l, y /= l, z /= l;
  float n = sqrtf(z * z + x * x + (1 - y) * (1 - y));
  return n > 1e-3f ? (t3_quat){ -z / n, 0, x / n, (1 - y) / n } : (t3_quat){ 1, 0, 0, 0 };
}
/* one person, drawn: legs that stride, arms that swing (or work, or fight, or hold what is carried) */
static void person(const figure *f0) {
  if (P_N >= MAX_PEOPLE) return;
  figure moved_ = *f0;
  const figure *f = &moved_;
  { /* (nobody out of the picture is drawn, but for those whose shadows might fall into it) */
    float sx, sy, gap = 130 + 45 / Z;
    if (gv_project(f->x, gv_ground(f->x, f->z) + 0.4f, f->z, &sx, &sy) && !f->gilt && (sx < -gap || sx > 1920 + gap || sy < -gap || sy > 1080 + gap)) return;
  }
  if (f->work != 2 && !f->posed && f->down <= 0 && !f->rank) elbow_room(&moved_.x, &moved_.z);
  if (f->work != 2 && f->lift >= 0) off_the_bank(&moved_.x, &moved_.z);
  int n = P_N++;
  CARRIED[n] = f->lift != 0 || f->down > 0;
  uint32_t id = f->id;
  bool moving = f->step >= 0, fight = f->work == 2, hoe = f->work == 1;
  float y = gv_ground(f->x, f->z), s = f->s * PERSON * (0.95f + 0.1f * (float)(id % 7) / 7.0f);
  float t = f->posed ? f->pose : V.time * (fight ? 11.0f : hoe ? 4.2f : 2.0f) + (float)(id % 97) * 0.7f;
  float ha = hash2((int)id, 11), hb = hash2((int)id, 23), hc = hash2((int)id, 37);
  /* a man's hair is short, with a beard or not (no boy's); a woman's long or up, and at home she wears a gown */
  bool woman = ha > 0.333f, boy = f->s < 0.8f;
  int hair = woman ? (ha > 0.667f ? 2 : 1) : boy || hash2((int)id, 59) < 0.45f ? 0 : 4;
  int hk = f->gilt ? 1 : f->carry == CARRY_HOE || f->carry == CARRY_SHEAF ? (hb < 0.55f ? 3 : hair) : hb < 0.15f ? 3 : hair;
  bool gown = woman && hk != 3 && f->home && !fight && !hoe && f->carry != CARRY_FORK;
  float swing = moving ? sinf(f->step) * (gown ? 0.42f : 0.70f) : 0, dip = moving ? 0.010f + 0.026f * fabsf(sinf(f->step)) : fight ? 0.055f + 0.030f * sinf(t) : f->kneel ? 0.185f : gown ? 0 : 0.004f; /* how far the knees let it down (a share of its height) */
  float wild = fight ? 0 : f->scare > 0 ? f->scare : f->posed ? (f->work == 3 ? 1 : 0) : startled(f->x, f->z);
  if (wild > 0) dip += (0.5f - 0.5f * cosf(V.time * 15.0f + (float)id)) * 0.085f * wild, hoe = hoe && wild < 0.3f; /* (it bounds on its knees: nobody's feet leave the ground) */
  float dig = hoe ? 0.5f + 0.5f * sinf(t) : 0;
  float lean = f->down > 0 ? 0 : f->kneel ? 0.34f : f->mourn ? 0.30f : moving ? 0.12f : fight ? 0.18f + 0.18f * sinf(t) : hoe ? 0.18f + 0.40f * dig : 0, turn = f->yaw + (fight ? sinf(t * 0.5f) * 0.3f : 0);
  t3_quat up = t3_quat_from_euler((t3_euler){ 0, turn, 0, 0 }), q = t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ lean, 0, 0, 0 }));
  float ct = cosf(turn), st = sinf(turn);
  put(V.blob, n, f->x, gv_ground(f->x, f->z) + 0.03f, f->z, 0.85f * s, 1, 0.85f * s, 0, rgb(0, 0, 0));
  float shade = 0.80f + 0.36f * (float)(id % 11) / 11.0f;
  /* no two quite alike: how broad and how tall, the skin, the hair or the hat, the dye of the clothes */
  float wide = s * (0.96f + 0.12f * ha), tall = s * (0.97f + 0.15f * hb);
  /* The hip is where a body bends: it stands a leg's length up, the legs hang from it, and all above it leans about it.
   * bx, by, bz is where a leaned part's own origin (the figure's feet) then comes to be; at() a point of the leaned
   * body (across, up, forward) in the world. (OLD_POSE: bent at the feet, as it once was: the joints check's control) */
  /* where its feet are, fore and aft of the hips: each set down ahead and left behind as the body goes over it, then
   * brought through the air; a fighter's or a digger's one before the other */
  float fz[2], toe[2], heel[2], off_[2], hipx = GM_HIP_X * wide;
  y = 1e9f;
  for (int l = 0, near = 0; l < 2; l++) {
    float up_ = 0;
    if (moving) {
      float A = (gown ? 0.10f : 0.235f) * s, u = (f->step - 1.5708f) * 0.1591549f + (l ? 0.5f : 0);
      u -= floorf(u);
      if (u < 0.5f) fz[l] = A * (1 - 4 * u);
      else { float v = (u - 0.5f) * 2; fz[l] = A * (2 * v * v * (3 - 2 * v) - 1), up_ = 0.085f * s * sinf(v * PI); }
    } else fz[l] = (l ? -1.0f : 1.0f) * (fight ? 0.115f : f->kneel ? 0.15f : hoe ? 0.075f : 0.014f * (ha - 0.5f)) * s;
    if (near) fz[l] *= 0.15f;
    float side = l ? hipx : -hipx;
    float tz = fz[l] + GM_TOE * s, hz = fz[l] + GM_HEEL * s; /* (the ground under its toe, and its heel) */
    toe[l] = gv_ground(f->x + ct * side + st * tz, f->z - st * side + ct * tz) + f->lift, heel[l] = gv_ground(f->x + ct * side + st * hz, f->z - st * side + ct * hz) + f->lift;
    y = fminf(y, fmaxf(toe[l], heel[l])), toe[l] += up_, heel[l] += up_;
    off_[l] = up_ + f->lift;
    if (l == 1 && !near && fabsf(fmaxf(toe[0], heel[0]) - fmaxf(toe[1], heel[1])) > 0.17f * s) near = 1, l = -1, y = 1e9f; /* (over a bank's edge it takes shorter steps) */
  }
  if (f->down > 0) { /* over backward, onto the ground as it lies */
    float len = 0.8f * tall, rise = gv_ground(f->x - st * len, f->z - ct * len) - gv_ground(f->x, f->z), k = f->down * f->down * (3 - 2 * f->down);
    lean = -(1.5708f - fminf(0.9f, fmaxf(-0.9f, atan2f(rise, len)))) * k;
    y = gv_ground(f->x, f->z) + 0.075f * s * k;
    q = t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ lean, 0, 0, 0 }));
  }
  float cl = cosf(lean), sl = sinf(lean), hy = f->down > 0 ? y + GM_HIP * tall * cl : fmaxf(y + (GM_KNEE + GM_SOLE - dip) * tall, fmaxf(fmaxf(toe[0], heel[0]) - off_[0], fmaxf(toe[1], heel[1]) - off_[1]) + f->lift + 0.27f * tall); /* (one foot well up a step: it stands on that one) */
  float pivot = OLD_POSE ? 0 : GM_HIP * tall, bx = f->x - st * sl * pivot, by = OLD_POSE ? y : hy - cl * pivot, bz = f->z - ct * sl * pivot;
#define AT(ox, oy, oz) (t3_vec3){ bx + (ox) * ct + ((oy) * sl + (oz) * cl) * st, by + (oy) * cl - (oz) * sl, bz - (ox) * st + ((oy) * sl + (oz) * cl) * ct }
  static const t3_color DYE[GS_FACTIONS] = { { 0.012f, 0.085f, 0.42f }, { 0.40f, 0.016f, 0.010f } }; /* woad and madder: the flags' colours, in wool */
  t3_color fc = DYE[f->faction];
  float pale = hc > 0.72f ? 0.05f : hc > 0.5f ? 0.02f : 0; /* some cloth has seen more sun */
  fc = rgb((fc.r + (0.75f - fc.r) * pale) * shade, (fc.g + (0.75f - fc.g) * pale) * shade, (fc.b + (0.85f - fc.b) * pale) * shade);
  static const t3_color SKIN[5] = { { 0.56f, 0.32f, 0.20f }, { 0.42f, 0.23f, 0.135f }, { 0.22f, 0.12f, 0.070f }, { 0.50f, 0.28f, 0.17f }, { 0.60f, 0.37f, 0.25f } };
  static const t3_color HAIR[6] = { { 0.16f, 0.085f, 0.045f }, { 0.035f, 0.028f, 0.026f }, { 0.62f, 0.40f, 0.12f }, { 0.42f, 0.13f, 0.04f }, { 0.28f, 0.16f, 0.08f }, { 0.50f, 0.50f, 0.50f } };
  static const t3_color TROUSERS[4] = { { 1, 1, 1 }, { 0.45f, 0.50f, 0.65f }, { 1.2f, 1.25f, 1.3f }, { 0.55f, 0.45f, 0.40f } };
  t3_color skin = SKIN[(id >> 3) % 5];
  /* at home a good half wear undyed cloth, cream, linen, olive or grey, with a sash of the people's colour; whoever marches wears it all */
  static const t3_color CLOTH[5] = { { 0.20f, 0.30f, 0.11f }, { 0.70f, 0.50f, 0.05f }, { 0.28f, 0.33f, 0.40f }, { 0.34f, 0.20f, 0.36f }, { 0.80f, 0.83f, 0.84f } }; /* (none of it near a skin's colour) */
  t3_color cloth = fc;
  if (f->gilt) cloth = fc = f->faction ? rgb(0.85f, 0.10f, 0.03f) : rgb(1.0f, 0.50f, 0.05f);
  if (f->home && hash2((int)id, 53) < 0.58f) {
    t3_color k = CLOTH[(id >> 4) % 5];
    cloth = rgb(k.r * shade, k.g * shade, k.b * shade);
    if (gown) put_q(V.gown, P_GOWN++, bx, by, bz, q, wide * 0.95f, tall, wide * 0.95f, cloth);
    else put_q(V.smock, P_SMOCK, bx, by, bz, q, wide, tall, wide, cloth), P_SMOCK++;
    put_q(V.sash, P_SASH++, bx, by, bz, q, wide, tall, wide, DYE[f->faction]);
  } else if (gown) put_q(V.gown, P_GOWN++, bx, by, bz, q, wide * 0.95f, tall, wide * 0.95f, fc);
  else put_q(V.body, P_BLUE++, bx, by, bz, q, wide, tall, wide, fc);
  /* (a child's head is bigger for it) */
  float big = f->s < 0.8f ? 1.24f : 1, dh = -(big - 1) * GM_CHIN * tall, hx_ = bx + st * sl * dh, hy2 = by + cl * dh, hz_ = bz + ct * sl * dh;
  put_q(V.head, n, hx_, hy2, hz_, q, s * big, tall * big, s * big, skin);
  if (f->gilt && P_HERO < HEROES) {
    put_q(V.armour, P_HERO, bx, by, bz, q, wide, tall, wide, rgb(1, 1, 1));
    put_q(V.cape, P_HERO, bx, by, bz, q, wide, tall, wide * (1 + 0.5f * (moving ? 0.6f + 0.4f * sinf(V.time * 5) : 0.15f * sinf(V.time * 1.7f))), fc);
  } else put_q(V.hair[hk], P_HAIR[hk]++, hx_, hy2, hz_, q, s * big, tall * big, s * big, hk == 3 ? rgb(1, 1, 1) : HAIR[(id >> 2) % 6]);
  t3_vec3 hand[2];
  if (f->pipe && near_view(f->x, f->z, 16) && hash2((int)id, (int)(V.time * 60.0f) ) < 0.016f) { /* a pipe's small smoke */
    t3_vec3 at = AT(0.05f * s, 0.85f * tall, 0.13f * s);
    add_puff(at.x, at.y, at.z, 0.05f, 0.22f, 0.02f, 1.9f, 0.11f, rgb(0.80f, 0.80f, 0.82f), false);
  }
  /* what is held in both hands: how far up the arms reach to it (as a raise), the pitch of its handle, a thrust */
  bool strike = fight && (f->carry == CARRY_SPEAR || f->carry == CARRY_FORK), pole = hoe || strike || (f->carry == CARRY_FORK && !moving), two = (pole || f->carry == CARRY_SHEAF) && wild <= 0;
  pole = pole && two;
  const float ARM = GM_ELBOW + GM_PALM, GRIP = strike ? 0.185f : 0.205f;
  float reach = hoe ? -2.15f + 1.45f * dig : strike ? -1.05f : f->carry == CARRY_SHEAF ? -1.25f : -0.75f, pitch = hoe ? -0.35f + 2.45f * dig : strike ? 1.30f : 0.75f, thrust = strike ? 0.055f * sinf(t) : 0;
  for (int l = 0; l < 2; l++) {
    float hip = l ? hipx : -hipx;
    float raise = l ? -swing : swing;
    if (f->gilt && !l && !fight) raise = -2.5f + 0.12f * sinf(V.time * 1.3f); /* (its sword held high) */
    else if (f->gilt && !l) raise = -1.6f + 1.1f * sinf(t * 0.5f);
    else if (fight) raise = l ? -0.9f : -1.5f + 0.7f * sinf(t);
    else if (hoe) raise = -2.1f + 1.4f * dig;
    else if (f->carry == CARRY_SHEAF) raise = -1.25f;
    else if ((f->carry == CARRY_SPEAR || f->carry == CARRY_FORK) && !l) raise = -0.75f;
    else if (f->carry == CARRY_HOE && !l) raise = -1.9f;
    if (f->point && l) raise = -1.5f;
    if (f->hold) raise = -1.2f;
    if (wild > 0) raise += (-2.7f + 0.3f * sinf(V.time * 16.0f + (float)(l * 2)) - raise) * wild;
    t3_vec3 sh = AT((l ? GM_SHOULDER_X : -GM_SHOULDER_X) * wide, GM_SHOULDER * tall, 0);
    /* where the hand is, across, up and forward of the shoulder (in arm's units: a person's own size): down the arm's own
     * way, a little short of its whole length, or at what it holds (pole: both on a handle pitched so, either side of its
     * middle). in: toward the body's middle */
    float roll = l ? 0.16f : -0.16f, in = l ? -1.0f : 1.0f, fore = fmaxf(0, sinf(-raise)), len = ARM * (moving ? 0.968f - 0.055f * fore : 0.985f - 0.02f * fore);
    if (wild > 0.3f) len = ARM * 0.95f;
    float hx = sinf(roll) * len, hy_ = -cosf(roll) * cosf(raise) * len, hz = -cosf(roll) * sinf(raise) * len;
    if (!two && wild < 0.3f && !l && !f->gilt) {
      if (f->carry == CARRY_SPEAR || (f->carry == CARRY_FORK && moving)) hx = -0.025f, hy_ = -0.145f + 0.010f * sinf(2 * f->step) * moving, hz = 0.165f; /* (its butt by the foot, its shaft before the shoulder) */
      else if (f->carry == CARRY_HOE) hx = 0.010f, hy_ = -0.075f, hz = 0.170f; /* (over the shoulder) */
      else if (f->carry == CARRY_BUCKET) hx = -0.050f, hy_ = -0.285f, hz = 0.030f * sinf(f->step) * moving; /* (it hangs) */
    }
    if (two) {
      hx = in * GM_SHOULDER_X * wide / s;
      if (pole) {
        float along = (l ? 0.085f : -0.085f);
        hy_ = -cosf(reach) * GRIP + cosf(pitch) * along, hz = -sinf(reach) * GRIP + sinf(pitch) * along + thrust;
        if (strike) hx += 0.05f * -1.0f; /* (by the right hip) */
      } else hx -= in * 0.085f, hy_ = -0.105f, hz = 0.205f;
    }
    if (f->hold) hx = in * 0.075f, hy_ = f->mourn ? -0.125f : -0.105f, hz = f->mourn ? 0.135f : 0.185f;
    else if (f->mourn && !two && !f->hug) hx = in * (f->kneel ? 0.045f : 0.100f), hy_ = f->kneel ? -0.205f : -0.215f, hz = f->kneel ? (l ? 0.125f : 0.165f) : 0.105f;
    if (f->hammer && l) { float k_ = fabsf(sinf(V.time * 4.6f + (float)(id % 13))); hx = 0.02f, hy_ = 0.06f + 0.20f * k_, hz = 0.24f - 0.10f * k_; }
    if (f->hammer && !l) hx = 0.04f, hy_ = 0.06f, hz = 0.22f;
    if (f->join) hx = -in * (f->s < 0.8f ? 0.225f : 0.200f), hy_ = f->s < 0.8f ? 0.115f : -0.100f, hz = f->s < 0.8f ? 0.120f : 0.150f; /* (halfway to the next) */
    if (f->down > 0) hx = (l ? 0.16f : -0.12f) * f->down, hy_ = -0.23f, hz = 0; /* (flung out) */
    if (f->hug) hx = l ? -0.030f : 0.030f, hy_ = l ? -0.035f : -0.085f, hz = 0.235f;
    /* the elbow: where the arm's two parts meet, to the back, outward and under (over the head, to the front) */
    float far = sqrtf(hx * hx + hy_ * hy_ + hz * hz) + 1e-5f, most_ = (GM_ELBOW + GM_PALM) * 0.998f, str_ = 1;
    if (far > most_) { str_ = fminf(1.05f, far / most_); float k = most_ * str_ / far; hx *= k, hy_ *= k, hz *= k, far = most_ * str_; }
    float ux = hx / far, uy = hy_ / far, uz = hz / far, px_ = -in * (f->join || wild > 0.3f ? 0.35f : 0.30f), py_ = -0.55f, pz_ = uy > 0.2f ? 0.5f * uy - 0.3f : -0.75f, dot_ = px_ * ux + py_ * uy + pz_ * uz;
    px_ -= ux * dot_, py_ -= uy * dot_, pz_ -= uz * dot_;
    float pl = sqrtf(px_ * px_ + py_ * py_ + pz_ * pz_) + 1e-5f, d_ = far / str_, ca = (GM_ELBOW * GM_ELBOW + d_ * d_ - GM_PALM * GM_PALM) / (2 * GM_ELBOW * d_);
    ca = ca > 1 ? 1 : ca < -1 ? -1 : ca;
    float a_ = GM_ELBOW * ca * str_, b_ = GM_ELBOW * sqrtf(1 - ca * ca) / pl, ex = ux * a_ + px_ * b_, ey = uy * a_ + py_ * b_, ez = uz * a_ + pz_ * b_;
    t3_quat turned = f->down > 0 ? q : up;
    put_q(V.sleeve, n * 2 + l, sh.x, sh.y, sh.z, t3_quat_multiply(turned, hang(ex, ey, ez)), s, s * str_, s, cloth);
    t3_vec3 el = { sh.x + (ex * ct + ez * st) * s, sh.y + ey * s, sh.z + (ez * ct - ex * st) * s };
    hand[l] = (t3_vec3){ sh.x + (hx * ct + hz * st) * s, sh.y + hy_ * s, sh.z + (hz * ct - hx * st) * s };
    if (f->down > 0) { /* (leaned back with the rest of it) */
      el = (t3_vec3){ sh.x + (ex * ct + (ey * sl + ez * cl) * st) * s, sh.y + (ey * cl - ez * sl) * s, sh.z + ((ey * sl + ez * cl) * ct - ex * st) * s };
      hand[l] = (t3_vec3){ sh.x + (hx * ct + (hy_ * sl + hz * cl) * st) * s, sh.y + (hy_ * cl - hz * sl) * s, sh.z + ((hy_ * sl + hz * cl) * ct - hx * st) * s };
    }
    put_q(V.arms, n * 2 + l, el.x, el.y, el.z, t3_quat_multiply(turned, hang(hx - ex, hy_ - ey, hz - ez)), s, s * str_, s, skin);
    /* the knee: wherever it must be for the sole to be where it was set down, the boot's lowest edge on the ground */
    float L1 = GM_KNEE * tall, L2 = GM_SOLE * tall, th = 0, ph = 0, kz = 0, ky = 0;
    for (int q = 0; q < (f->gilt ? 14 : fabsf(toe[l] - heel[l]) > 0.02f * s ? 6 : 3); q++) {
      float tip = sinf(ph), dz = fz[l], dy = fmaxf(heel[l] - GM_HEEL * s * tip, toe[l] - GM_TOE * s * tip) - hy, d = sqrtf(dz * dz + dy * dy), most = (L1 + L2) * 0.999f;
      if (d > most) dz *= most / d, dy *= most / d, d = most;
      float b = (L1 * L1 + d * d - L2 * L2) / (2 * L1 * d + 1e-6f);
      th = atan2f(dz, -dy) + acosf(b > 1 ? 1 : b < -1 ? -1 : b);
      kz = sinf(th) * L1, ky = -cosf(th) * L1, ph = atan2f(dz - kz, ky - dy);
      if (q < (f->gilt ? 12 : 4) && fabsf(toe[l] - heel[l]) > 0.02f * s) { /* (on a bank: the ground where the boot truly comes to be) */
        float cz = cosf(ph) * s, side = l ? hipx : -hipx, tz = dz + GM_TOE * cz, hz_2 = dz + GM_HEEL * cz;
#define UNDER(z_) gv_ground(f->x + ct * side + st * (z_), f->z - st * side + ct * (z_))
        toe[l] = fmaxf(q ? toe[l] : -99, UNDER(tz) + off_[l]), heel[l] = fmaxf(q ? heel[l] : -99, UNDER(hz_2) + off_[l]);
#undef UNDER
      }
    }
    if (f->down > 0) { /* (its legs go with it, one knee a little bent) */
      t3_vec3 hp = AT(hip, GM_HIP * tall, 0);
      t3_color hs = TROUSERS[(id >> 5) % 4];
      float bend = (l ? 0.35f : 0.06f) * f->down, a1 = lean - bend, a2 = lean + bend * 0.6f;
      t3_vec3 kn = { hp.x - st * sinf(a1) * GM_KNEE * tall, hp.y - cosf(a1) * GM_KNEE * tall, hp.z - ct * sinf(a1) * GM_KNEE * tall };
      put_q(V.legs, n * 2 + l, hp.x, hp.y, hp.z, t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ a1, 0, 0, 0 })), s, tall, s, hs);
      put_q(V.shins, n * 2 + l, kn.x, kn.y, kn.z, t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ a2, 0, 0, 0 })), s, tall, s, hs);
      continue;
    }
    t3_color hose = TROUSERS[(id >> 5) % 4];
    float px = f->x + ct * hip, pz = f->z - st * hip;
    float lw = gown ? 0.70f * s : s; /* (under a skirt) */
    put_q(V.legs, n * 2 + l, px, hy, pz, t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ -th, 0, 0, 0 })), lw, tall, lw, hose);
    put_q(V.shins, n * 2 + l, px + st * kz, hy + ky, pz + ct * kz, t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ -ph, 0, 0, 0 })), s, tall, s, hose);
  }
  /* what is carried is in the hand that carries it: (grip: how far up the thing it is held) */
#define HELD(im, k, hx, hy_, hz, grip, pitch) put_q(im, k, (hx) - st * sinf(pitch) * (grip) * s, (hy_) - cosf(pitch) * (grip) * s, (hz) - ct * sinf(pitch) * (grip) * s, t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ (pitch), 0, 0, 0 })), s, s, s, rgb(1, 1, 1))
  t3_vec3 both = { (hand[0].x + hand[1].x) * 0.5f, (hand[0].y + hand[1].y) * 0.5f, (hand[0].z + hand[1].z) * 0.5f };
  if (f->gilt && P_HERO < HEROES) {
    float pb = fight ? 0.95f + 0.75f * sinf(t * 0.5f) : 0.30f;
    t3_quat bq_ = t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ pb, 0, 0, 0 }));
    put_q(V.blade, P_HERO++, hand[0].x, hand[0].y, hand[0].z, bq_, s, s, s, rgb(1, 1, 1));
    for (int k = 0; k < 2; k++)
      if (frand() < 0.3f) { float r = (0.15f + 0.6f * frand()) * s; fx_flame(hand[0].x + st * sinf(pb) * r, hand[0].y + cosf(pb) * r - 0.1f, hand[0].z + ct * sinf(pb) * r, 0.22f + 0.16f * frand(), 0.35f); }
  }
  switch (f->gilt ? CARRY_NONE : f->carry) {
  case CARRY_SPEAR:
    if (pole) HELD(V.spear, P_SPEAR, both.x, both.y, both.z, 0.45f, pitch);
    else HELD(V.spear, P_SPEAR, hand[0].x, hand[0].y, hand[0].z, 0.52f, 0.06f);
    P_SPEAR++;
    break;
  case CARRY_HOE:
    if (pole) HELD(V.hoe, P_HOE, both.x, both.y, both.z, -0.12f, pitch);
    else HELD(V.hoe, P_HOE, hand[0].x, hand[0].y, hand[0].z, 0.0f, -0.95f); /* over the shoulder */
    P_HOE++;
    break;
  case CARRY_SHEAF: HELD(V.sheaf, P_SHEAF, both.x, both.y, both.z, 0.10f, 0.15f), P_SHEAF++; break;
  case CARRY_FORK:
    if (pole) HELD(V.fork, P_FORK, both.x, both.y, both.z, 0.0f, pitch);
    else HELD(V.fork, P_FORK, hand[0].x, hand[0].y, hand[0].z, 0.0f, 0.25f);
    P_FORK++;
    break;
  case CARRY_BUCKET: HELD(V.bucket, P_BUCKET, hand[0].x, hand[0].y, hand[0].z, 0.17f, 0), P_BUCKET++; break;
  case CARRY_PACK: put_q(V.pack, P_PACK++, bx, by, bz, q, s, tall, s, rgb(1, 1, 1)); break;
  default: break;
  }
  if (f->hammer) HELD(V.stick, P_STICK++, hand[1].x, hand[1].y, hand[1].z, 0.02f, 0.9f), put_q(V.stick, P_STICK++, hand[1].x + st * 0.075f * s, hand[1].y + 0.05f * s, hand[1].z + ct * 0.075f * s, t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ 0, 0, 1.57f, 0 })), s * 2.6f, s * 0.55f, s * 2.6f, rgb(0.5f, 0.5f, 0.55f));
  if (f->pipe) { t3_vec3 at = (t3_vec3){ bx + 0.05f * s * ct + (0.838f * tall * sl + 0.122f * s * cl) * st, by + 0.838f * tall * cl - 0.122f * s * sl, bz - 0.05f * s * st + (0.838f * tall * sl + 0.122f * s * cl) * ct }; put_q(V.stick, P_STICK++, at.x, at.y, at.z, t3_quat_multiply(up, t3_quat_from_euler((t3_euler){ 1.2f, 0, 0, 0 })), s * 0.9f, s * 0.28f, s * 0.9f, rgb(0.5f, 0.35f, 0.25f)); }
#undef AT
}
/* the joints check: how far apart the worst person's legs and waist stand, and its arms and shoulders (metres), over
 * every figure drawn, from the matrices they are drawn with. old: draw them bent at the feet from now on (the control) */
void gv_joints(int old, float *hips, float *shoulders, int *checked) {
  const float *h = (const float *)V.head->instance_matrix->array, *l = (const float *)V.legs->instance_matrix->array, *a = (const float *)V.sleeve->instance_matrix->array, *e = (const float *)V.arms->instance_matrix->array;
  *hips = *shoulders = 0;
  for (int i = 0; i < V.head->count; i++, h += 16, l += 32, a += 32, e += 32) {
    float big = sqrtf((h[0] * h[0] + h[1] * h[1] + h[2] * h[2]) / (a[0] * a[0] + a[1] * a[1] + a[2] * a[2])); /* (a child's head is drawn larger than its body, about the chin) */
    float w[2][3]; /* the body's waist and the middle of its shoulders */
    for (int k = 0; k < 2; k++)
      for (int c = 0; c < 3; c++) w[k][c] = h[4 + c] * (GM_CHIN + ((k ? GM_SHOULDER : GM_HIP) - GM_CHIN) / big) + h[12 + c];
    float dh = 0, ds = 0;
    for (int c = 0; c < 3; c++) {
      float x = (l[12 + c] + l[28 + c]) * 0.5f - w[0][c], y = (a[12 + c] + a[28 + c]) * 0.5f - w[1][c];
      dh += x * x, ds += y * y;
    }
    for (int k = 0; k < 32; k += 16) { /* (and its elbows: the sleeve's end, and the forearm's) */
      float de = 0;
      for (int c = 0; c < 3; c++) { float x = a[k + 12 + c] - a[k + 4 + c] * GM_ELBOW - e[k + 12 + c]; de += x * x; }
      ds = fmaxf(ds, de);
    }
    *hips = fmaxf(*hips, sqrtf(dh)), *shoulders = fmaxf(*shoulders, sqrtf(ds));
  }
  *checked = V.head->count;
  OLD_POSE = old;
}

/* those who got out of a home as it fell, and run from it */
#define FLIGHTS 8
static struct { float x, z, ux, uz, t; int faction; uint32_t id; } FLED[FLIGHTS];
static int FLED_I;
#define FOLK_R (Z < 0.5f ? 13.0f : VIEW_R - 4) /* bands are drawn within so many tiles of the view's middle (close, the picture is hardly wider) */
/* those who fell in the last battle lie where they fell */
#define BODIES 220
static struct { float x, z, yaw, t; int faction; uint32_t id; } BODY[BODIES];
static int BODY_I;
static int fallen_near(float x, float z, float r, int faction, float fresh) {
  int best = -1;
  float bd = r * r;
  for (int i = 0; i < BODIES; i++) {
    float dx = BODY[i].x - x, dz = BODY[i].z - z, d = dx * dx + dz * dz;
    if (BODY[i].t <= 0 || d > bd || (faction >= 0 && BODY[i].faction != faction) || V.time - BODY[i].t > fresh || V.time - BODY[i].t < 1.2f) continue;
    bd = d, best = i;
  }
  return best;
}
static void frame_fallen(void) {
  for (int i = 0; i < BODIES; i++) {
    if (BODY[i].t <= 0 || !near_view(BODY[i].x, BODY[i].z, FOLK_R)) continue;
    int gx = (int)BODY[i].x, gz = (int)BODY[i].z;
    if (WG->w[gz][gx] > 0.3f) continue; /* (the water has them) */
    float age = V.time - BODY[i].t;
    person(&(figure){ BODY[i].x, BODY[i].z, BODY[i].yaw, -1, BODY[i].faction, CARRY_NONE, 0, 1, BODY[i].id, false, .down = fminf(1, age * 1.6f + 0.02f), .rank = true });
  }
}
static int crowd_of(int str) { return str < 2 ? 1 : str < 4 ? 2 : str < 8 ? 3 : str < 14 ? 4 : str < 26 ? 5 : str < 60 ? 7 : 9; }
/* a band on the march: the way it has come, which those behind its first two walk along (round a corner as round a
 * corner), and where each of its people had got to, so that nobody is ever anywhere else all at once */
#define TRAIL 20
#define TRAIL_D 0.14f
static struct { uint32_t id; float x[TRAIL], z[TRAIL]; int at; } WENT[GS_MAX_WALKERS];
static struct { uint32_t id; float x, z, step; } STOOD[GS_MAX_WALKERS][9];
static void went(int i, uint32_t id, float x, float z) {
  if (WENT[i].id != id) {
    WENT[i].id = id, WENT[i].at = 0;
    for (int k = 0; k < TRAIL; k++) WENT[i].x[k] = x, WENT[i].z[k] = z;
  }
  float dx = x - WENT[i].x[WENT[i].at], dz = z - WENT[i].z[WENT[i].at];
  if (dx * dx + dz * dz < TRAIL_D * TRAIL_D) return;
  WENT[i].at = (WENT[i].at + 1) % TRAIL, WENT[i].x[WENT[i].at] = x, WENT[i].z[WENT[i].at] = z;
}
/* the place so far back along it, and the way they walk there */
static void back_along(int i, float x, float z, float d, float *px, float *pz, float *yaw) {
  for (int k = 0; k < TRAIL; k++) {
    int q = (WENT[i].at + TRAIL - k) % TRAIL;
    float dx = x - WENT[i].x[q], dz = z - WENT[i].z[q], l = sqrtf(dx * dx + dz * dz);
    if (l > 1e-3f) {
      float t = fminf(1, d / l);
      *px = x - dx * t, *pz = z - dz * t, *yaw = atan2f(dx, dz);
      if (d <= l) return;
      d -= l;
    }
    x = WENT[i].x[q], z = WENT[i].z[q];
  }
}
static void frame_walkers(const gs_world *g, float alpha) {
  static float then;
  float dt = fminf(0.1f, fmaxf(0, V.time - then));
  then = V.time;
  /* a band's places: its first in front, the rest behind and beside */
  static const float PX[9] = { 0, -0.42f, 0.42f, 0, -0.80f, 0.80f, -0.38f, 0.40f, 0 }, PZ[9] = { 0, -0.36f, -0.42f, -0.80f, -0.78f, -0.72f, -1.20f, -1.24f, 0.5f };
  P_HERO = P_N = P_SPEAR = P_HOE = P_SHEAF = P_PACK = P_BUCKET = P_FORK = P_SMOCK = P_SASH = P_LADDER = P_PATCH = P_BLUE = P_GOWN = P_BELL = P_DOORWAY = P_STICK = P_DOG = P_SHEEP = P_HEN = 0, memset(P_HAIR, 0, sizeof P_HAIR), memset(SPOT_AT, 0xff, sizeof SPOT_AT), SPOT_N = 0;
  int nb = 0, shown = 0;
  for (int i = 0; i < g->nwk; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive) continue;
    float wx = w->px + (w->x - w->px) * alpha, wz = w->pz + (w->z - w->pz) * alpha;
    if (!near_view(wx, wz, FOLK_R)) continue;
    shown++;
    bool moving = fabsf(w->x - w->px) + fabsf(w->z - w->pz) > 1e-5f;
    bool fight = w->state == GS_W_BATTLE || w->state == GS_W_SIEGE, flee = w->state == GS_W_FLEE || w->sink, clash = g->phase == GS_CLASH, over = g->phase == GS_OVER && g->clash_all, armed = fight || w->hero || clash || w->state == GS_W_HUNT || w->state == GS_W_FLAG || w->state == GS_W_LEAD;
    float yaw = w->face;
    if (w->state == GS_W_BATTLE && w->foe >= 0 && w->foe < g->nwk) yaw = atan2f(g->wk[w->foe].x - w->x, g->wk[w->foe].z - w->z);
    else if (fight && w->foe >= 0 && w->foe < g->nst) yaw = atan2f((float)g->st[w->foe].tx + 0.5f - w->x, (float)g->st[w->foe].tz + 0.5f - w->z);
    float cs = cosf(yaw), sn = sinf(yaw);
    int crowd = w->hero ? 1 : crowd_of(w->str);
    bool file = armed && moving && !(clash && w->rank >= 0) && !fight && !flee && !w->hero && crowd > 1; /* (two abreast, on the march) */
    went(i, w->id, wx, wz);
    for (int m = 0; m < crowd; m++) {
      uint32_t id = w->id * 7 + (uint32_t)m * 31;
      bool moving_ = moving;
      float ox = PX[m] + (hash2((int)id, 5) - 0.5f) * 0.34f, oz = PZ[m] + (hash2(5, (int)id) - 0.5f) * 0.34f; /* (no drill square) */
      if ((clash || over) && !w->hero) ox = ((float)(m % 3) - 1 + (crowd < 3 && crowd != m ? 0.5f * (float)(3 - crowd) : 0)) * 0.345f + (hash2((int)id, 5) - 0.5f) * 0.09f, oz = -0.40f * (float)(m / 3) + 0.2f + (hash2(5, (int)id) - 0.5f) * 0.10f; /* (three abreast: the host's ranks) */
      figure fg = { wx + cs * ox + sn * oz, wz - sn * ox + cs * oz, yaw, moving ? V.time * (flee ? 2.0f : 1.45f) * PACE(m == 0 && w->leader ? 1.4f : 1.0f) + (float)(id % 97) * 0.7f : -1, w->faction,
                    armed ? CARRY_SPEAR : flee ? CARRY_NONE : CARRY_PACK, fight ? 2 : 0, w->hero ? 3.3f : m == 0 && w->leader ? 1.25f : 1.0f, id, false, .scare = flee ? (w->sink ? 1.0f : 0.55f) : 0, .lift = w->sink ? -0.22f : 0, .gilt = w->hero };
      fg.rank = clash || over;
      if (file) {
        float bx, bz, by = yaw;
        back_along(i, wx, wz, 0.02f + 0.44f * (float)(m / 2) + 0.08f * hash2(5, (int)id), &bx, &bz, &by);
        float sd = (crowd - 1 == m && !(m & 1) ? 0 : m & 1 ? 0.21f : -0.21f) + (hash2((int)id, 5) - 0.5f) * 0.10f;
        fg.x = bx + cosf(by) * sd, fg.z = bz - sinf(by) * sd, fg.yaw = by;
      }
      if (clash && !fight && !moving && w->rank > 0) fg.yaw += (hash2((int)id, 61) - 0.5f) * 0.25f;
      if ((clash && !fight && !moving) || over) { /* those not in the fight see to their own who have fallen near them; when it is over, they all do */
        int b = fallen_near(fg.x, fg.z, over ? 2.2f : 1.1f, over ? -1 : w->faction, over ? 600 : 16);
        float h = hash2((int)id, 83);
        if (over) fg.carry = CARRY_NONE;
        if (b >= 0 && h < (over ? 0.75f : 0.5f)) {
          fg.yaw = atan2f(BODY[b].x - fg.x, BODY[b].z - fg.z), fg.carry = CARRY_NONE, fg.mourn = true, fg.kneel = h < (over ? 0.45f : 0.35f), fg.hold = h > 0.2f;
        } else if (over) fg.mourn = h > 0.35f, fg.hug = h > 0.9f;
      }
      if (w->state == GS_W_SIEGE && !w->hero && w->foe >= 0 && w->foe < g->nst) { /* all about the walls, each at a bit of it */
        const gs_settle *t = &g->st[w->foe];
        float tx = (float)t->tx + 0.5f, tz = (float)t->tz + 0.5f, r = gm_home_half(t->tier) * HOME_S + 0.22f + 0.22f * hash2((int)id, 8), a = atan2f(wz - tz, wx - tx) + ((float)m - (float)(crowd - 1) * 0.5f) * 0.36f + (hash2((int)w->id, 4) - 0.5f) * 0.9f;
        float k = r / fmaxf(fabsf(cosf(a)), fabsf(sinf(a))); /* (the walls are square) */
        k = fminf(k, r * 1.22f), fg.x = tx + cosf(a) * k, fg.z = tz + sinf(a) * k, fg.yaw = atan2f(tx - fg.x, tz - fg.z);
        if (m % 3 == 1 && frand() < 0.10f) add_puff(fg.x + sinf(fg.yaw) * 0.3f, gv_ground(fg.x, fg.z) + 0.55f, fg.z + cosf(fg.yaw) * 0.3f, 0, 0.6f, 0, 0.5f, 0.16f, rgb(1.0f, 0.55f, 0.14f), true); /* a brand */
      } else if (!fight && !flee)
        for (int q = 0; q < FLIGHTS; q++) { /* it is theirs: arms go up before they march on */
          float age = V.time - FLED[q].t, dx = fg.x - FLED[q].x, dz = fg.z - FLED[q].z;
          if (FLED[q].t <= 0 || age < 0 || age > 7 || FLED[q].faction == w->faction || dx * dx + dz * dz > 36) continue;
          fg.scare = (0.55f + 0.45f * sinf(age * (4.5f + 2 * hash2((int)id, 6)) + (float)id)) * (age > 6 ? 7 - age : 1) * (hash2((int)id, 12) < 0.8f);
          fg.carry = CARRY_SPEAR;
          if (!moving) fg.yaw += (hash2((int)id, 14) - 0.5f) * 2.4f;
        }
      if (STOOD[i][m].id != id) STOOD[i][m].id = id, STOOD[i][m].x = fg.x, STOOD[i][m].z = fg.z, STOOD[i][m].step = (float)(id % 97) * 0.7f;
      else {
        float dx = fg.x - STOOD[i][m].x, dz = fg.z - STOOD[i][m].z, l = sqrtf(dx * dx + dz * dz), most = dt * (w->hero ? 4.5f : moving ? 3.0f : 1.5f);
        if (l > 2.6f || l <= most) STOOD[i][m].x = fg.x, STOOD[i][m].z = fg.z;
        else STOOD[i][m].x += dx / l * most, STOOD[i][m].z += dz / l * most, fg.x = STOOD[i][m].x, fg.z = STOOD[i][m].z;
        if (l > most && l > 0.15f && l <= 2.6f && !fight) fg.yaw = atan2f(dx, dz), fg.kneel = fg.mourn = fg.hold = fg.hug = false, moving_ = true;
        float went_ = fminf(l, most);
        STOOD[i][m].step += went_ * PACE(fg.s);
      }
      fg.step = moving_ ? STOOD[i][m].step : -1;
      person(&fg);
    }
    /* a band of many carries its people's banner; the leader's is gold */
    if ((w->leader || w->hero || (w->str >= 14 && (!(clash || over) || w->id % 4 == 0))) && nb < 96) {
      float y = gv_ground(wx, wz), hgt = w->hero ? 4.8f : w->leader ? 1.7f : 1.35f;
      if (w->hero) wx -= sinf(yaw) * 0.55f, wz -= cosf(yaw) * 0.55f; /* (at its back) */
      put(V.pole, GS_MAX_SETTLE + 8 + nb, wx, y, wz, 1, hgt, 1, 0, rgb(1, 1, 1));
      float cl = w->hero ? 1.9f : w->leader ? 0.62f : 0.46f;
      put(V.cloth, GS_MAX_SETTLE + 8 + nb, wx, y + hgt - 0.26f * cl, wz, cl, cl, cl, V.yaw + PI * 0.12f, w->leader || (w->hero && !w->faction) ? rgb(1.0f, 0.62f, 0.06f) : FACTION[w->faction]);
      nb++;
    }
  }
  if (g->phase >= GS_CLASH && g->clash_all) frame_fallen();
  V.c_walkers = shown;
  BANNERS = nb;
}
/* the people at home, out in the day: to the field and back with a sheaf, or over to the next home. Pictures only (the
 * rules know them as the home's count), but as many as the home's people say: all of a camp's, a third of a citadel's
 * hundreds. Where each is comes from the clock alone. */
static int villagers_of(const gs_settle *s) {
  int pop = s->pop, n = pop <= 7 ? pop : pop <= 19 ? 7 + (pop - 7) / 3 : 11 + (pop - 19) / 5;
  n = (int)((float)n * SC.out * (Z > 1.3f ? 0.55f : 1.0f) + 0.5f); /* (seen from far off, half as many tell the same) */
  return n < 4 + s->fields ? n : 4 + s->fields; /* (no more than there is room to see) */
}
/* the paths: every home to the nearest two of its people's, a little bent, where the way is dry and clear */
static struct { int16_t to[2]; } LINK[GS_MAX_SETTLE];
static uint8_t PATHS[PT * PT * 4];
static void path_at(const gs_world *g, int i, int j, float t, float *x, float *z) {
  if (i > j) { int k = i; i = j, j = k, t = 1 - t; } /* (the same line from either end) */
  const gs_settle *a = &g->st[i], *b = &g->st[j];
  float dx = (float)(b->tx - a->tx), dz = (float)(b->tz - a->tz), l = sqrtf(dx * dx + dz * dz), amp = (hash2(a->tx + b->tz, a->tz * 3 + b->tx) - 0.5f) * fminf(2.4f, l * 0.3f) * sinf(t * PI);
  *x = (float)a->tx + 0.5f + dx * t - dz / l * amp, *z = (float)a->tz + 0.5f + dz * t + dx / l * amp;
}
static bool path_ok(const gs_world *g, int i, int j) {
  for (int k = 1; k < 16; k++) {
    float x, z;
    path_at(g, i, j, (float)k / 16, &x, &z);
    int tx = (int)x, tz = (int)z;
    if (tx < 1 || tz < 1 || tx >= GS_W - 1 || tz >= GS_W - 1 || g->w[tz][tx] >= GS_WET) return false;
    for (int dz = -1; dz <= 1; dz++)
      for (int dx = -1; dx <= 1; dx++) {
        int o = g->occ[tz + dz][tx + dx];
        if (o && o != i + 1 && o != j + 1) return false;
      }
  }
  return true;
}
static void worn(float x, float z, float r, float how) {
  float px = x * (PT / PT_TILES), pz = z * (PT / PT_TILES), pr = r * (PT / PT_TILES);
  for (int b = (int)(pz - pr); b <= (int)(pz + pr) + 1; b++)
    for (int a = (int)(px - pr); a <= (int)(px + pr) + 1; a++) {
      float d = sqrtf(((float)a + 0.5f - px) * ((float)a + 0.5f - px) + ((float)b + 0.5f - pz) * ((float)b + 0.5f - pz)) / pr;
      int v = d >= 1 ? 0 : (int)(255 * how * fminf(1, (1 - d) * 1.6f));
      uint8_t *p = PATHS + ((b & (PT - 1)) * PT + (a & (PT - 1))) * 4;
      if (v > *p) *p = (uint8_t)v;
    }
}
/* what a home's tile is sown with: 1 wheat, 2 greens, 3 hay, 0 an orchard, -1 its yard. A quarter of its fields is one
 * crop, kept from year to year; hard by the walls, a garden here and there */
static int crop_of(const gs_world *g, int x, int z) {
  const gs_settle *s = &g->st[g->claim[z][x] - 1];
  int dx = x - s->tx, dz = z - s->tz, quarter = (dx > 0 || (dx == 0 && dz > 0)) + 2 * (dz > 0 || (dz == 0 && dx < 0));
  for (int q = -1; q <= 1; q++)
    for (int e = -1; e <= 1; e++)
      if (g->occ[z + q][x + e]) return dx + dz > 0 ? -1 : hash2(x * 5 + 1, z * 3) < 0.40f ? 2 : -1;
  if (dx + dz >= 2 && dx >= 0 && dz >= 0) return -1; /* the lawn, on the side that faces the eye */
  float kind = hash2(s->tx * 4 + quarter, s->tz * 4 + quarter * 3);
  return kind < 0.46f ? 1 : kind < 0.72f ? 2 : kind < 0.86f ? 3 : 0;
}
static bool STILL[GS_MAX_SETTLE]; /* a home in trouble, or looking on at it: its people keep the ways they were on */
static void frame_paths(const gs_world *g) {
  static float next;
  static uint32_t seen;
  static float cx, cz;
  float vx = V.at[0] + OFF, vz = V.at[2] + OFF;
  bool far = fabsf(vx - cx) > 12 || fabsf(vz - cz) > 12;
  if (!V.first && !far && (seen == g->settle_ver || V.time < next)) return;
  cx = vx, cz = vz;
  seen = g->settle_ver, next = V.time + 1.5f;
  memset(PATHS, 0, sizeof PATHS);
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    bool keep = STILL[i] && s->alive;
    int16_t was[2] = { LINK[i].to[0], LINK[i].to[1] };
    LINK[i].to[0] = LINK[i].to[1] = -1;
    if (!s->alive || fabsf((float)s->tx - vx) > 54 || fabsf((float)s->tz - vz) > 54) continue;
    float best[2] = { 11 * 11, 11 * 11 };
    for (int j = 0; j < g->nst; j++) {
      const gs_settle *o = &g->st[j];
      if (j == i || !o->alive || o->faction != s->faction) continue;
      float dx = (float)(o->tx - s->tx), dz = (float)(o->tz - s->tz), d = dx * dx + dz * dz;
      if (d >= best[1] || !path_ok(g, i, j)) continue;
      if (d < best[0]) best[1] = best[0], LINK[i].to[1] = LINK[i].to[0], best[0] = d, LINK[i].to[0] = (int16_t)j;
      else best[1] = d, LINK[i].to[1] = (int16_t)j;
    }
    if (keep)
      for (int q = 0; q < 2; q++) LINK[i].to[q] = was[q] >= 0 && was[q] < g->nst && g->st[was[q]].alive ? was[q] : -1;
    /* its fields: each quarter of them its own crop (wheat, tilled rows, hay), kept from year to year; ragged at the edges */
    for (int dz = -2; dz <= 2; dz++)
      for (int dx = -2; dx <= 2; dx++) {
        int x = s->tx + dx, z = s->tz + dz;
        if (x < 1 || z < 1 || x >= GS_W - 1 || z >= GS_W - 1 || g->claim[z][x] != i + 1) continue;
        int quarter = (dx > 0 || (dx == 0 && dz > 0)) + 2 * (dz > 0 || (dz == 0 && dx < 0));
        float how = 0.50f + 0.5f * hash2(s->tz * 7 + quarter, s->tx * 5);
        int ch = crop_of(g, x, z);
        if (ch <= 0) continue;
        for (int b = 0; b < 4; b++)
          for (int a = 0; a < 4; a++) {
            int nx = x + (a == 0 ? -1 : a == 3 ? 1 : 0), nz = z + (b == 0 ? -1 : b == 3 ? 1 : 0);
            bool edge = (nx != x && g->claim[z][nx] != i + 1) || (nz != z && g->claim[nz][x] != i + 1);
            if (edge && hash2(x * 4 + a, z * 4 + b) < 0.55f) continue;
            PATHS[(((z * 4 + b) & (PT - 1)) * PT + ((x * 4 + a) & (PT - 1))) * 4 + ch] = (uint8_t)(255 * how);
          }
      }
    worn((float)s->tx + 0.5f, (float)s->tz + 0.5f, gm_home_half(s->tier) * HOME_S + 0.45f, 0.75f); /* the yard */
    for (int k = 0; k < 2; k++) {
      int j = LINK[i].to[k];
      if (j < 0 || (j < i && (LINK[j].to[0] == i || LINK[j].to[1] == i))) continue;
      for (int q = 0; q <= 60; q++) {
        float x, z;
        path_at(g, i, j, (float)q / 60, &x, &z);
        worn(x, z, 0.46f, 0.85f);
      }
    }
  }
  memcpy(V.paths->pixels, PATHS, sizeof PATHS), V.paths->version++;
}
/* the lost: where their homes stood, what they dropped */
static int NWRECK;
#define GRAVES 96
static struct { float x, z, yaw, t; int faction; float ox, oz; } GRAVE[GRAVES]; /* (ox, oz: where it was first put) */
static int NGRAVE;
/* a stone stands where nobody tills or walks: off every home's fields, its yard and the paths between homes, on level dry
 * ground, clear of woods where it can be, a little apart from the other stones. Fields and paths come and go as homes grow, so a stone
 * found on one is set again on the nearest ground that will do (the family would have put it there) */
static bool grave_spot_ok(const gs_world *g, float x, float z, int self, bool wild) {
  if (x < 3 || z < 3 || x > GS_W - 3 || z > GS_W - 3) return false;
  int tx = (int)x, tz = (int)z;
  if (!gs_flat(g, tx, tz) || g->w[tz][tx] > 0.02f || g->rock[tz][tx]) return false;
  for (int q = 0; q < 4; q++) { /* (the ground it covers, and the mourners' feet beside it) */
    int ax = (int)(x + (q & 1 ? 0.42f : -0.42f)), az = (int)(z + (q & 2 ? 0.42f : -0.42f));
    if (g->claim[az][ax] || g->occ[az][ax] || (g->wood[az][ax] && !wild)) return false;
  }
  for (int q = 0; q < 9; q++) { /* (no path or yard worn there) */
    float px = (x + (float)(q % 3 - 1) * 0.35f) * (PT / PT_TILES), pz = (z + (float)(q / 3 - 1) * 0.35f) * (PT / PT_TILES);
    if (PATHS[((((int)pz) & (PT - 1)) * PT + (((int)px) & (PT - 1))) * 4] > 40) return false;
  }
  for (int k = 0; k < NGRAVE; k++) {
    float dx = GRAVE[k].x - x, dz = GRAVE[k].z - z;
    if (k != self && dx * dx + dz * dz < 0.40f * 0.40f) return false;
  }
  return true;
}
static void grave_keep(const gs_world *g, int k) {
  float x = GRAVE[k].x, z = GRAVE[k].z;
  if (grave_spot_ok(g, x, z, k, true)) return;
  int tx = (int)x, tz = (int)z;
  float fx = x - (float)tx, fz = z - (float)tz, best = 1e9f, bx = x, bz = z;
  for (int pass = 0; pass < 2 && best > 1e8f; pass++) /* (clear of the woods if it can be; among the trees if not) */
  for (int r = 1; r <= 8 && best > 1e8f; r++) /* (ring by ring outward: the nearest that will do) */
    for (int dz = -r; dz <= r; dz++)
      for (int dx = -r; dx <= r; dx++) {
        if (abs(dx) != r && abs(dz) != r) continue;
        for (int o = 0; o < 3; o++) { /* (where it stood on its tile, then a tile's middle, then its other half) */
          float cx = (float)(tx + dx) + (o == 0 ? fx : o == 1 ? 0.5f : 1 - fx), cz = (float)(tz + dz) + (o == 0 ? fz : o == 1 ? 0.5f : 1 - fz);
          float d = (cx - x) * (cx - x) + (cz - z) * (cz - z);
          if (d < best && grave_spot_ok(g, cx, cz, k, pass == 1)) best = d, bx = cx, bz = cz;
        }
      }
  GRAVE[k].x = bx, GRAVE[k].z = bz;
}
/* the stones, for the debug command: how many of the first n stand near the view, and of those how many on ground that
 * will not do (a field, a yard, a path, a home, water, a slope): where they stand now, and (was) where they were
 * first put */
void gv_stones_check(const gs_world *g, int n, int *near, int *bad, int *bad_was) {
  *near = *bad = *bad_was = 0;
  for (int k = 0; k < n && k < NGRAVE; k++) {
    if (!near_view(GRAVE[k].x, GRAVE[k].z, VIEW_R - 4)) continue;
    (*near)++;
    *bad += !grave_spot_ok(g, GRAVE[k].x, GRAVE[k].z, k, true);
    *bad_was += !grave_spot_ok(g, GRAVE[k].ox, GRAVE[k].oz, k, true);
  }
}
bool gv_stone_pos(int i, float *x, float *z) {
  if (i < 0 || i >= NGRAVE) return false;
  *x = GRAVE[i].x, *z = GRAVE[i].z;
  return true;
}
#define LEFTS 120
static struct { float x, z, yaw, t; } LEFT[LEFTS];
static int NLEFT, LEFT_I;
/* ── little scenes ───────────────────────────────────────────────────── */
/* A home's alarm: an enemy band near, or at its walls. Play stops, the children and the dog run in, some of the grown
 * folk take up pitchforks and stand before the door. It lifts some seconds after the last of them has gone. */
#define ALARM_R 9.0f
static struct { bool on; float t0, t1, seen, ex, ez, taken, sx, sz; int32_t born; bool run, stare; int watch; float w0, w1, lag, wx, wz; } AL[GS_MAX_SETTLE]; /* taken: when it last changed hands */
static bool FRIGHT, BLOWS;
static float MOOD; /* how much trouble is in view, 0..1 */
static void frame_alarms(const gs_world *g, float dt) {
  static float next;
  if (V.first) memset(AL, 0, sizeof AL), MOOD = 0;
  float most = 0;
  if (V.time >= next || V.first) {
    next = V.time + 0.2f;
    for (int i = 0; i < g->nst; i++) {
      const gs_settle *s = &g->st[i];
      if (AL[i].born != s->born) {
        float taken = AL[i].taken;
        memset(&AL[i], 0, sizeof AL[i]), AL[i].born = s->born;
        if (V.time - taken < 60) AL[i].taken = taken;
      }
      if (!s->alive) continue;
      float hx = (float)s->tx + 0.5f, hz = (float)s->tz + 0.5f;
      if (!near_view(hx, hz, VIEW_R)) { AL[i].on = false; continue; }
      float bd = ALARM_R * ALARM_R, ox = AL[i].ex, oz = AL[i].ez;
      const gs_walker *hero = NULL; /* an enemy's champion near: no one stands up to that */
      for (int k = 0; k < g->nwk; k++) {
        const gs_walker *w = &g->wk[k];
        if (!w->alive || w->faction == s->faction) continue;
        float dx = w->x - hx, dz = w->z - hz, d = dx * dx + dz * dz;
        if (w->hero && d < 11 * 11) hero = w;
        if (d < bd) bd = d, AL[i].ex = w->x, AL[i].ez = w->z;
      }
      if (AL[i].on) AL[i].ex = ox + (AL[i].ex - ox) * 0.4f, AL[i].ez = oz + (AL[i].ez - oz) * 0.4f;
      const gs_act *th = bd < ALARM_R * ALARM_R ? NULL : gs_threat(g, hx, hz);
      if (!th && s->h <= 2) /* (a step or two up from a tide is near enough to be afraid of) */
        for (int q = 0; q < GS_ACTS; q++)
          if (g->act[q].on && g->act[q].power == GS_P_TIDE && gs_act_age(g, &g->act[q]) < GS_TIDE_RISE + GS_TIDE_HOLD) th = &g->act[q];
      if (hero) th = NULL;
      if (th || hero) {
        float tx_ = hero ? hero->x : (float)th->x, tz_ = hero ? hero->z : (float)th->z;
        AL[i].ex = tx_, AL[i].ez = tz_;
        if (!AL[i].on || !AL[i].run) { /* they run: uphill from the sea, away from the rest */
          float bs = -1e9f;
          for (int q = 0; q < 24; q++) {
            float a = (float)q / 12 * PI, r = q < 12 ? 5.0f : 8.5f, x = hx + cosf(a) * r, z = hz + sinf(a) * r;
            if (x < 3 || z < 3 || x > GS_W - 3 || z > GS_W - 3 || g->w[(int)z][(int)x] > 0.01f) continue;
            float dx = x - tx_, dz = z - tz_, sc = th && th->power == GS_P_TIDE ? gv_ground(x, z) * 3 - r * 0.2f : sqrtf(dx * dx + dz * dz) - fabsf(gv_ground(x, z) - gv_ground(hx, hz)) * 0.5f;
            if (sc > bs) bs = sc, AL[i].sx = x, AL[i].sz = z;
          }
          AL[i].run = bs > -1e8f;
        }
      } else if (!AL[i].on) AL[i].run = AL[i].run && V.time - AL[i].t1 < 14;
      /* further off, but in sight of it: they stop and stare, and the small ones are called in */
      bool sight = false;
      if (!th && !hero && bd >= ALARM_R * ALARM_R)
        for (int q = 0; q < GS_ACTS && !sight; q++) {
          const gs_act *a = &g->act[q];
          if (!a->on || (a->power != GS_P_QUAKE && a->power != GS_P_MOUNT && a->power != GS_P_TIDE)) continue;
          int32_t age = gs_act_age(g, a), lasts = a->power == GS_P_QUAKE ? GS_QUAKE_T + 5 * GS_TPS : a->power == GS_P_MOUNT ? GS_MOUNT_T + GS_POUR_T + 6 * GS_TPS : GS_TIDE_RISE + GS_TIDE_HOLD;
          float dx = (float)a->x - hx, dz = (float)a->z - hz;
          sight = age > -GS_TPS && age < lasts && (a->power == GS_P_TIDE ? s->h <= 5 : dx * dx + dz * dz < 30 * 30);
          if (sight && a->power != GS_P_TIDE) AL[i].ex = (float)a->x, AL[i].ez = (float)a->z;
          if (sight && a->power == GS_P_TIDE && !AL[i].stare) { /* (the sea: the lowest way) */
            float lo = 1e9f;
            for (int d = 0; d < 16; d++) { float x = hx + cosf((float)d * PI / 8) * 12, z = hz + sinf((float)d * PI / 8) * 12; if (x > 2 && z > 2 && x < GS_W - 2 && z < GS_W - 2 && gv_ground(x, z) < lo) lo = gv_ground(x, z), AL[i].ex = x, AL[i].ez = z; }
          }
        }
      AL[i].stare = sight || (AL[i].stare && !th && s->siege <= 0 && (AL[i].on || V.time - AL[i].t1 < 10));
      bool near = sight || bd < ALARM_R * ALARM_R || s->siege > 0 || th || hero || s->sink > 0 || s->burn > 0;
      if (near) {
        AL[i].seen = V.time;
        if (!AL[i].on) AL[i].on = true, AL[i].t0 = V.time;
      } else if (AL[i].on && V.time - AL[i].seen > 4) {
        AL[i].on = false, AL[i].t1 = V.time;
        if (AL[i].watch) AL[i].watch = 0, AL[i].lag += V.time - AL[i].w0;
      }
    }
  }
  /* a home near another's trouble stops to look, and some of it goes to help (watch 1); when it is over they come home
   * (2), and its day goes on from where it stood (lag) */
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive) { AL[i].watch = 0; continue; }
    STILL[i] = AL[i].on || AL[i].watch || (AL[i].t1 > 0 && V.time - AL[i].t1 < 10);
    if ((i + (int)(V.time * 60)) % 12) continue;
    int by = -1;
    if (AL[i].on) { if (AL[i].watch == 2) AL[i].watch = 1; continue; }
    if (near_view((float)s->tx, (float)s->tz, VIEW_R - 5) && !(AL[i].taken > 0 && V.time - AL[i].taken < 45)) {
      float bd = 10.5f * 10.5f;
      for (int j = 0; j < g->nst; j++) {
        const gs_settle *o = &g->st[j];
        if (j == i || !o->alive || !((AL[j].on && !AL[j].stare && o->faction == s->faction) || (AL[j].taken > 0 && V.time - AL[j].taken < 16 && o->faction != s->faction))) continue;
        float dx = (float)(o->tx - s->tx), dz = (float)(o->tz - s->tz), d = dx * dx + dz * dz;
        if (d < bd) bd = d, by = j;
      }
    }
    if (by >= 0) {
      if (AL[i].watch == 0) AL[i].w0 = V.time, AL[i].wx = (float)g->st[by].tx + 0.5f, AL[i].wz = (float)g->st[by].tz + 0.5f; /* (whichever was first, till it is over) */
      AL[i].watch = 1;
    } else if (AL[i].watch == 1) AL[i].watch = 2, AL[i].w1 = V.time;
    else if (AL[i].watch == 2 && (V.time - AL[i].w1 > 6 || AL[i].on)) AL[i].watch = 0, AL[i].lag += V.time - AL[i].w0;
  }
  FRIGHT = BLOWS = false;
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && AL[i].on && near_view((float)g->st[i].tx, (float)g->st[i].tz, 14)) most = 1, FRIGHT = FRIGHT || V.time - AL[i].t0 < 12, BLOWS = BLOWS || g->st[i].siege > 0;
  for (int k = 0; k < g->nwk && !BLOWS; k++)
    if (g->wk[k].alive && (g->wk[k].state == GS_W_BATTLE || g->wk[k].state == GS_W_SIEGE) && near_view(g->wk[k].x, g->wk[k].z, 14)) BLOWS = true;
  MOOD += (most - MOOD) * fminf(1, dt * (most > MOOD ? 1.2f : 0.35f));
}
float gv_mood(void) { return MOOD; }
void gv_trouble(bool *alarm, bool *fight) { *alarm = FRIGHT, *fight = BLOWS; }
/* what an alarm makes of a figure that was at its ease at t0: its fright, then the door, or a stand before it. false: it
 * is indoors. k: which of the home's it is */
static bool alarmed(const gs_settle *s, int i, figure *f, int k, bool child, float edge) {
  float hx = (float)s->tx + 0.5f, hz = (float)s->tz + 0.5f, h = hash2((int)f->id, 91), door_x, door_z;
  door_at(s, 0.12f, 0, &door_x, &door_z);
  bool stands = !child && h < 0.42f;
  float a = V.time - AL[i].t0 - 0.8f - 0.8f * hash2((int)f->id, 17);
  if (!AL[i].on) { /* it is over: out again, and back to what they were at */
    float b = V.time - AL[i].t1 - (child ? 3.5f : 1.0f) - 2.0f * h;
    if (AL[i].run) door_x = AL[i].sx + (hash2((int)f->id, 5) - 0.5f) * 2.6f, door_z = AL[i].sz + (hash2(7, (int)f->id) - 0.5f) * 2.6f, b = fmaxf(0, b); /* (back from where they ran to) */
    else if (stands) { /* (from where they stood) */
      float ex = AL[i].ex - hx, ez = AL[i].ez - hz, l = sqrtf(ex * ex + ez * ez) + 1e-4f, sd = ((float)(k % 5) - 2) * 0.55f;
      door_x = hx + ex / l * (edge + 0.75f) - ez / l * sd, door_z = hz + ez / l * (edge + 0.75f) + ex / l * sd, b = fmaxf(0, V.time - AL[i].t1 - 0.6f - h);
    }
    if (b < 0) return false;
    float dx = f->x - door_x, dz = f->z - door_z, l = sqrtf(dx * dx + dz * dz), go = b * 1.1f;
    if (go < l) f->x = door_x + dx / l * go, f->z = door_z + dz / l * go, f->yaw = atan2f(dx, dz), f->step = go * PACE(f->s) + (float)(f->id % 97), f->work = 0, f->carry = CARRY_NONE;
    return true;
  }
  if (a < 0) { f->work = 0, f->carry = CARRY_NONE, f->step = -1, f->point = !child && f->id % 3 == 0 && a > -1.1f, f->scare = child && a > -0.7f ? fminf(1, (a + 0.7f) * 4) : 0, f->yaw = atan2f(AL[i].ex - f->x, AL[i].ez - f->z); return true; }
  if (AL[i].stare) { /* not upon them, but in plain sight: they stand and stare; a few run to the rest */
    if (child && a > 1.2f) return false;
    f->work = 0, f->carry = CARRY_NONE, f->step = -1, f->yaw = atan2f(AL[i].ex - f->x, AL[i].ez - f->z) + (h - 0.5f) * 0.4f;
    f->point = h < 0.22f && fmodf(V.time + h * 40, 7) < 3, f->hold = h > 0.70f, f->scare = h > 0.3f && h < 0.45f ? 0.75f * fmaxf(0, sinf(V.time * 1.3f + (float)f->id)) : 0;
    return true;
  }
  if (AL[i].run) { /* what comes is no enemy to stand up to: they run for it, and look back */
    float gx = AL[i].sx + (hash2((int)f->id, 5) - 0.5f) * 2.6f, gz = AL[i].sz + (hash2(7, (int)f->id) - 0.5f) * 2.6f, dx = gx - f->x, dz = gz - f->z, l = sqrtf(dx * dx + dz * dz) + 1e-4f, go = a * (1.7f + 0.6f * h);
    f->work = 0, f->carry = CARRY_NONE;
    if (go < l) f->x += dx / l * go, f->z += dz / l * go, f->yaw = atan2f(dx, dz), f->step = go * PACE(f->s) + (float)(f->id % 97), f->scare = 0.35f + 0.5f * fabsf(sinf(V.time * 3 + (float)f->id));
    else f->x = gx, f->z = gz, f->step = -1, f->yaw = atan2f(AL[i].ex - gx, AL[i].ez - gz), f->scare = h < 0.35f ? 0.8f * fmaxf(0, sinf(V.time * 1.7f + (float)f->id)) : 0, f->hold = h > 0.75f;
    return true;
  }
  float gx = door_x, gz = door_z;
  if (stands) {
    float ex = AL[i].ex - hx, ez = AL[i].ez - hz, l = sqrtf(ex * ex + ez * ez) + 1e-4f, sd = ((float)(k % 5) - 2) * 0.55f;
    ex /= l, ez /= l;
    gx = hx + ex * (edge + 0.75f) - ez * sd, gz = hz + ez * (edge + 0.75f) + ex * sd;
  }
  float dx = gx - f->x, dz = gz - f->z, l = sqrtf(dx * dx + dz * dz), go = a * (child ? 1.9f : 1.7f);
  f->work = 0, f->carry = stands && a > 0.4f ? CARRY_FORK : CARRY_NONE, f->scare = 0;
  if (go < l) { f->x += dx / l * go, f->z += dz / l * go, f->yaw = atan2f(dx, dz), f->step = go * PACE(f->s) + (float)(f->id % 97); return true; }
  if (!stands) return false;
  f->x = gx, f->z = gz, f->yaw = atan2f(AL[i].ex - gx, AL[i].ez - gz), f->step = -1;
  if (s->siege > 0) f->work = 2; /* they are at the walls: it comes to blows */
  return true;
}
/* what a home's clock says: it stands still while there is trouble here, or near */
static float clock_of(int i) { return (AL[i].watch ? AL[i].w0 : AL[i].on ? AL[i].t0 : V.time) - AL[i].lag; }
/* what one of a home's is at while a neighbour is in trouble: most stand and look, some point or cry out, some run over
 * with pails or forks and stand ready; home again when it is done */
static void watching(int i, figure *f) {
  float now = AL[i].on ? fminf(V.time, AL[i].t0) : V.time; /* (the danger come to their own door: they go from where they had got to) */
  float h = hash2((int)f->id, 77), a = now - AL[i].w0 - 0.3f - 1.1f * hash2((int)f->id, 19), dx = AL[i].wx - f->x, dz = AL[i].wz - f->z, l = sqrtf(dx * dx + dz * dz) + 1e-4f;
  if (a < 0 || f->s < 0.8f) { if (a > 0) f->step = -1, f->yaw = atan2f(dx, dz), f->scare = 0.5f + 0.4f * sinf(V.time * 6 + (float)f->id); return; }
  bool goes = h > 0.62f;
  float far = fminf(6.5f, l - 2.6f - 1.2f * hash2(3, (int)f->id)), out = goes && far > 0.4f ? fminf(far, a * 1.9f) : 0, back = AL[i].watch == 2 ? (now - AL[i].w1) * 2.4f : 0;
  bool run = out > 0 && (back > 0 ? back < out : out < far);
  if (back > 0) out = fmaxf(0, fminf(far, (AL[i].w1 - AL[i].w0) * 1.9f) - back), run = out > 0;
  if (AL[i].watch == 2 && out <= 0) return;
  float side = (hash2((int)f->id, 29) - 0.5f) * 1.8f * fminf(1, out * 0.4f);
  f->x += dx / l * out - dz / l * side, f->z += dz / l * out + dx / l * side;
  f->work = 0, f->step = run ? out * PACE(1) : -1, f->yaw = back > 0 ? atan2f(-dx, -dz) : atan2f(dx, dz);
  f->carry = !goes ? CARRY_NONE : h > 0.80f ? CARRY_BUCKET : CARRY_FORK;
  if (!goes) f->point = h < 0.16f, f->scare = h > 0.50f ? 0.5f + 0.4f * sinf(V.time * 5 + (float)f->id) : 0;
}
static void beast(t3_instanced_mesh *im, int *n, int cap, float x, float z, float yaw, float s, float hop, t3_color c) {
  if (*n < cap && im == V.dog) {
    float cs = cosf(yaw), sn = sinf(yaw);
    put_q(V.tail, *n, x + sn * GM_TAIL_Z * s, gv_ground(x, z) + hop + GM_TAIL_Y * s, z + cs * GM_TAIL_Z * s, t3_quat_from_euler((t3_euler){ 0, yaw + (hop < -0.01f ? 0.05f : 0.55f) * sinf(V.time * (hop < -0.01f ? 1.5f : 15.0f) + x * 3), 0, 0 }), s, s, s, c);
  }
  if (*n < cap) put_q(im, (*n)++, x, gv_ground(x, z) + hop, z, t3_quat_from_euler((t3_euler){ 0, yaw, 0, 0 }), s, s, s, c);
}
#define DOGS 200
/* a home's green: a bit of level grass that nothing grows on, on the side of it that can be seen. a: which way out it lies */
static bool green_of(const gs_world *g, int i, float edge, float *a, float *cx, float *cz) {
  static const float SIDE[7] = { 0, 0.45f, -0.45f, 0.9f, -0.9f, 1.4f, -1.4f };
  const gs_settle *s = &g->st[i];
  for (int q = 0; q < 21; q++) {
    *a = PI * 0.25f + SIDE[q % 7] + (hash2(s->tx * 3, s->tz) - 0.5f) * 0.4f;
    float d = edge + 1.15f + 0.8f * (float)(q / 7);
    *cx = (float)s->tx + 0.5f + cosf(*a) * d, *cz = (float)s->tz + 0.5f + sinf(*a) * d;
    if (*cx < 4 || *cz < 4 || *cx > GS_W - 4 || *cz > GS_W - 4) continue;
    bool room = true;
    int tx = (int)*cx, tz = (int)*cz;
    for (int e = 0; e < 9 && room; e++) {
      int X = tx - 1 + e % 3, ZZ = tz - 1 + e / 3;
      room = !g->occ[ZZ][X] && !g->mire[ZZ][X] && !g->rock[ZZ][X] && g->w[ZZ][X] < 0.01f && gs_flat(g, X, ZZ) && g->h[ZZ][X] == g->h[tz][tx];
      if (room && g->claim[ZZ][X] && g->st[g->claim[ZZ][X] - 1].alive) { int crop = crop_of(g, X, ZZ); room = crop < 0 || crop == 3; }
    }
    if (room) return true;
  }
  return false;
}
#define SHEEP 300
/* what a home's children and beasts are at: tag, or fetch with the dog; hens in the yard, a few sheep beyond it */
/* what a fire did, put right: a ladder to the roof and somebody up it, two with hammers at new boards, a stack of planks;
 * the boards stay a good while after */
static void mending(const gs_world *g, int i, float edge) {
  const gs_settle *s = &g->st[i];
  float age = V.time - AL[i].taken, x, y, z, ox, oy, oz;
  if (AL[i].taken <= 0 || age < 20 || age > 150) return;
  bool work = age < 75 && !AL[i].on;
  int done = age > 60 ? 3 : age > 45 ? 2 : age > 32 ? 1 : 0, shown = 0;
  float lx = 0, ly = 1e9f, lz = 0, lox = 0, loz = 1, gnd = gv_ground((float)s->tx + 0.5f, (float)s->tz + 0.5f);
  bool have = false;
  for (int q = 0; q < ON[s->tier][kind_of(s)].nroof; q++) {
    if (!spot_at(s, true, q, &x, &y, &z, &ox, &oy, &oz)) continue;
    float l = sqrtf(ox * ox + oz * oz) + 1e-3f;
    if (y < ly && y > gnd + 0.7f && l > 0.3f && (ox + oz) > 0) lox = ox / l, loz = oz / l, lx = x, ly = y, lz = z, have = true; /* (the ladder goes up to the lowest of the roof) */
    if (shown < done && P_PATCH < DOGS) {
      t3_vec3 nn = { ox, oy, oz };
      float qx = nn.z, qz = -nn.x, qw = 1 + nn.y, l = sqrtf(qx * qx + qz * qz + qw * qw); /* (from straight up to the roof's own slope) */
      put_q(V.patch, P_PATCH++, x + ox * 0.02f, y + oy * 0.02f, z + oz * 0.02f, t3_quat_multiply((t3_quat){ qx / l, 0, qz / l, qw / l }, t3_quat_from_euler((t3_euler){ 0, atan2f(ox, oz), 0, 0 })), 0.85f, 0.85f, 0.85f, rgb(1, 1, 1));
    }
    shown++;
  }
  if (!work || !have || P_LADDER >= DOGS) return;
  (void)edge;
  /* against the edge of it: the model's own +x or +z side, whichever way that looks */
  int kd = kind_of(s), side = -1;
  float ry = home_turn(s);
  for (int q = 0; q < 2; q++) /* (one the eye sees, and the eaves rather than a gable) */
    if (sinf(ry + (q ? 0 : PI * 0.5f)) + cosf(ry + (q ? 0 : PI * 0.5f)) > 0.3f && ON[s->tier][kd].eave[q] > 0.5f && (side < 0 || ON[s->tier][kd].eave[q] < ON[s->tier][kd].eave[side])) side = q;
  if (side < 0) return;
  float c = cosf(ry), sn = sinf(ry), along = -0.12f, out = ON[s->tier][kd].ext[side] + 0.03f, ux = side ? along : out, uz = side ? out : along;
  float fx = (float)s->tx + 0.5f + (ux * c + uz * sn) * HOME_S, fz = (float)s->tz + 0.5f + (-ux * sn + uz * c) * HOME_S, yaw = ry + (side ? 0 : PI * 0.5f);
  lox = sinf(yaw), loz = cosf(yaw), (void)lx, (void)ly, (void)lz;
  float gy = gv_ground(fx + lox * 0.4f, fz + loz * 0.4f), tall = fmaxf(0.6f, (gnd + ON[s->tier][kd].eave[side] * SC.homey + 0.22f - gy) / 1.35f), lean = 0.5f + 0.5f * tall;
  put(V.ladder, P_LADDER, fx, gy, fz, 1, tall, lean, yaw, rgb(1, 1, 1));
  float sx = cosf(yaw), sz = -sinf(yaw), nx = sinf(yaw), nz = cosf(yaw); /* along the wall, and out from it */
  if (fabsf(gv_ground(fx + sx * 0.9f + nx * 0.8f, fz + sz * 0.9f + nz * 0.8f) - gy) > 0.05f) sx = -sx, sz = -sz; /* (to the level side) */
  put(V.planks, P_LADDER++, fx + sx * 0.7f + nx * 0.75f, gv_ground(fx + sx * 0.7f + nx * 0.75f, fz + sz * 0.7f + nz * 0.75f), fz + sz * 0.7f + nz * 0.75f, 1, 1, 1, yaw + 0.5f, rgb(1, 1, 1));
  figure up = { fx + nx * (0.18f * lean + 0.10f), fz + nz * (0.18f * lean + 0.10f), yaw + PI, -1, s->faction, CARRY_NONE, 0, 1, (uint32_t)(i * 131 + 300), true };
  up.posed = up.hammer = true, up.lift = tall * 1.35f * 0.46f + 0.05f * sinf(V.time * 0.4f);
  person(&up);
  for (int k = 0; k < 2; k++) {
    float d = k ? -0.45f : 0.35f;
    figure q = { fx + sx * d + nx * (k ? 0.55f : 0.95f), fz + sz * d + nz * (k ? 0.55f : 0.95f), k ? yaw + PI : yaw + 1.2f, -1, s->faction, CARRY_NONE, 0, 1, (uint32_t)(i * 131 + 337 + k * 37), true };
    q.posed = q.hammer = true, q.mourn = !k; /* (bent over the planks) */
    person(&q);
  }
}
static void home_scene(const gs_world *g, int i, float edge, int kids) {
  const gs_settle *s = &g->st[i];
  float hx = (float)s->tx + 0.5f, hz = (float)s->tz + 0.5f, now = clock_of(i), T = now + 61.0f * hash2(s->tx, s->tz);
  bool calm = !AL[i].on && (AL[i].t1 <= 0 || V.time - AL[i].t1 > 10);
  float a, cx, cz;
  bool room = green_of(g, i, edge, &a, &cx, &cz), dogs = s->tier >= 2, loose = AL[i].on || !calm;
  float tx_ = -sinf(a), tz_ = cosf(a); /* along the green */
  if (AL[i].taken > 0 && V.time - AL[i].taken < 45) { /* it has fallen: the stick lies where it dropped, and the dog waits */
    if (room) {
      float px = cx + tx_ * 0.4f, pz = cz + tz_ * 0.4f;
      beast(V.dog, &P_DOG, DOGS, px, pz, atan2f(hx - px, hz - pz) + 0.5f, PERSON, V.time - AL[i].taken > 9 ? -0.085f : 0, rgb(1, 1, 1)); /* (it lies down) */
      put_q(V.stick, P_STICK++, px + 0.22f, gv_ground(px + 0.22f, pz + 0.1f) + 0.02f, pz + 0.1f, t3_quat_from_euler((t3_euler){ 1.57f, 0.7f, 0, T3_YXZ }), 1, 1, 1, rgb(1, 1, 1));
    }
    return;
  }
  if (s->tier >= 3 && P_BELL < DOGS) { /* the bell by its door, which swings while there is danger */
    float bx, bz, sw = AL[i].on ? sinf((V.time - AL[i].t0) * 8.0f) * 0.85f * fminf(1, (V.time - AL[i].t0) * 1.5f) : 0;
    door_at(s, 0.30f, 0.62f, &bx, &bz);
    float y = gv_ground(bx, bz), k = 0.95f;
    put(V.bellpost, P_BELL, bx, y, bz, k, k, k, V.yaw, rgb(1, 1, 1));
    put_q(V.bell, P_BELL++, bx + cosf(V.yaw) * GM_BELL_X * k, y + GM_BELL_Y * k, bz - sinf(V.yaw) * GM_BELL_X * k, t3_quat_from_euler((t3_euler){ 0, V.yaw, sw, T3_YXZ }), k, k, k, rgb(1, 1, 1));
  }
  if (AL[i].on && P_DOORWAY < DOGS && V.time - AL[i].t0 > 0.7f && V.time - AL[i].t0 < 6.0f) { /* the door stands open till they are all in, then it is shut */
    float bx, bz;
    door_at(s, 0.03f, 0, &bx, &bz);
    put(V.doorway, P_DOORWAY++, bx, gv_ground((float)s->tx + 0.5f, (float)s->tz + 0.5f), bz, 1, 1, 1, home_turn(s), rgb(1, 1, 1));
  }
  float since = !AL[i].on && AL[i].t1 > 0 ? V.time - AL[i].t1 : 0;
  if (room && since > 3.2f && since < 13) { /* it held: out they come, and hold on to each other */
    float ex = hx + (cx - hx) * 0.72f, ez = hz + (cz - hz) * 0.72f, ya = PI * 0.25f + 1.2f;
    for (int k = 0; k < 2; k++) {
      figure q = { ex + (k ? -0.055f : 0.055f) * sinf(ya), ez + (k ? -0.055f : 0.055f) * cosf(ya), k ? ya : ya + PI, -1, s->faction, CARRY_NONE, 0, k ? 0.96f : 1.0f, (uint32_t)(i * 131 + 91 + k * 40), true };
      q.hug = q.posed = true;
      person(&q);
    }
    if (kids > 1) { figure q = { ex + 0.30f * cosf(ya), ez - 0.30f * sinf(ya), ya - PI * 0.5f, -1, s->faction, CARRY_NONE, 0, 0.64f, (uint32_t)(i * 131 + 3), true }; q.scare = 0.5f + 0.4f * sinf(V.time * 5); person(&q); }
  }
  float dance = s->tier >= 3 && room && (calm || AL[i].on) ? fmodf(T, 96.0f) : 99, broke = AL[i].watch ? V.time - AL[i].w0 : AL[i].on ? V.time - AL[i].t0 : -1; /* now and then, all hands in a ring on the green */
  if (dance < 26) {
    float turn = 1.9f * sinf(dance * 0.48f) * 2.2f, spin = cosf(dance * 0.48f) >= 0 ? 1 : -1, in = 0.455f + 0.010f * sinf(dance * 2.6f);
    for (int k = 0; k < 7; k++) {
      /* (the children's arms are shorter, so they stand closer: every hand meets the next) */
      static const float AN[7] = { 0, 0.976f, 1.952f, 2.791f, 3.630f, 4.606f, 5.445f };
      float an = turn + AN[k];
      figure q = { cx + cosf(an) * in, cz + sinf(an) * in, atan2f(-cosf(an), -sinf(an)), spin * dance * 7.5f + (float)(k & 1) * 1.6f, s->faction, CARRY_NONE, 0, k == 3 || k == 6 ? 0.68f : 1.0f, (uint32_t)(i * 131 + 400 + k * 23), true };
      if (broke > 0.5f) { /* it breaks up: they run in */
        float ox, oz, dx, dz, l, go = (broke - 0.5f - 0.4f * hash2((int)q.id, 3)) * 1.8f;
        door_at(s, 0.12f, 0, &ox, &oz);
        dx = ox - q.x, dz = oz - q.z, l = sqrtf(dx * dx + dz * dz);
        if (go >= l) continue;
        if (go > 0) q.x += dx / l * go, q.z += dz / l * go, q.yaw = atan2f(dx, dz), q.step = go * PACE(q.s);
        else q.step = -1;
        person(&q);
        continue;
      }
      float way = fminf(1, fminf(dance, 26 - dance) / 3.5f); /* (out from the door to it, and home again) */
      if (way < 1) {
        float ox, oz, vx, vz, half = dance < 13 ? 1 : -1;
        door_at(s, 0.12f, 0, &ox, &oz);
        way = fmaxf(0, fminf(1, way * 1.5f - 0.07f * (float)k));
        if (way <= 0) continue;
        vx = (q.x - ox) * half, vz = (q.z - oz) * half, q.x = ox + (q.x - ox) * way, q.z = oz + (q.z - oz) * way;
        if (way < 1) { q.yaw = atan2f(vx, vz); person(&q); continue; }
      }
      q.lift = 0.04f * fabsf(sinf(dance * 5.2f)), q.join = q.posed = true;
      person(&q);
    }
    figure q = { cx - tx_ * 1.3f + cosf(a) * 0.5f, cz - tz_ * 1.3f + sinf(a) * 0.5f, atan2f(tx_, tz_), -1, s->faction, CARRY_NONE, 0, 1, (uint32_t)(i * 131 + 58), true }; /* one looks on, and claps */
    q.hold = fmodf(dance, 0.52f) < 0.26f;
    if (broke < 0.5f) person(&q);
  } else if (room && kids > 0) {
    bool tag = kids >= 3 || (kids == 2 && hash2(s->tx + (int)(T / 40.0f) * 5, s->tz) < 0.55f), fetch = kids != 2 || !tag;
    float al = V.time - AL[i].t0;
    /* a grown one leans by the green with a pipe, and looks on; at the alarm points, runs to the smallest and carries it in */
    float ax = cx + tx_ * 1.25f + cosf(a) * 0.2f, az = cz + tz_ * 1.25f + sinf(a) * 0.3f, kx = cx - tx_ * 0.2f, kz = cz - tz_ * 0.2f; /* (kx, kz: where the small one is when it starts) */
    figure pa = { ax, az, atan2f(cx - ax, cz - az), -1, s->faction, CARRY_NONE, 0, 1, (uint32_t)(i * 131 + 58), true };
    pa.pipe = calm;
    float ph = T * 0.42f, w = 4.0f * sinf(ph), dir = cosf(ph) >= 0 ? 1 : -1, pace = fabsf(cosf(ph)) * 1.68f, gx = cx - tx_ * (fetch ? 0.60f : 0), gz = cz - tz_ * (fetch ? 0.60f : 0);
    int ntag = tag ? (fetch ? 2 : kids) : 0;
    if (tag) kx = gx + cosf((w + 0.80f) * 1.1f) * 0.72f, kz = gz + sinf((w + 0.80f) * 1.7f) * 0.60f;
    float run = sqrtf((kx - ax) * (kx - ax) + (kz - az) * (kz - az)), reach = 1.1f + run / 2.0f, dx, dz;
    door_at(s, 0.12f, 0, &dx, &dz);
    float home = sqrtf((dx - kx) * (dx - kx) + (dz - kz) * (dz - kz));
    bool held = AL[i].on && al > reach;
    float ux_ = (dx - kx) / (home + 1e-3f), uz_ = (dz - kz) / (home + 1e-3f), go = (al - reach) * 1.75f;
    if (!AL[i].on) { if (calm || alarmed(s, i, &pa, 2, true, edge)) person(&pa); }
    else if (al < 1.1f) pa.yaw = atan2f(AL[i].ex - ax, AL[i].ez - az), pa.point = al > 0.4f, person(&pa);
    else if (!held) { float q = (al - 1.1f) / (reach - 1.1f); pa.yaw = atan2f(kx - ax, kz - az), pa.x = ax + (kx - ax) * q, pa.z = az + (kz - az) * q, pa.step = q * run * PACE(1), person(&pa); }
    else if (go < home) pa.x = kx + ux_ * go, pa.z = kz + uz_ * go, pa.yaw = atan2f(ux_, uz_), pa.step = go * PACE(1), pa.hold = true, person(&pa);
    /* tag: round and about on one wandering line, the one who is it behind; at each turn of it somebody is caught, and
     * they all run back the other way */
    for (int k = 0; k < ntag; k++) {
      float q = w + (float)k * 0.80f, vx = -sinf(q * 1.1f) * 1.05f * dir, vz = cosf(q * 1.7f) * 1.28f * dir;
      figure f = { gx + cosf(q * 1.1f) * 0.72f, gz + sinf(q * 1.7f) * 0.60f, atan2f(vx, vz), pace > 0.25f && !AL[i].watch ? now * 14.0f + (float)k : -1, s->faction, CARRY_NONE, 0, 0.64f, (uint32_t)(i * 131 + k * 29 + 3), true };
      bool it = dir > 0 ? k == 0 : k == ntag - 1;
      f.scare = pace < 0.5f && !it ? (0.5f - pace) * 2 : 0;
      if (k == 1 && AL[i].on) { /* the small one: it stands, and is fetched */
        if (held && go >= home) continue;
        f.step = -1, f.yaw = atan2f(AL[i].ex - f.x, AL[i].ez - f.z), f.scare = held ? 0 : al > 0.5f ? 0.7f : 0;
        if (held) f.x = kx + ux_ * (go + 0.13f), f.z = kz + uz_ * (go + 0.13f), f.yaw = atan2f(-ux_, -uz_), f.lift = 0.20f, f.posed = true;
      } else if (loose && !alarmed(s, i, &f, k, true, edge)) continue;
      person(&f);
    }
    if (fetch) {
      float u = fmodf(T, 7.0f);
      int c = (int)(T / 7.0f);
      float da = a + (hash2(c, s->tx) - 0.5f) * 0.9f, ux = cosf(da), uz = sinf(da), L = 1.7f + 0.4f * hash2(c, s->tz);
      float ox = cx + tx_ * 0.50f - ux * 0.8f, oz = cz + tz_ * 0.50f - uz * 0.8f, tx = ox + ux * L, tz = oz + uz * L;
      figure f = { ox, oz, atan2f(ux, uz), -1, s->faction, CARRY_NONE, 0, 0.68f, (uint32_t)(i * 131 + 7), true };
      f.scare = u < 0.5f ? u * 2 : u < 0.75f ? (0.75f - u) * 4 : u > 4.0f && u < 4.6f ? 0.6f : 0; /* the throw; the dog home again */
      if (!loose || alarmed(s, i, &f, 0, true, edge)) person(&f);
      /* the stick: in the hand, in the air, on the grass, in the dog's mouth */
      float dgx = ox + uz * 0.42f, dgz = oz - ux * 0.42f, dyaw = atan2f(ux, uz), hop = 0;
      float gone = u < 0.75f ? 0 : u < 2.3f ? (u - 0.75f) / 1.55f : u < 2.8f ? 1 : u < 4.6f ? 1 - (u - 2.8f) / 1.8f : 0;
      dgx += (tx - dgx) * gone, dgz += (tz - dgz) * gone;
      if (gone > 0 && gone < 1) hop = fabsf(sinf(now * 11.0f)) * 0.09f;
      if (u > 2.6f && u < 4.6f) dyaw += PI;
      if (dogs) {
        if (AL[i].on && al < 2.6f) { /* it barks at them */
          float y = atan2f(AL[i].ex - dgx, AL[i].ez - dgz);
          beast(V.dog, &P_DOG, DOGS, dgx, dgz, y, PERSON, al > 0.4f ? fmaxf(0, sinf(al * 13.0f)) * 0.07f : 0, rgb(1, 1, 1));
        } else if (AL[i].on) { /* then home with the rest */
          float l = sqrtf((dx - dgx) * (dx - dgx) + (dz - dgz) * (dz - dgz)), q = (al - 2.6f) * 2.6f;
          if (q < l) beast(V.dog, &P_DOG, DOGS, dgx + (dx - dgx) / l * q, dgz + (dz - dgz) / l * q, atan2f(dx - dgx, dz - dgz), PERSON, fabsf(sinf(al * 12.0f)) * 0.09f, rgb(1, 1, 1));
        } else if (calm) beast(V.dog, &P_DOG, DOGS, dgx, dgz, dyaw, PERSON, hop, rgb(1, 1, 1));
      }
      if (P_STICK < MAX_PEOPLE) {
        float sx, sy, sz, p = (u - 0.5f) / 0.9f;
        if (AL[i].on) sx = ox + ux * 0.25f, sz = oz + uz * 0.25f, sy = gv_ground(sx, sz) + fmaxf(0.03f, 0.35f - 1.2f * (al - 0.5f)); /* let fall, and left */
        else if (u < 0.5f || u > 4.7f) sx = ox + ux * 0.12f + uz * 0.1f, sz = oz + uz * 0.12f - ux * 0.1f, sy = gv_ground(ox, oz) + (u < 0.5f ? 0.50f : 0.18f);
        else if (p < 1) sx = ox + (tx - ox) * p, sz = oz + (tz - oz) * p, sy = gv_ground(sx, sz) + 0.5f * (1 - p) + 3.2f * p * (1 - p);
        else if (u < 2.6f) sx = tx, sz = tz, sy = gv_ground(tx, tz) + 0.03f;
        else sx = dgx + sinf(dyaw) * 0.22f, sz = dgz + cosf(dyaw) * 0.22f, sy = gv_ground(dgx, dgz) + 0.22f + hop;
        put_q(V.stick, P_STICK++, sx, sy, sz, t3_quat_from_euler((t3_euler){ 1.57f, p > 0 && p < 1 ? now * 14.0f : dyaw + 1.2f, p > 0 && p < 1 ? now * 9.0f : 0, T3_YXZ }), 1, 1, 1, rgb(1, 1, 1));
      }
    }
  }
  /* where a home lies by the sea, somebody stands on the shore with a rod, a pail beside them */
  if (s->tier >= 2 && calm) {
    static struct { int32_t born; float t, x, z, yaw; bool on; } SHORE[GS_MAX_SETTLE];
    if (SHORE[i].born != s->born || V.time > SHORE[i].t + 8 || V.time < SHORE[i].t) {
      SHORE[i].born = s->born, SHORE[i].t = V.time + hash2(i, 9), SHORE[i].on = false;
      for (int q = 0; q < 288 && !SHORE[i].on; q++) {
        float an = hash2(s->tx, s->tz * 3) * 6 + (float)(q % 24) / 24 * 2 * PI, d = 2.6f + 0.4f * (float)(q / 24), x = hx + cosf(an) * d, z = hz + sinf(an) * d, x2 = x + cosf(an) * 1.3f, z2 = z + sinf(an) * 1.3f;
        if (x2 < 3 || z2 < 3 || x2 > GS_W - 3 || z2 > GS_W - 3 || g->w[(int)z][(int)x] > 0.005f || g->occ[(int)z][(int)x] || g->w[(int)z2][(int)x2] < 0.25f) continue;
        float y = gv_ground(x, z); /* (on the level, at the first step up from the water) */
        if (y < GS_SEA * GV_UNIT + 0.1f || y > GV_UNIT * 1.1f || fabsf(gv_ground(x - 0.2f, z) - y) + fabsf(gv_ground(x + 0.2f, z) - y) + fabsf(gv_ground(x, z - 0.2f) - y) + fabsf(gv_ground(x, z + 0.2f) - y) > 0.05f) continue;
        float ux_ = cosf(an), uz_ = sinf(an); /* out to the very lip */
        for (int k = 0; k < 24 && gv_ground(x + ux_ * 0.18f, z + uz_ * 0.18f) > y - 0.03f; k++) x += ux_ * 0.06f, z += uz_ * 0.06f;
        if (g->w[(int)(z + uz_ * 0.95f)][(int)(x + ux_ * 0.95f)] < 0.12f) continue;
        SHORE[i].x = x, SHORE[i].z = z, SHORE[i].yaw = atan2f(cosf(an), sinf(an)), SHORE[i].on = true;
      }
    }
    if (SHORE[i].on) {
      float yw = SHORE[i].yaw, sy = sinf(yw), cy = cosf(yw), cast = fmodf(T, 9.0f), dip = cast < 0.8f ? sinf(cast / 0.8f * PI) * 0.7f : 0.04f * sinf(T * 1.3f), y = gv_ground(SHORE[i].x, SHORE[i].z);
      figure q = { SHORE[i].x, SHORE[i].z, yw, -1, s->faction, CARRY_NONE, 0, 1, (uint32_t)(i * 131 + 500), true };
      q.point = q.posed = true;
      person(&q);
      float pt = 0.95f - dip, bx = q.x + sy * 0.17f + cy * 0.08f, bz = q.z + cy * 0.17f - sy * 0.08f;
      put_q(V.stick, P_STICK++, bx + sy * sinf(pt) * 0.42f, y + 0.40f + cosf(pt) * 0.42f, bz + cy * sinf(pt) * 0.42f, t3_quat_multiply(t3_quat_from_euler((t3_euler){ 0, yw, 0, 0 }), t3_quat_from_euler((t3_euler){ pt, 0, 0, 0 })), 0.7f, 5.4f, 0.7f, rgb(1.3f, 1.2f, 1.0f));
      { /* the line down to the water, and its float */
        float tx = bx + sy * sinf(pt) * 0.84f, tz = bz + cy * sinf(pt) * 0.84f, ty = y + 0.40f + cosf(pt) * 0.84f, wy = GS_SEA * GV_UNIT, bob = cast < 0.8f ? 0.5f * sinf(cast / 0.8f * PI) : 0.012f * sinf(T * 2.3f), ln = ty - wy - bob;
        if (ln > 0.05f) put(V.stick, P_STICK++, tx, wy + bob + ln * 0.5f, tz, 0.16f, ln / 0.18f, 0.16f, 0, rgb(2.4f, 2.6f, 3.0f));
        put(V.stick, P_STICK++, tx, wy + bob + 0.02f, tz, 2.4f, 0.45f, 2.4f, 0, rgb(3.0f, 0.35f, 0.3f));
      }
      if (P_BUCKET < MAX_PEOPLE) put(V.bucket, P_BUCKET++, q.x + cy * 0.3f, gv_ground(q.x + cy * 0.3f, q.z - sy * 0.3f), q.z - sy * 0.3f, 0.6f, 0.6f, 0.6f, 0, rgb(1, 1, 1));
      static float next;
      if (cast > 0.9f && cast < 1.2f && V.time > next && near_view(q.x, q.z, 18)) next = V.time + 0.6f, add_ring(bx + sy * sinf(0.95f) * 0.84f, GS_SEA * GV_UNIT + 0.03f, bz + cy * sinf(0.95f) * 0.84f, 0.35f, 1.6f, rgb(0.28f, 0.32f, 0.33f));
    }
  }
  /* hens pecking about the yard; sheep grazing past the fields, with a shepherd */
  if (s->tier >= 2 && s->tier <= 4)
    for (int k = 0; k < 4; k++) {
      float q = (float)k * 1.9f + hash2(s->tx, k) * 6, st = floorf(T * 0.4f + (float)k * 0.37f), m = T * 0.4f + (float)k * 0.37f - st;
      float ra = q + hash2((int)st, k) * 1.2f, rb = q + hash2((int)st + 1, k) * 1.2f, rr = edge + 0.35f + 0.35f * hash2(k, s->tz), an = ra + (rb - ra) * fminf(1, m * 3);
      float x = hx + cosf(an) * rr, z = hz + sinf(an) * rr;
      if (AL[i].on && V.time - AL[i].t0 > 1.2f) break;
      beast(V.hen, &P_HEN, SHEEP, x, z, (m < 0.33f ? an + (rb > ra ? 0 : PI) : q * 3 + floorf(T)), PERSON * 0.9f, m > 0.4f ? 0 : 0.01f, rgb(0.8f + 0.4f * hash2(k, 3), 0.8f + 0.4f * hash2(k, 3), 0.8f + 0.4f * hash2(k, 5)));
    }
  if (s->tier >= 2 && hash2(s->tx * 9, s->tz * 2) < 0.4f) {
    float fa = hash2(s->tz * 5, s->tx) * 2 * PI, fx = hx + cosf(fa) * 4.2f, fz = hz + sinf(fa) * 4.2f;
    for (int k = 0; k < 7; k++) {
      float x = fx + (hash2(k, s->tx) - 0.5f) * 2.4f + sinf(T * 0.07f + (float)k * 2) * 0.4f, z = fz + (hash2(s->tz, k) - 0.5f) * 2.4f + cosf(T * 0.06f + (float)k) * 0.4f;
      { /* (a new home's come out from it on their own feet) */
        float dx = x - hx, dz = z - hz, l = sqrtf(dx * dx + dz * dz), go = edge + (float)((int32_t)g->tick - s->born) / GS_TPS * 0.8f - 2.0f - 0.5f * (float)k;
        if (go < edge) continue;
        if (go < l) { x = hx + dx / l * go, z = hz + dz / l * go; if (x > 2 && z > 2 && x < GS_W - 2 && z < GS_W - 2 && g->w[(int)z][(int)x] < 0.01f) beast(V.sheep, &P_SHEEP, SHEEP, x, z, atan2f(dx, dz), PERSON * (k == 6 ? 0.62f : 0.95f), fabsf(sinf(go * 9)) * 0.03f, rgb(1, 1, 1)); continue; }
      }
      if (x < 2 || z < 2 || x > GS_W - 2 || z > GS_W - 2 || g->w[(int)z][(int)x] > 0.01f || g->occ[(int)z][(int)x]) continue;
      if (x > 2 && z > 2 && x < GS_W - 2 && z < GS_W - 2 && (g->mire[(int)z][(int)x] || g->rock[(int)z][(int)x])) continue;
      beast(V.sheep, &P_SHEEP, SHEEP, x, z, (float)k * 2.1f + sinf(T * 0.11f + (float)k) * 0.8f, PERSON * (k == 6 ? 0.62f : 0.95f), 0, rgb(1, 1, 1));
    }
    figure f = { fx + 1.5f, fz - 0.3f, fa + 2.2f, -1, s->faction, CARRY_SPEAR, 0, 1, (uint32_t)(i * 131 + 77), true };
    f.carry = CARRY_HOE;
    if (AL[i].watch) watching(i, &f);
    if (f.x > 2 && f.z > 2 && f.x < GS_W - 2 && f.z < GS_W - 2 && g->w[(int)f.z][(int)f.x] < 0.01f && (!(AL[i].on || !calm) || alarmed(s, i, &f, 3, false, edge))) person(&f);
  }
}

/* every pose there is, held still in rows by the cursor, from four sides (a debug command's: for a close look) */
static int POSES;
static float POSE_X, POSE_Z;
static void frame_poses(void) {
  uint32_t lo = 0, hi = 0, kid = 3;
  for (uint32_t id = 1; id < 400; id++) {
    if (hash2((int)id, 23) < hash2((int)lo, 23)) lo = id;
    if (hash2((int)id, 23) > hash2((int)hi, 23)) hi = id;
  }
  if (POSES == 2) { /* the few with something in their arms, or somebody */
    static const figure F[12] = { { .step = 1.2f, .carry = CARRY_SPEAR }, { .step = -1, .carry = CARRY_SPEAR }, { .step = -1, .carry = CARRY_SPEAR, .work = 2, .pose = 0.6f }, { .step = 1.2f, .carry = CARRY_HOE }, { .step = -1, .carry = CARRY_HOE, .work = 1, .pose = 0.8f }, { .step = 1.2f, .carry = CARRY_BUCKET },
      { .step = 1.2f, .carry = CARRY_SHEAF }, { .step = -1, .mourn = true, .kneel = true, .hold = true }, { .step = -1, .mourn = true, .kneel = true }, { .step = -1, .mourn = true }, { .step = -1, .join = true }, { .step = 1.2f } };
    for (int k = 0; k < 12; k++) {
      figure f = F[k];
      float u = ((float)(k % 6) - 2.5f) * 0.72f, w = ((float)(k / 6) - 0.5f) * 1.25f;
      f.x = POSE_X + cosf(V.yaw) * u + sinf(V.yaw) * w, f.z = POSE_Z - sinf(V.yaw) * u + cosf(V.yaw) * w, f.yaw = V.yaw + 0.55f, f.s = 1, f.id = 12 + (uint32_t)k * 13, f.home = k % 2, f.posed = true;
      person(&f);
    }
    return;
  }
  const float H = PI * 0.5f;
  const struct { float step; int carry, work; float pose; uint32_t id; float s; } P[] = {
    { 0, 0, 0, 0, 12, 1 }, { H, 0, 0, 0, 25, 1 }, { 2 * H, 0, 0, 0, 33, 1 }, { 3 * H, 0, 0, 0, 47, 1 }, { -1, CARRY_HOE, 1, -H, 58, 1 }, { -1, CARRY_HOE, 1, H, 61, 1 }, { -1, CARRY_SPEAR, 2, H, 70, 1 }, { -1, CARRY_SPEAR, 2, -H, 83, 1 },
    { -1, 0, 3, 0, 94, 1 }, { H, CARRY_SPEAR, 0, 0, 101, 1 }, { H, CARRY_HOE, 0, 0, 117, 1 }, { H, CARRY_SHEAF, 0, 0, 129, 1 }, { H, CARRY_PACK, 0, 0, 130, 1 }, { H, CARRY_BUCKET, 0, 0, 148, 1 },
    { -1, CARRY_HOE, 1, H, lo, 1 }, { -1, CARRY_HOE, 1, H, hi, 1 }, { H, 0, 0, 0, kid, 0.68f }, { -1, 0, 0, 0, 160, 1 }, { -1, CARRY_HOE, 1, 0, 171, 1 }, { -1, CARRY_FORK, 0, 0, 182, 1 }, { -1, CARRY_FORK, 2, H, 193, 1 } };
  float cy = cosf(V.yaw), sy = sinf(V.yaw);
  for (int row = 0; row < 4; row++)
    for (int k = 0; k < (int)(sizeof P / sizeof P[0]); k++) {
      float u = ((float)(k % 11) - 5) * 0.80f, w = ((float)(row * 2 + k / 11) - 3.5f) * 1.15f;
      person(&(figure){ POSE_X + cy * u + sy * w, POSE_Z - sy * u + cy * w, V.yaw + (float)row * H, P[k].step, 0, P[k].carry, P[k].work, P[k].s, P[k].id, k % 2, true, P[k].pose });
    }
}
void gv_poses(int on, float x, float z) { POSES = on, POSE_X = x, POSE_Z = z; }
static float ZOOM = 1;
void gv_zoom(float z) { ZOOM = z > 0.05f ? z : 1; }
static void frame_villagers(const gs_world *g) {
  /* the tiles of a home's square, the outer ring first */
  static int8_t RING[24][2];
  if (!RING[0][0] && !RING[0][1]) {
    int k = 0;
    for (int rr = 2; rr >= 1; rr--)
      for (int dz = -2; dz <= 2; dz++)
        for (int dx = -2; dx <= 2; dx++)
          if ((abs(dx) > abs(dz) ? abs(dx) : abs(dz)) == rr) RING[k][0] = (int8_t)dx, RING[k][1] = (int8_t)dz, k++;
  }
  V.c_villagers = 0;
  if (POSES) frame_poses();
  for (int i = 0; i < g->nst && !POSES; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive || s->pop <= 0 || g->phase == GS_CLASH || (AL[i].taken > 0 && V.time - AL[i].taken < 12)) {
      if (s->alive && Z < 1.4f && near_view((float)s->tx, (float)s->tz, VIEW_R - 5) && AL[i].taken > 0 && V.time - AL[i].taken < 12) home_scene(g, i, gm_home_half(s->tier) * HOME_S + 0.12f, 0);
      continue;
    }
    float hx = (float)s->tx + 0.5f, hz = (float)s->tz + 0.5f;
    if (!near_view(hx, hz, VIEW_R - 5)) continue;
    int n = villagers_of(s), own = 0;
    for (int q = 0; q < 24; q++) {
      int fx = s->tx + RING[q][0], fz = s->tz + RING[q][1];
      if (fx > 0 && fz > 0 && fx < GS_W && fz < GS_W && g->claim[fz][fx] == i + 1) own++;
    }
    if (n > 4 + own) n = 4 + own; /* (no more than it has room for: they would stand in a knot) */
    float edge = gm_home_half(s->tier) * HOME_S + 0.12f;
    for (int m = 0; m < n; m++) {
      uint32_t id = (uint32_t)(i * 131 + m * 17 + s->tx * 7);
      bool child = false; /* (the children are home_scene's) */
      float period = child ? 9.0f : 17.0f + (float)(id % 9), now = clock_of(i), T = now / period + hash2((int)id, 3), cyc = floorf(T), u = T - cyc;
      int c = (int)cyc & 1023, to = -1;
      float tx = hx, tz = hz;
      bool field = false;
      /* this round's errand: over to another home along the path, a field of the home's own, or the yard */
      if (!child && hash2((int)id + 5, c) < 0.40f) to = LINK[i].to[(id + (uint32_t)c) & 1];
      if (to >= 0 && (to >= g->nst || !g->st[to].alive)) to = -1;
      for (int k = 0; k < 10 && to < 0 && !field && !child; k++) {
        int q = (m * 7 + c * 11 + k * 5) % 24, fx = s->tx + RING[q][0], fz = s->tz + RING[q][1];
        if (fx < 1 || fz < 1 || fx >= GS_W - 1 || fz >= GS_W - 1 || g->claim[fz][fx] != i + 1) continue;
        tx = (float)fx + 0.25f + 0.5f * hash2((int)id, k), tz = (float)fz + 0.25f + 0.5f * hash2(k, (int)id);
        field = crop_of(g, fx, fz) > 0 && (fabsf(tx - hx) > edge || fabsf(tz - hz) > edge); /* (nobody hoes a lawn; */ /* (not in under the walls) */
      }
      figure f = { hx, hz, 0, -1, s->faction, CARRY_NONE, 0, child ? 0.68f : 1.0f, id, true };
      float stride = V.time * (child ? 13.0f : 9.0f) + (float)(id % 97);
      if (to >= 0) {
        const gs_settle *o = &g->st[to];
        float l = sqrtf((float)((o->tx - s->tx) * (o->tx - s->tx) + (o->tz - s->tz) * (o->tz - s->tz))), t0 = fminf(0.45f, (edge + 0.1f) / l), t1 = 1 - fminf(0.47f, (gm_home_half(o->tier) * HOME_S + 0.25f + 1.1f * hash2((int)id, 71)) / l);
        t0 = fminf(t0 + 0.5f * hash2((int)id, 73) / l, 0.45f); /* (not all at one door) */
        float t, dir = 1;
        if (u < 0.44f) t = t0 + (t1 - t0) * (u / 0.44f);
        else if (u < 0.52f) t = t1, dir = 0;
        else if (u < 0.96f) t = t1 - (t1 - t0) * ((u - 0.52f) / 0.44f), dir = -1;
        else continue; /* indoors */
        float ax, az, bx, bz;
        path_at(g, i, to, t, &ax, &az), path_at(g, i, to, t + 0.02f, &bx, &bz);
        float dx = bx - ax, dz = bz - az, dl = sqrtf(dx * dx + dz * dz) + 1e-6f, side = (dir < 0 ? -1.0f : 1.0f) * (0.14f + 0.36f * hash2((int)id, 79));
        f.x = ax - dz / dl * side, f.z = az + dx / dl * side;
        f.yaw = dir == 0 ? atan2f(dx, dz) : atan2f(dx * dir, dz * dir), f.step = dir == 0 ? -1 : t * l * PACE(1) + (float)(id % 97);
        f.carry = id % 3 == 0 ? CARRY_BUCKET : dir < 0 && id % 3 == 1 ? CARRY_SHEAF : id % 3 == 2 ? CARRY_PACK : CARRY_NONE;
      } else {
        if (!field) { /* the yard (a child runs rings round it) */
          float a = hash2((int)id, c + 9) * 2 * PI + (child ? u * 5.0f : 0), rr = edge * 1.2f + 0.30f + 1.3f * hash2(c, (int)id);
          if (child) {
            f.x = hx + cosf(a) * rr, f.z = hz + sinf(a) * rr, f.yaw = atan2f(-sinf(a), cosf(a)), f.step = stride;
            goto out;
          }
          tx = hx + cosf(a) * rr, tz = hz + sinf(a) * rr;
        }
        float dx = tx - hx, dz = tz - hz, d = sqrtf(dx * dx + dz * dz);
        if (d < 0.01f) continue;
        dx /= d, dz /= d;
        float start = fminf(edge / fmaxf(fabsf(dx), fabsf(dz)), d), run = d - start; /* from the wall on that side */
        float out = fminf(0.42f, fmaxf(0.03f, run / (1.1f * period))), at; /* the share of the round its walk takes */
        if (u < out) at = start + run * (u / out), f.yaw = atan2f(dx, dz), f.step = at * PACE(1) + 7, f.carry = field ? CARRY_HOE : CARRY_NONE;
        else if (u < 0.97f - out) at = d, f.yaw = hash2((int)id, c + 4) * 6.28f, f.carry = field ? CARRY_HOE : CARRY_NONE, f.work = field ? 1 : 0;
        else if (u < 0.97f) at = d - run * ((u - 0.97f + out) / out), f.yaw = atan2f(-dx, -dz), f.step = at * PACE(1) + 7, f.carry = field ? CARRY_SHEAF : CARRY_NONE;
        else continue;
        f.x = hx + dx * at, f.z = hz + dz * at;
      }
    out:
      f.pipe = m == 1 && s->tier >= 2 && id % 3 != 0;
      if (AL[i].watch) watching(i, &f);
      if ((AL[i].on || (AL[i].t1 > 0 && V.time - AL[i].t1 < 10)) && !alarmed(s, i, &f, m, false, edge)) continue;
      if (f.x < 1 || f.z < 1 || f.x > GS_W - 1 || f.z > GS_W - 1 || g->w[(int)f.z][(int)f.x] >= GS_WET) continue;
      person(&f);
      V.c_villagers++;
    }
    if (Z < 1.4f) mending(g, i, edge);
    if (s->sink > 60) /* some of them were not quick enough */
      for (int q = 0; q < 5; q++) {
        float a = hash2(i * 7, q) * 2 * PI, rr = edge + 0.35f + 0.8f * hash2(q, i), x = hx + cosf(a) * rr, z = hz + sinf(a) * rr, k = fmodf((float)s->sink / GS_TPS * 0.16f + hash2(q * 3, i), 1.0f);
        if (x < 2 || z < 2 || x > GS_W - 2 || z > GS_W - 2 || !g->mire[(int)z][(int)x]) continue;
        person(&(figure){ x, z, a + PI, -1, s->faction, CARRY_NONE, 0, q == 4 ? 0.68f : 1.0f, (uint32_t)(i * 131 + q * 17 + 900), true, true, V.time * 3 + (float)q, .scare = 1, .lift = -0.12f - 0.46f * k });
      }
    if (Z < 1.4f) home_scene(g, i, edge, s->tier >= 2 ? (n >= 9 ? 3 : n >= 4 ? 2 : n >= 2 ? 1 : 0) : 0);
  }
  /* where a family's home fell: a stone, and somebody who still comes to it */
  int ng = 0;
  for (int k = 0; k < NGRAVE; k++) {
    if (!near_view(GRAVE[k].x, GRAVE[k].z, VIEW_R - 4)) continue;
    grave_keep(g, k);
    int gx = (int)GRAVE[k].x, gz = (int)GRAVE[k].z;
    if (g->w[gz][gx] > 0.02f || g->occ[gz][gx] || V.time < GRAVE[k].t || over(V.RC, GRAVE[k].x, GRAVE[k].z) > 0 || (g->rock[gz][gx] == 2 && g->lava[gz][gx] > 0)) continue;
    put(V.grave, ng++, GRAVE[k].x, gv_ground(GRAVE[k].x, GRAVE[k].z), GRAVE[k].z, 0.75f, 0.75f, 0.75f, GRAVE[k].yaw, rgb(1, 1, 1));
    float age = V.time - GRAVE[k].t;
    if (age > 6 && age < 150 && MOOD < 0.3f) {
      figure f = { GRAVE[k].x + sinf(GRAVE[k].yaw) * 0.75f, GRAVE[k].z + cosf(GRAVE[k].yaw) * 0.75f, GRAVE[k].yaw + PI, -1, GRAVE[k].faction, CARRY_NONE, 0, 1, (uint32_t)(k * 53 + 11), true };
      f.mourn = true;
      person(&f);
      for (int q = 0; q < 2; q++) { /* and whoever else is left of them, holding on to each other */
        figure o = f;
        o.x += (q ? 0.42f : -0.42f) * cosf(f.yaw), o.z += (q ? -0.42f : 0.42f) * sinf(f.yaw), o.id += 7 + (uint32_t)q * 5, o.s = q ? 0.68f : 1.0f, o.yaw += q ? 0.35f : -0.35f, o.hold = true;
        person(&o);
      }
      beast(V.dog, &P_DOG, DOGS, f.x + 0.5f, f.z + 0.1f, GRAVE[k].yaw + PI, PERSON, 0, rgb(1, 1, 1));
    }
  }
  V.grave->count = ng, upload(V.grave);
  for (int k = 0; k < FLIGHTS; k++) { /* one with a child in its arms, two more at its heels, and one who looks back */
    float age = V.time - FLED[k].t;
    if (FLED[k].t <= 0 || age < 0 || age > 13) continue;
    float lx = -FLED[k].uz, lz = FLED[k].ux, yaw = atan2f(FLED[k].ux, FLED[k].uz);
    for (int m = 0; m < 5; m++) {
      static const float SIDE[5] = { 0, 0.55f, -0.50f, -0.95f, 0 }, LATE[5] = { 0.2f, 0.5f, 0.75f, 1.0f, 0.2f };
      bool child = m == 1 || m == 2 || m == 4;
      float go = age - LATE[m], back = m == 3 && fmodf(age, 3.4f) > 2.7f ? 1 : 0;
      if (go < 0) continue;
      float d = 1.2f + go * (m == 3 ? 1.75f : 1.9f) + (m == 4 ? 0.14f : 0), w = SIDE[m] * (1 + 0.05f * go) + 0.10f * sinf(go * 1.3f + (float)m);
      figure q = { FLED[k].x + FLED[k].ux * d + lx * w, FLED[k].z + FLED[k].uz * d + lz * w, yaw + back * 2.6f, go * 1.9f * PACE(child ? 0.66f : 1), FLED[k].faction, CARRY_NONE, 0, child ? 0.66f : 1.0f, FLED[k].id + (uint32_t)m * 29, true };
      if (q.x < 2 || q.z < 2 || q.x > GS_W - 2 || q.z > GS_W - 2 || g->w[(int)q.z][(int)q.x] > GS_WET) continue;
      if (m == 0) q.hold = true;
      if (m == 4) q.lift = 0.20f, q.posed = true, q.step = -1, q.yaw = yaw + PI;
      if (m == 1 || m == 2) q.scare = 0.35f + 0.35f * sinf(age * 2 + (float)m);
      person(&q);
    }
  }
  /* what the fallen left lying: a cap, for a while */
  for (int k = 0; k < NLEFT; k++)
    if (V.time - LEFT[k].t < 90 && near_view(LEFT[k].x, LEFT[k].z, 18) && P_HAIR[3] < MAX_PEOPLE) put_q(V.hair[3], P_HAIR[3]++, LEFT[k].x, gv_ground(LEFT[k].x, LEFT[k].z) - 0.50f, LEFT[k].z, t3_quat_from_euler((t3_euler){ 0, LEFT[k].yaw, 0, 0 }), PERSON, PERSON, PERSON, rgb(1, 1, 1));
  V.tail->count = P_DOG, upload(V.tail);
  V.ladder->count = V.planks->count = P_LADDER, V.patch->count = P_PATCH, upload(V.ladder), upload(V.planks), upload(V.patch);
  V.bell->count = V.bellpost->count = P_BELL, V.doorway->count = P_DOORWAY, upload(V.bell), upload(V.bellpost), upload(V.doorway);
  V.dog->count = P_DOG, V.sheep->count = P_SHEEP, V.hen->count = P_HEN, V.stick->count = P_STICK, V.fork->count = P_FORK;
  upload(V.dog), upload(V.sheep), upload(V.hen), upload(V.stick), upload(V.fork);
  V.armour->count = V.cape->count = V.blade->count = P_HERO;
  upload(V.armour), upload(V.cape), upload(V.blade);
  V.body->count = P_BLUE, V.smock->count = P_SMOCK, V.sash->count = P_SASH, V.gown->count = P_GOWN, V.head->count = P_N, V.arms->count = V.sleeve->count = V.legs->count = V.shins->count = P_N * 2, V.spear->count = P_SPEAR, V.hoe->count = P_HOE, V.sheaf->count = P_SHEAF, V.pack->count = P_PACK, V.bucket->count = P_BUCKET;
  for (int i = 0; i < 14; i++) FOLK[i].im->mesh.geometry = i == 5 && P_N > 260 && Z <= 0.75f ? CROWD_HEAD : FOLK[i].geo[Z > 1.3f ? 2 : Z > 0.75f || P_N > 260];
  V.blob->count = P_N, upload(V.blob);
  upload(V.body), upload(V.smock), upload(V.gown), upload(V.sash), upload(V.head), upload(V.arms), upload(V.sleeve), upload(V.legs), upload(V.shins), upload(V.spear), upload(V.hoe), upload(V.sheaf), upload(V.pack), upload(V.bucket);
  for (int k = 0; k < 5; k++) V.hair[k]->count = P_HAIR[k], upload(V.hair[k]);
}

/* ── the rest of the life of it: gulls, boats, fish ──────────────────── */
static bool open_sea(const gs_world *g, float x, float z) {
  int tx = (int)x, tz = (int)z;
  if (tx < 2 || tz < 2 || tx >= GS_W - 2 || tz >= GS_W - 2) return false;
  float w = g->w[tz][tx];
  return w > 1.3f && fabsf(g->gr[tz][tx] + w - GS_SEA) < 0.1f;
}
static void frame_life(const gs_world *g, float dt) {
  /* gulls: a few, wheeling wide over wherever the view has been */
  static float ax, az;
  float vx = V.at[0] + OFF, vz = V.at[2] + OFF;
  if (V.first) ax = vx, az = vz;
  ax += (vx - ax) * fminf(1, dt * 0.12f), az += (vz - az) * fminf(1, dt * 0.12f);
  int n = 0;
  for (int i = 0; i < 6; i++) {
    float r = 8.0f + 2.1f * (float)i, w = (i & 1 ? 1.0f : -1.0f) * (0.16f + 0.02f * (float)(i % 3)), a = V.time * w + (float)i * 1.7f;
    float x = ax + cosf(a) * r + sinf(V.time * 0.11f + (float)i) * 3, z = az + sinf(a) * r, y = V.cam_y + 4.6f + 0.5f * (float)(i % 4) + sinf(V.time * 0.5f + (float)i) * 0.3f;
    float yaw = w > 0 ? atan2f(-sinf(a), cosf(a)) : atan2f(sinf(a), -cosf(a)), bank = w > 0 ? 0.35f : -0.35f;
    float glide = sinf(V.time * 0.7f + (float)i * 2.1f), flap = (glide > 0.1f ? sinf(V.time * 9.0f + (float)i) * 0.55f * fminf(1, (glide - 0.1f) * 3) : 0) + 0.12f;
    t3_quat q = t3_quat_multiply(t3_quat_from_euler((t3_euler){ 0, yaw, 0, 0 }), t3_quat_from_euler((t3_euler){ 0, 0, bank, 0 }));
    put_q(V.gull, n, x, y, z, q, 1, 1, 1, rgb(1, 1, 1));
    put_q(V.wing, n * 2, x, y + 0.03f, z, t3_quat_multiply(q, t3_quat_from_euler((t3_euler){ 0, 0, flap, 0 })), 1, 1, 1, rgb(1, 1, 1));
    put_q(V.wing, n * 2 + 1, x, y + 0.03f, z, t3_quat_multiply(q, t3_quat_from_euler((t3_euler){ 0, PI, -flap, T3_YXZ })), 1, 1, 1, rgb(1, 1, 1));
    n++;
  }
  V.gull->count = n, V.wing->count = n * 2;
  if (Z < 0.6f) V.gull->count = V.wing->count = 0; /* (not close to: they are drawn for the distance) */
  upload(V.gull), upload(V.wing);
  /* boats: each keeps to the open sea, turning from the shore; one that drifts far from the view comes back into it */
  static struct { float x, z, yaw, s; bool on; } B[4];
  int nb = 0;
  for (int i = 0; i < 4; i++) {
    float dx = B[i].x - vx, dz = B[i].z - vz;
    if (V.first || !B[i].on || dx * dx + dz * dz > 34 * 34) {
      B[i].on = false;
      for (int k = 0; k < 6 && !B[i].on; k++) {
        float a = frand() * 2 * PI, r = V.first ? 6 + frand() * 18 : 24 + frand() * 8, x = vx + cosf(a) * r, z = vz + sinf(a) * r;
        if (open_sea(g, x, z) && open_sea(g, x + 2.5f, z) && open_sea(g, x - 2.5f, z) && open_sea(g, x, z + 2.5f) && open_sea(g, x, z - 2.5f)) B[i].x = x, B[i].z = z, B[i].yaw = frand() * 2 * PI, B[i].s = V.first ? 1 : 0.02f, B[i].on = true;
      }
    }
    if (!B[i].on) continue;
    /* where the sea has gone from under one, it runs off with the water, upright, and is gone */
    int btx = clampi((int)B[i].x, 0, GS_W - 1), btz = clampi((int)B[i].z, 0, GS_W - 1);
    bool aground = g->w[btz][btx] < 0.55f;
    B[i].s = fmaxf(0, fminf(1, B[i].s + (aground ? -1.3f : 0.8f) * dt));
    if (B[i].s <= 0) { B[i].on = false; continue; }
    if (aground) {
      float ox = B[i].x - GS_MID, oz = B[i].z - GS_MID, ol = sqrtf(ox * ox + oz * oz) + 0.01f;
      if (g->phase == GS_RISING || g->phase == GS_OMEN) B[i].x += ox / ol * 2.5f * dt, B[i].z += oz / ol * 2.5f * dt;
    }
    float fx = sinf(B[i].yaw), fz = cosf(B[i].yaw);
    bool ahead = open_sea(g, B[i].x + fx * 3.2f, B[i].z + fz * 3.2f), left = open_sea(g, B[i].x + sinf(B[i].yaw + 0.7f) * 3.2f, B[i].z + cosf(B[i].yaw + 0.7f) * 3.2f);
    if (!ahead) B[i].yaw += (left ? 0.7f : -0.7f) * dt;
    else {
      B[i].yaw += sinf(V.time * 0.1f + (float)i * 2) * 0.05f * dt;
      if (open_sea(g, B[i].x + fx, B[i].z + fz)) B[i].x += fx * 0.45f * dt, B[i].z += fz * 0.45f * dt;
    }
    t3_quat q = t3_quat_from_euler((t3_euler){ sinf(V.time * 0.9f + (float)i) * 0.05f, B[i].yaw, sinf(V.time * 1.2f + (float)i * 2) * 0.07f, T3_YXZ });
    put_q(V.boat, nb++, B[i].x, fmaxf(g->sea * GV_UNIT, gv_ground(B[i].x, B[i].z)) + 0.03f * sinf(V.time * 1.1f + (float)i), B[i].z, q, 1.1f * B[i].s, 1.1f * B[i].s, 1.1f * B[i].s, rgb(1, 1, 1));
    if (!aground && frand() < dt * 1.2f) add_ring(B[i].x - fx * 0.5f, GS_SEA * GV_UNIT + 0.03f, B[i].z - fz * 0.5f, 0.6f, 2.2f, rgb(0.20f, 0.24f, 0.25f)); /* its wake */
  }
  V.boat->count = nb, upload(V.boat);
  /* a fish jumps, now and then */
  static float jump;
  if ((jump -= dt) < 0) {
    jump = 2.5f + frand() * 4;
    float a = frand() * 2 * PI, r = 3 + frand() * 14, x = vx + cosf(a) * r, z = vz + sinf(a) * r, y = GS_SEA * GV_UNIT;
    if (open_sea(g, x, z)) {
      float da = frand() * 2 * PI;
      for (int k = 0; k < 3; k++) add_puff(x - cosf(da) * 0.06f * (float)k, y + 0.02f * (float)(3 - k), z - sinf(da) * 0.06f * (float)k, cosf(da) * 0.9f, 2.5f, sinf(da) * 0.9f, 0.9f, 0.15f - 0.03f * (float)k, rgb(0.55f, 0.62f, 0.70f), false);
      add_ring(x, y + 0.03f, z, 0.7f, 1.3f, rgb(0.5f, 0.55f, 0.55f));
      add_ring(x + cosf(da) * 0.8f, y + 0.03f, z + sinf(da) * 0.8f, 0.8f, 2.0f, rgb(0.4f, 0.45f, 0.45f));
    }
  }
}

/* ── settlements ─────────────────────────────────────────────────────── */
/* the homes just lost, as they go: breaking up into broken ground, going under, burned to the walls */
#define WRECKS 24
static struct { float x, y, z, ry, t; uint8_t tier, kind, why, faction; } WRECK[WRECKS];
static int NWRECK;
static t3_instanced_mesh *TOWER[2]; /* a citadel's corner towers, as they fall: the stone, the cap */
static int NTOWER;
static void wrecked(const gs_settle *s, int why) {
  if (NWRECK >= WRECKS) memmove(WRECK, WRECK + 1, sizeof WRECK[0] * (WRECKS - 1)), NWRECK--;
  float x = (float)s->tx + 0.5f, z = (float)s->tz + 0.5f;
  if (!near_view(x, z, VIEW_R)) return;
  WRECK[NWRECK].x = x, WRECK[NWRECK].z = z, WRECK[NWRECK].y = gv_ground(x, z) - (why == 3 ? fx_sink(s, MAST[s->tier][kind_of(s)][1]) : 0), WRECK[NWRECK].ry = home_turn(s), WRECK[NWRECK].t = 0;
  WRECK[NWRECK].tier = s->tier, WRECK[NWRECK].kind = (uint8_t)kind_of(s), WRECK[NWRECK].why = (uint8_t)why, WRECK[NWRECK].faction = s->faction, NWRECK++;
}
/* its corner towers lean out and go over, one after another, and break */
static void towers(float x, float z, float ry, float g, float t, float dt) {
  for (int q = 0; q < 4; q++) {
    float u = t - 0.25f - 0.28f * (float)q, a0 = PI * 0.25f + (float)q * PI * 0.5f + ry, c = cosf(a0), s = sinf(a0), th = u < 0 ? 0.03f * sinf(t * 30) : fminf(1.5f, 0.10f + u * u * 1.15f);
    float px = x + c * 1.62f, pz = z + s * 1.62f;
    if (u > 1.12f) {
      if (u - dt <= 1.12f) /* it strikes the ground */
        for (int k = 0; k < 9; k++) { float r = 0.4f + (float)k * 0.28f; fx_rubble(px + c * r, pz + s * r, 0.3f), fx_dust(px + c * r, pz + s * r, 0.1f, 1.2f); }
      continue;
    }
    if (NTOWER >= 64) continue;
    t3_quat tip = t3_quat_from_euler((t3_euler){ th * s, 0, -th * c, 0 });
    put_q(TOWER[0], NTOWER, px, g, pz, tip, HOME_S, SC.homey, HOME_S, rgb(1, 0.97f, 0.9f)), put_q(TOWER[1], NTOWER++, px, g, pz, tip, HOME_S, SC.homey, HOME_S, rgb(1, 1, 1));
  }
}
static void wrecks(int n[GS_TIERS + 1][KINDS], float dt) {
  NTOWER = 0;
  for (int i = 0; i < NWRECK;) {
    float life = WRECK[i].why == 4 ? 11.0f : WRECK[i].why == 1 ? (WRECK[i].tier >= 5 ? 16.0f : 6.0f) : 2.8f, t = WRECK[i].t += dt, k = t / life, tall = MAST[WRECK[i].tier][WRECK[i].kind][1];
    if (k >= 1) { memmove(&WRECK[i], &WRECK[i + 1], sizeof WRECK[0] * (size_t)(NWRECK - i - 1)), NWRECK--; continue; }
    if (WRECK[i].tier == 5 && (WRECK[i].why == 2 || WRECK[i].why == 0)) {
      towers(WRECK[i].x, WRECK[i].z, WRECK[i].ry, gv_ground(WRECK[i].x, WRECK[i].z), t, dt);
      k = fminf(1, k * 1.5f);
      if (k >= 1) { i++; continue; }
    }
    int tr = WRECK[i].tier, kd = WRECK[i].kind, at = n[tr][kd];
    float x = WRECK[i].x, z = WRECK[i].z, g = gv_ground(x, z), fall = WRECK[i].why == 4 ? (k < 0.7f ? 0 : (k - 0.7f) / 0.3f) : k;
    fall = WRECK[i].why == 1 ? (tr >= 5 ? fall * 0.9f : fall * 1.1f) : fall * fall;
    float lean = WRECK[i].why == 4 ? 0.10f * fall : 0.30f * fall, char_ = WRECK[i].why == 4 ? fmaxf(0.10f, 0.6f - t * 0.16f) : WRECK[i].why == 1 ? 0.6f : 1;
    float y = (WRECK[i].why == 3 ? WRECK[i].y : WRECK[i].y + (g - WRECK[i].y) * fminf(1, dt * 12)) - fall * tall * (WRECK[i].why == 3 ? 0.6f : 1.05f);
    if (WRECK[i].why != 3) WRECK[i].y = WRECK[i].y + (g - WRECK[i].y) * fminf(1, dt * 12);
    if (at < MAX_HOMES) {
      n[tr][kd]++;
      t3_quat q = t3_quat_multiply(t3_quat_from_euler((t3_euler){ lean * cosf(x * 7), 0, lean * sinf(z * 5), 0 }), t3_quat_from_euler((t3_euler){ 0, WRECK[i].ry, 0, 0 }));
      for (int p = 0; p < HM[tr][kd].n; p++) put_q(HM[tr][kd].part[p], at, x, y, z, q, HOME_S, SC.homey, HOME_S, HM[tr][kd].trim[p] ? rgb(FACTION[WRECK[i].faction].r * char_, FACTION[WRECK[i].faction].g * char_, FACTION[WRECK[i].faction].b * char_) : rgb(char_, char_ * 0.95f, char_ * 0.9f));
    }
    float hw = gm_home_half(tr) * HOME_S;
    if (WRECK[i].why == 4) {
      if (k < 0.8f) fx_house_fire(x, z, hw * 0.8f, tall, 42, dt);
      if (frand() < dt * 7) fx_smoke(x + (frand() - 0.5f) * hw, g + tall * (0.4f + 0.4f * frand()), z + (frand() - 0.5f) * hw, 1.5f, 1.2f, 3.2f, 0.12f, 0.85f);
    } else if (WRECK[i].why == 2 || WRECK[i].why == 0) {
      for (int q = 0; q < 2; q++)
        if (frand() < dt * (WG && WG->phase == GS_RISING ? 3 : 18)) fx_dust(x + (frand() - 0.5f) * hw * 2.4f, z + (frand() - 0.5f) * hw * 2.4f, frand() * tall * 0.5f * (1 - k), 1.1f);
      if (frand() < dt * 9) fx_rubble(x + (frand() - 0.5f) * hw * 2, z + (frand() - 0.5f) * hw * 2, tall * 0.4f * (1 - k));
    } else if (WRECK[i].why == 1) {
      if (t < 6 && frand() < dt * 2.5f) fx_plank(x + (frand() - 0.5f) * hw * 2, z + (frand() - 0.5f) * hw * 2);
    }
    i++;
  }
  TOWER[0]->count = TOWER[1]->count = NTOWER, upload(TOWER[0]), upload(TOWER[1]);
}
static void frame_buildings(const gs_world *g, const gv_ui *ui, float dt) {
  int n[GS_TIERS + 1][KINDS] = { 0 }, np = 0, shown = 0;
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive) { V.bscale[i] = 0; continue; }
    /* a new settlement rises; a new tier swells and settles */
    if (V.bborn[i] != s->born) V.bborn[i] = s->born, V.bscale[i] = V.first || (AL[i].taken > 0 && V.time - AL[i].taken < 2) ? 1 : 0.05f; /* (one that was stormed still stands) */
    V.bscale[i] = fminf(1, V.bscale[i] + dt * 1.6f);
    float age = (float)((int32_t)g->tick - s->tier_t) / GS_TPS;
    float swell = age < 0.9f ? 1 + 0.10f * sinf(age / 0.9f * PI) : 1;
    float x = (float)s->tx + 0.5f, z = (float)s->tz + 0.5f;
    if (!near_view(x, z, VIEW_R)) continue;
    /* on the lowest ground under it, so no corner hangs in the air */
    float y = gv_ground(x, z), hw = gm_home_half(s->tier) * HOME_S * 0.8f;
    if (s->tier == 1)
      for (int q = 0; q < 4; q++) y = fminf(y, gv_ground(x + (q & 1 ? hw : -hw), z + (q & 2 ? hw : -hw)) + 0.06f);
    y -= fx_sink(s, MAST[s->tier][kind_of(s)][1]);
    float k = V.bscale[i] * swell * HOME_S, ky = V.bscale[i] * swell * SC.homey, ry = home_turn(s);
    float worn = (s->pop <= 0 ? 0.55f : 1.0f) * (0.88f + 0.24f * hash2(s->tx * 5, s->tz * 3)); /* (nobody home: dark) */
    if (AL[i].taken > 0 && V.time - AL[i].taken < 110) { float b = V.time - AL[i].taken; worn *= 1 - 0.50f * fminf(1, b / 9) * fminf(1, (110 - b) / 60); } /* black from the fire, and paler as it is mended */
    bool doomed = i == ui->doomed && ui->cursor;
    int kd = kind_of(s), at = n[s->tier][kd]++;
    if (at >= MAX_HOMES) { n[s->tier][kd]--; continue; }
    t3_color rc = FACTION[s->faction];
    if (s->siege > 0) { float a = 0.75f + 0.25f * sinf(V.time * 4.0f); rc.r = rc.r * a + 0.5f * (1 - a), rc.g *= a, rc.b *= a; }
    /* no two roofs fired or weathered alike, no two walls limed the same */
    float ha = hash2(s->tx * 11, s->tz * 3), hb = hash2(s->tx * 5, s->tz * 17);
    for (int q = 0; q < HM[s->tier][kd].n; q++) {
      t3_color pc = HM[s->tier][kd].trim[q] ? rgb(rc.r * worn, rc.g * worn, rc.b * worn)
                    : HM[s->tier][kd].roof[q] ? rgb(worn * (0.78f + 0.34f * ha), worn * (0.80f + 0.26f * hb), worn * (0.80f + 0.26f * hb)) : rgb(worn * (0.92f + 0.10f * hb), worn * (0.90f + 0.10f * hb), worn * (0.84f + 0.16f * ha));
      if (doomed) pc = rgb(1.9f + 0.5f * sinf(V.time * 5.0f), 0.22f, 0.16f);
      put(HM[s->tier][kd].part[q], at, x, y, z, k, ky, k, ry, pc);
    }
    /* the people's flag over it, bigger the bigger the place */
    float hgt = 0.62f + 0.12f * (float)s->tier, cl = 0.40f + 0.09f * (float)s->tier, top = y + MAST[s->tier][kd][1] * ky - 0.12f;
    float fx = x, fz = z;
    fx += (MAST[s->tier][kd][0] * cosf(ry) + MAST[s->tier][kd][2] * sinf(ry)) * k, fz += (-MAST[s->tier][kd][0] * sinf(ry) + MAST[s->tier][kd][2] * cosf(ry)) * k;
    put(V.pole, np, fx, top, fz, 1, hgt * k, 1, 0, rgb(1, 1, 1));
    put(V.cloth, np++, fx, top + (hgt - 0.28f * cl) * k, fz, cl * k, cl * k, cl * k, V.yaw + PI * 0.12f, FACTION[s->faction]);
    shown++;
  }
  wrecks(n, dt);
  /* the rally flags, then the bands' banners after the homes' */
  for (int f = 0; f < GS_FACTIONS; f++) {
    if (!g->flag_set[f]) continue;
    float fx = (float)g->flag_x[f] + 0.5f, fz = (float)g->flag_z[f] + 0.5f, y = gv_ground(fx, fz);
    if (!near_view(fx, fz, VIEW_R)) continue;
    put(V.pole, np, fx, y, fz, 2.2f, 3.2f, 2.2f, 0, rgb(1, 1, 1));
    put(V.cloth, np++, fx, y + 2.75f, fz, 1.5f, 1.4f, 1.5f, V.yaw + PI * 0.12f, f ? FACTION[1] : rgb(1.0f, 0.62f, 0.06f));
  }
  float *pm = (float *)V.pole->instance_matrix->array, *cm = (float *)V.cloth->instance_matrix->array, *pc = (float *)V.pole->instance_color->array, *cc = (float *)V.cloth->instance_color->array;
  int from = GS_MAX_SETTLE + 8;
  memmove(pm + np * 16, pm + from * 16, sizeof(float) * 16 * (size_t)BANNERS), memmove(cm + np * 16, cm + from * 16, sizeof(float) * 16 * (size_t)BANNERS);
  memmove(pc + np * 3, pc + from * 3, sizeof(float) * 3 * (size_t)BANNERS), memmove(cc + np * 3, cc + from * 3, sizeof(float) * 3 * (size_t)BANNERS);
  for (int t = 1; t <= GS_TIERS; t++)
    for (int kd = 0; kd < KINDS; kd++)
      for (int q = 0; q < HM[t][kd].n; q++) HM[t][kd].part[q]->count = n[t][kd], upload(HM[t][kd].part[q]);
  V.pole->count = V.cloth->count = np + BANNERS;
  upload(V.pole), upload(V.cloth);
  V.c_bld = shown;
}

/* ── trees ───────────────────────────────────────────────────────────── */
static float ROW = 1;
static void put_row(t3_instanced_mesh *im, int *n, float x, float z, float s, float ry, t3_color c) {
  s *= ROW;
  if (*n < (im == GROW[21] ? 900 : 3200)) put(im, (*n)++, x, gv_ground(x, z) - 0.03f, z, 1, s, 1, ry, c);
}
/* would a tree here stand between the eye and a home? */
static bool screens_home(const gs_world *g, int x, int z) {
  for (int q = 1; q <= 9; q++)
    for (int e = -1; e <= 1; e++) {
      int X = x - q + e, ZZ = z - q - e;
      if (X > 0 && ZZ > 0 && X + 1 < GS_W && ZZ < GS_W && (g->occ[ZZ][X] || g->occ[ZZ][X + 1] || (q <= 4 && g->claim[ZZ][X]))) return true; /* (or its fields, where its people are) */
    }
  return false;
}
/* the lowest ground about a place: what stands on a bank is set in it */
static float low_ground(float x, float z, float r) { return fminf(gv_ground(x, z), fminf(fminf(gv_ground(x - r, z - r), gv_ground(x + r, z - r)), fminf(gv_ground(x - r, z + r), gv_ground(x + r, z + r)))); }
static bool DENSE; /* a wood on every tile there is (a debug command's: the frame cost) */
void gv_woods(bool on) { DENSE = on, V.tree_key = ~V.tree_key; }
static uint8_t GREEN[GS_W][GS_W]; /* where the children play: nothing tall grows there */
/* what each tile is taken for by what grows there (wild, a home's, kept clear), and when it last began to change: a tile's
 * growth shrinks away, changes, and grows, each tile in its own time, when a home is founded near it or falls */
static uint8_t TAKEN[GS_W][GS_W];
static float TURNS[GS_W][GS_W], GREW[GS_W][GS_W];
static bool CHANGING;
static float grown_share(const gs_world *g, int x, int z) {
  uint8_t to = g->occ[z][x] || GREEN[z][x] ? 2 : g->claim[z][x] ? 1 : !g->wood[z][x] ? 4 : screens_home(g, x, z) ? 3 : 0; /* (0 wild, 3 wild with nothing tall: a home is behind it; 4 cleared) */
  if (V.first) { TAKEN[z][x] = to, TURNS[z][x] = GREW[z][x] = 0; return 1; }
  if (to != TAKEN[z][x]) {
    if (TURNS[z][x] <= 0 || V.time < TURNS[z][x]) TURNS[z][x] = V.time;
    float k = V.time - TURNS[z][x] - (g->occ[z][x] ? 0 : 3.0f * hash2(x * 3, z * 11)); /* (where the home itself rises, straight off) */
    CHANGING = true;
    if (k < 0.8f) return k < 0 ? 1 : 1 - k / 0.8f;
    TAKEN[z][x] = to, TURNS[z][x] = 0, GREW[z][x] = V.time;
  } else TURNS[z][x] = 0;
  float k = GREW[z][x] > 0 && V.time >= GREW[z][x] ? (V.time - GREW[z][x]) / 1.4f : 1;
  if (k < 1) CHANGING = true;
  return k < 0.03f ? 0.03f : k > 1 ? 1 : k;
}
/* the season (a world's look): what grows, and in what colour */
static int SEASON = GW_COAST;
static float LAMPS;
void gv_season(int look, float lamps) {
  if (look != SEASON) V.tree_key = ~V.tree_key;
  SEASON = look, LAMPS = lamps;
  if (HMATERIAL[7]) HMATERIAL[7]->emissive = rgb(0.20f + 1.15f * lamps, 0.11f + 0.52f * lamps, 0.035f + 0.12f * lamps);
}
/* a tree there, of the kind k: the kind this season has instead, and its leaves' colour */
static int seasoned(int k, float a, float b, float c, t3_color *t) {
  switch (SEASON) {
  case GW_HIGHLAND: if (k < 9) k = 7 + (a > 0.5f) + (b > 0.62f ? 2 : 0); *t = rgb(t->r * 0.95f, t->g * 0.98f, t->b * 1.10f); break;
  case GW_WOODLAND: if (k >= 5 && k < 7 && c < 0.8f) k = (int)(a * 2.99f); *t = rgb(t->r * 0.86f, t->g * 0.98f, t->b * 0.80f); break;
  case GW_AUTUMN:
    if (k >= 7 && k < 11 && b < 0.75f) k = (int)(a * 4.99f);
    if (k < 5 || k == 11) { /* oaks to copper, birches to gold, a red one here and there */
      static const t3_color FALL[5] = { { 2.5f, 0.92f, 0.30f }, { 2.2f, 1.25f, 0.36f }, { 2.8f, 0.60f, 0.26f }, { 2.0f, 1.45f, 0.42f }, { 1.7f, 0.80f, 0.34f } };
      const t3_color *f = &FALL[(int)(c * 37.0f + a * 11.0f) % 5];
      *t = rgb(t->r * f->r, t->g * f->g * 0.86f, t->b * f->b);
    }
    break;
  case GW_SNOW: if ((k < 7 && b < 0.85f) || k == 11) k = 7 + (a > 0.5f); *t = rgb(t->r * 0.82f, t->g * 0.86f, t->b * 0.90f); break;
  case GW_MARSH:
  case GW_LOWLAND: if (k < 3 || (k >= 5 && k < 9)) k = b > 0.45f ? 11 : 3 + (a > 0.5f); *t = rgb(t->r * 1.05f, t->g * 0.96f, t->b * 0.86f); break;
  case GW_DRY: if ((k < 9 && b < 0.85f) || k == 11) k = 9 + (a > 0.5f); *t = rgb(t->r * 1.30f, t->g * 0.98f, t->b * 0.66f); break;
  default: break;
  }
  return k;
}

static void frame_trees(const gs_world *g) {
  static int rest;
  if (V.heaving && !V.first && ++rest % 5) return; /* (while the ground heaves, a few times a second will do) */
  float cx = V.at[0] + OFF, cz = V.at[2] + OFF;
  uint32_t key = g->settle_ver * 2654435761u;
  for (int z = clampi((int)(cz - VIEW_R) / GS_CHUNK, 0, GS_CHUNKS - 1); z <= clampi((int)(cz + VIEW_R) / GS_CHUNK, 0, GS_CHUNKS - 1); z++)
    for (int x = clampi((int)(cx - VIEW_R) / GS_CHUNK, 0, GS_CHUNKS - 1); x <= clampi((int)(cx + VIEW_R) / GS_CHUNK, 0, GS_CHUNKS - 1); x++)
      key += V.chunk_ver[z][x] * (uint32_t)(z * 64 + x + 1);
  static float tree_z;
  bool moved = fabsf(cx - V.tree_cx) > 4 || fabsf(cz - V.tree_cz) > 4 || fabsf(Z - tree_z) > 0.12f;
  if (moved) tree_z = Z;
  static int beat;
  if (!moved && V.tree_key == key && !V.first && !(CHANGING && ++beat % 4 == 0)) return;
  CHANGING = false;
  if (moved || V.first) V.tree_cx = cx, V.tree_cz = cz;
  V.tree_key = key;
  int n[GROWN] = { 0 }, total = 0, rocks = 0;
  V.flowers->count = 0;
  float R = VIEW_R + 2;
  memset(GREEN, 0, sizeof GREEN);
  int nw = 0;
  for (int i = 0; i < g->nst; i++) {
    float ga, gx, gz;
    if (!g->st[i].alive || g->st[i].tier < 2 || !near_view((float)g->st[i].tx, (float)g->st[i].tz, R + 4) || !green_of(g, i, gm_home_half(g->st[i].tier) * HOME_S + 0.12f, &ga, &gx, &gz)) continue;
    if (nw < DOGS && Z < 1.4f) { /* (where its posts and its bench all stand on the level) */
      for (int q = 0; q < 12; q++) {
        static const float TURN[6] = { 0.3f, 0.0f, 0.6f, -0.4f, 1.0f, -0.8f };
        float side = q & 1 ? -2.1f : 2.1f, wx = gx + sinf(ga) * side - cosf(ga) * 0.5f, wz = gz - cosf(ga) * side - sinf(ga) * 0.5f;
        float ry = PI * 0.5f - ga + TURN[q / 2], ex = cosf(ry) * 0.82f, ez = -sinf(ry) * 0.82f, y = gv_ground(gx, gz);
        bool level = true;
        for (int k = 0; k < 5 && level; k++) {
          static const float AT[5] = { -1.25f, -0.95f, 0, 0.95f, 1.8f };
          float X = wx + ex * AT[k], ZZ = wz + ez * AT[k];
          level = X > 2 && ZZ > 2 && X < GS_W - 2 && ZZ < GS_W - 2 && g->w[(int)ZZ][(int)X] < 0.01f && !g->mire[(int)ZZ][(int)X] && !g->occ[(int)ZZ][(int)X] && fabsf(gv_ground(X, ZZ) - y) < 0.03f;
        }
        if (!level) continue;
        put(V.washing, nw, wx, y, wz, 0.82f, 0.82f, 0.82f, ry, rgb(1, 1, 1));
        put(V.wash, nw++, wx, y + GM_LINE * 0.82f, wz, 0.82f, 0.82f, 0.82f, ry, rgb(1, 1, 1));
        break;
      } }
    for (int e = 0; e < 9; e++) GREEN[(int)gz - 1 + e / 3][(int)gx - 1 + e % 3] = 1;
  }
  int x0 = clampi((int)(V.tree_cx - R), 1, GS_W - 2), x1 = clampi((int)(V.tree_cx + R), 1, GS_W - 2);
  int z0 = clampi((int)(V.tree_cz - R), 1, GS_W - 2), z1 = clampi((int)(V.tree_cz + R), 1, GS_W - 2);
#define GROWN_AT(k_, X, ZZ, S__, T_) do { int kk = (k_); float S_ = (S__) * grown; if (n[kk] < grow_cap(kk) && total < MAX_TREES) { put(GROW[kk], n[kk]++, X, low_ground(X, ZZ, 0.10f) - 0.04f, ZZ, S_, (S_) * (0.88f + 0.28f * b), S_, a * 6.28f, T_); total++; } } while (0)
#define TUFT_AT(k_, X, ZZ, S_, T_) do { int kk = (k_); float tx_ = (X), tz_ = (ZZ); if (n[kk] < grow_cap(kk) && total < MAX_TREES) { float s_ = (S_) * grown; put(GROW[kk], n[kk]++, tx_, gv_ground(tx_, tz_) - 0.015f, tz_, s_, s_ * (0.8f + 0.4f * hash2((int)(tx_ * 31), (int)(tz_ * 37))), s_, tx_ * 7 + tz_ * 13, T_); total++; } } while (0)
  for (int z = z0; z <= z1; z++)
    for (int x = x0; x <= x1; x++) {
      if (g->rock[z][x] == 1 && rocks < 900 && hash2(x * 7, z * 3) < 0.6f) { float rs = 0.16f + 0.5f * hash2(z, x * 5) * hash2(z, x * 5), rx = (float)x + hash2(x, z * 9), rz = (float)z + hash2(x * 9, z); put(V.rock, rocks++, rx, gv_ground(rx, rz) - 0.10f * rs - 0.06f, rz, rs, rs, rs, rs * 40, rgb(1.0f, 0.86f, 0.70f)); }
      if (g->mire[z][x] && Z < 1.5f) { /* rushes, where a bog shelves */
        bool rim_ = !g->mire[z][x + 1] || !g->mire[z][x - 1] || !g->mire[z + 1][x] || !g->mire[z - 1][x];
        for (int q = 0; q < (rim_ ? 3 : 1); q++)
          if (hash2(x * 5 + q, z * 7) < (rim_ ? 0.7f : 0.30f) && n[16] < grow_cap(16)) { float rx = (float)x + hash2(x * 3 + q, z), rz = (float)z + hash2(x, z * 3 + q); put(GROW[16], n[16]++, rx, gv_ground(rx, rz) - 0.05f, rz, 0.8f, 1.5f + 0.5f * hash2(q, x * z), 0.8f, rx * 9, rgb(0.62f, 0.58f, 0.30f)); }
      }
      if (g->rock[z][x] || g->mire[z][x]) continue;
      float grown = grown_share(g, x, z);
      ROW = grown;
      if (TAKEN[z][x] == 2 || g->w[z][x] > 0.01f || g->gr[z][x] < 0.9f) continue;
      float ex = (float)x + 0.5f - V.tree_cx, ez = (float)z + 0.5f - V.tree_cz, d2 = ex * ex + ez * ez;
      if (d2 > R * R) continue;
      bool claimed = TAKEN[z][x] == 1, flat = gs_flat(g, x, z), wild = (TAKEN[z][x] == 0 || TAKEN[z][x] == 3 || DENSE) && !claimed;
      float hsh = hash2(x * 3 + 7, z * 5 + 1), gr = g->gr[z][x], a = hash2(x, z * 7), b = hash2(x * 11, z), c = hash2(x * 13, z * 17);
      float px = (float)x + 0.5f + (a - 0.5f) * 0.7f, pz = (float)z + 0.5f + (b - 0.5f) * 0.7f;
      t3_color t = rgb(0.86f + 0.26f * a, 0.90f + 0.18f * b, 0.86f + 0.1f * c);
      static const t3_color LOW[GW_LOOKS] = { [GW_COAST] = { 1, 1, 1 }, [GW_HIGHLAND] = { 1.35f, 1.0f, 0.95f }, [GW_WOODLAND] = { 0.85f, 0.95f, 0.8f }, [GW_AUTUMN] = { 1.65f, 1.02f, 0.62f }, [GW_SNOW] = { 2.5f, 1.05f, 1.15f }, [GW_MARSH] = { 1.15f, 1.0f, 0.7f }, [GW_DRY] = { 2.1f, 1.25f, 0.62f }, [GW_DUSK] = { 1, 1, 1 }, [GW_NIGHT] = { 1, 1, 1 }, [GW_LOWLAND] = { 0.95f, 1.0f, 0.78f } };
      t = rgb(t.r * LOW[SEASON].r, t.g * LOW[SEASON].g, t.b * LOW[SEASON].b);
      t3_color bush = SEASON == GW_SNOW ? rgb(0.9f + 0.2f * a, 0.9f + 0.1f * b, 0.95f) : t; /* (an evergreen, under the snow: the grass and the ferns are straw) */
      /* grass in tufts, near to only, off the fields and the yards */
      if (!claimed && d2 < 19 * 19 && Z < 1.25f && gr > 1.05f) {
        bool yard = false;
        for (int dz = -1; dz <= 1 && !yard; dz++)
          for (int dx = -1; dx <= 1; dx++)
            if (g->occ[z + dz][x + dx]) { yard = true; break; }
        /* (thick in patches, thin between them) */
        float patch = vnoise((float)x * 0.45f + 7, (float)z * 0.45f);
        int tufts = Z < 0.75f ? (d2 < 13 * 13 ? 8 : 0) : 4;
        for (int q = 0; q < (yard ? tufts / 4 : tufts); q++) {
          float qx = (float)x + hash2(x * 5 + q * 17, z * 9 + q), qz = (float)z + hash2(x * 9 + q, z * 5 + q * 13);
          if (hash2(x + q * 31, z * 3 + q) < 0.16f + 0.72f * patch) TUFT_AT(FIRST_GRASS + ((x + z + q) & 1), qx, qz, 0.50f + 0.60f * hash2(x * 7 + q, z + q * 5), t);
        }
        /* and along the lip of a bank, hanging over it */
        if (!flat)
          for (int q = 0; q < 6; q++) {
            float qx = (float)x + hash2(x * 5 + q * 19, z * 7 + q), qz = (float)z + hash2(x * 3 + q, z * 11 + q * 5), gx, gz, fb = field(qx, qz, &gx, &gz), l2 = gx * gx + gz * gz;
            if (l2 < 0.1f) continue;
            float sh = (LIP + 0.03f - (fb - floorf(fb))) / l2;
            if (sh * sh * l2 > 0.4f * 0.4f) continue;
            TUFT_AT(FIRST_GRASS + (q & 1), qx + gx * sh, qz + gz * sh, 0.45f + 0.45f * hash2(x * 7 + q, z + q * 3), t);
          }
      }
      if (claimed && g->claim[z][x] && g->st[g->claim[z][x] - 1].alive) {
        /* a hedge along a field's far side, in lengths; an orchard's trees in rows */
        const gs_settle *s = &g->st[g->claim[z][x] - 1];
        int dx = x - s->tx, dz = z - s->tz, quarter = (dx > 0 || (dx == 0 && dz > 0)) + 2 * (dz > 0 || (dz == 0 && dx < 0));
        bool beside = false;
        for (int q = -1; q <= 1; q++)
          for (int e = -1; e <= 1; e++) beside = beside || g->occ[z + q][x + e];
        if (beside && !g->occ[z][x] && s->tier >= 2 && hsh < 0.55f && V.flowers->count < 600 && Z < 1.3f) put(V.flowers, V.flowers->count++, px, gv_ground(px, pz), pz, 0.62f, 0.62f, 0.62f, hsh * 60, rgb(1, 1, 1)); /* a garden's */
        if (s->tier >= 3 && dx == -2 && dz == -2 && hash2(s->tx * 3, s->tz * 11) < 0.7f && !screens_home(g, x, z)) GROWN_AT((int)(hash2(s->tz, s->tx) * 2.99f), (float)x + 0.2f, (float)z + 0.2f, 0.92f, bush); /* the home's own oak, at its back */
        if (!beside || s->tier >= 2) {
          int crop = crop_of(g, x, z);
          float how = 0.50f + 0.5f * hash2(s->tz * 7 + quarter, s->tx * 5);
          if (crop == 0 && (abs(dx) > 1 || abs(dz) > 1) && ((x + z) & 1) == 0) GROWN_AT(5 + (a > 0.5f), (float)x + 0.5f, (float)z + 0.5f, 0.62f + 0.15f * b, bush);
          if (crop == 1) { /* wheat: greener the younger */
            t3_color wt = rgb(0.55f + 0.45f * how, 0.75f + 0.25f * how, 0.45f + 0.35f * how);
            int per = Z < 1.25f ? 4 : 1;
            for (int q = 0; q < per * per; q++) GROWN_AT(19, (float)x + ((float)(q % per) + 0.3f + 0.4f * hash2(x * 9 + q, z)) / (float)per, (float)z + ((float)(q / per) + 0.46f + 0.08f * hash2(x, z * 9 + q)) / (float)per, (Z < 1.25f ? 0.56f : 1.5f) * (0.45f + 0.55f * how) * (0.85f + 0.3f * hash2(x * 5 + q, z * 3)), wt);
          }
          if (crop == 2 && Z < 1.25f)
            for (int q = 0; q < 6; q++) put_row(GROW[20], &n[20], (float)x + 0.25f + 0.5f * (float)(q & 1), (float)z + 0.17f + 0.33f * (float)(q >> 1), 0.6f + 0.4f * how, 0, t);
          /* its bounds: a hedge, or rails, with a gap left for the lane */
          float style = crop < 0 ? 0.6f : hash2(s->tx, s->tz * 3); /* (rails about a lawn) */
          for (int side = 0; side < 4 && style < 0.85f && s->tier >= 2 && !beside; side++) {
            int ox = side == 0 ? -1 : side == 1 ? 1 : 0, oz = side == 2 ? -1 : side == 3 ? 1 : 0;
            if (g->claim[z + oz][x + ox] || g->w[z + oz][x + ox] > 0.01f) continue;
            float bx = (float)x + 0.5f + 0.46f * (float)ox, bz = (float)z + 0.5f + 0.46f * (float)oz;
            if (PATHS[((((int)(bz * 4)) & (PT - 1)) * PT + (((int)(bx * 4)) & (PT - 1))) * 4] > 90 || hash2(x * 7 + side, z * 5) < 0.12f) continue;
            if (style < 0.40f) { if (n[22] < grow_cap(22)) put(GROW[22], n[22]++, bx, gv_ground(bx, bz) - 0.03f, bz, 1.04f, 0.95f + 0.25f * hash2(x * 3 + side, z), 1, ox ? PI * 0.5f : 0, bush); }
            else put_row(GROW[21], &n[21], bx, bz, 1, ox ? PI * 0.5f : 0, rgb(1, 1, 1));
          }
        }
      }
      if (claimed) continue;
      if (!wild) {
        if (flat && hsh > 0.84f && gr < 5.6f && V.flowers->count < 600 && Z < 1.3f) put(V.flowers, V.flowers->count++, px, gv_ground(px, pz), pz, 0.7f, 0.6f, 0.7f, hsh * 60, rgb(1, 1, 1));
        continue;
      }
      if (!flat && hsh > 0.16f) { /* a bank: a fern or a bush in places, so the step still shows */
        if (hsh > 0.16f && hsh < 0.30f && rocks < 900) { float rs = 0.22f + 0.5f * b * b; put(V.rock, rocks++, px, low_ground(px, pz, 0.12f) - 0.08f, pz, rs, rs, rs, a * 6.28f, rgb(1.3f, 1.2f, 1.0f)); }
        else if (hsh > 0.90f) GROWN_AT(17, px, pz, 0.7f, t);
        else if (hsh > 0.82f) GROWN_AT(12, px, pz, 0.6f, bush);
        continue;
      }
      /* nothing tall that stands between the eye and a home */
      bool screens = TAKEN[z][x] == 3;
      float thick = vnoise((float)x * 0.10f + 40, (float)z * 0.10f), zone = vnoise((float)x * 0.045f, (float)z * 0.045f + 9);
      float tree = thick > 0.62f ? 0.50f : thick > 0.48f ? 0.28f : 0.11f;
      static const float THICK[GW_LOOKS] = { [GW_COAST] = 1, [GW_HIGHLAND] = 0.75f, [GW_WOODLAND] = 0.88f, [GW_AUTUMN] = 1, [GW_SNOW] = 1, [GW_MARSH] = 0.75f, [GW_DRY] = 0.40f, [GW_DUSK] = 1, [GW_NIGHT] = 1, [GW_LOWLAND] = 0.75f };
      tree *= THICK[SEASON];
      if (DENSE) tree = 0.92f, screens = false;
      if (hsh < tree && !screens) {
        int k = gr < 1.7f && c < 0.35f ? 11 : (zone > 0.64f && c > 0.12f) || gr > 5.2f ? 7 + (b > 0.5f) : zone > 0.54f && c < 0.45f ? 9 + (b > 0.5f) : c < 0.45f ? (int)(c * 6.6f) : c < 0.74f ? 3 + (a > 0.5f) : 5 + (a > 0.5f);
        if (k < 3 && c >= 0.45f) k = 0;
        float edge = thick < 0.62f ? 0.78f : 1.0f; /* smaller toward a wood's edge */
        t3_color leaf = bush;
        k = seasoned(k, a, b, c, &leaf);
        GROWN_AT(k, px, pz, edge * (0.72f + 0.42f * b), leaf);
      } else if (c < 0.26f) GROWN_AT(12 + (a > 0.5f), px, pz, 0.75f + 0.5f * b, bush);
      else if (c < 0.46f) { if (SEASON != GW_SNOW || c < 0.34f) GROWN_AT(17, px, pz, (SEASON == GW_SNOW ? 0.8f : 1.0f) * (0.7f + 0.3f * b), t); }
      else if (c < 0.80f) GROWN_AT(16, px, pz, 0.8f + 0.4f * b, t);
      else if (c < 0.90f) { if (rocks < 900) put(V.rock, rocks++, px, low_ground(px, pz, 0.12f) - 0.14f, pz, 0.5f + 0.8f * b, 0.5f + 0.7f * b, 0.5f + 0.8f * b, a * 6.28f, rgb(0.9f + 0.15f * a, 0.9f + 0.15f * a, 0.88f + 0.14f * a)); }
      else if (c < 0.93f) GROWN_AT(18, px, pz, 1.0f, bush);
    }
  for (int k = 0; k < GROWN; k++) GROW[k]->count = n[k], GROW[k]->mesh.geometry = GROW_GEO[k][Z > (k < FIRST_LOW ? 1.3f : 0.75f)], upload(GROW[k]);
  V.washing->count = V.wash->count = nw, upload(V.washing), upload(V.wash);
  V.rock->count = rocks, upload(V.rock);
  upload(V.flowers);
  V.ntrees = V.c_trees = total;
}

/* ── the cursor, the lit ground, the square, the ways ─────────────────── */
static void set_obj(t3_mesh *m, float x, float y, float z, float s, float ry, bool vis) {
  m->base.visible = vis;
  if (!vis) return;
  t3_object_set_position(m, x - OFF, y, z - OFF);
  t3_object_set_scale(m, s, s, s);
  t3_object_set_rotation(m, 0, ry, 0);
}
static int G_V; /* vertices written of the glow */
static void glow_quad(float x0, float z0, float x1, float z1, float y, t3_color c) {
  float *pos = t3_attribute_f32(V.glow_geo->attributes[T3_ATTR_POSITION]), *col = t3_attribute_f32(V.glow_geo->attributes[T3_ATTR_COLOR]);
  for (int i = 0; i < 4; i++) {
    float *p = pos + G_V * 3, *k = col + G_V * 3;
    p[0] = (i & 1 ? x1 : x0) - OFF, p[1] = y, p[2] = (i & 2 ? z1 : z0) - OFF;
    k[0] = c.r, k[1] = c.g, k[2] = c.b;
    G_V++;
  }
}
#define GLOW_Q ((2 * GLOW_R + 1) * (2 * GLOW_R + 1) * 5)
static void frame_glow(const gs_world *g, const gv_ui *ui) {
  /* the level, dry ground near the cursor, each tile a pane with a bright rim: green at the cursor's own height */
  static float show; /* while the land is being shaped, and a moment after */
  static float last;
  float step = V.time - last;
  last = V.time;
  show += (ui->cursor && (ui->shaping || ui->zone_tool) ? step * 8 : -step * 0.9f);
  show = show < 0 ? 0 : show > 1 ? 1 : show;
  V.glow->base.visible = ui->cursor && show > 0;
  G_V = 0;
  if (V.glow->base.visible) {
    int tx = (int)ui->cur_x, tz = (int)ui->cur_z, here = g->h[ui->pt_z][ui->pt_x];
    for (int dz = -GLOW_R; dz <= GLOW_R; dz++)
      for (int dx = -GLOW_R; dx <= GLOW_R; dx++) {
        int x = tx + dx, z = tz + dz;
        if (x < 2 || z < 2 || x > GS_W - 3 || z > GS_W - 3 || !gs_flat(g, x, z) || g->h[z][x] < 1 || !gs_dry(g, x, z) || g->occ[z][x] || g->wood[z][x] || (g->claim[z][x] && g->st[g->claim[z][x] - 1].faction == 0)) continue;
        float ex = (float)x + 0.5f - ui->cur_x, ez = (float)z + 0.5f - ui->cur_z, d = sqrtf(ex * ex + ez * ez), a = 1 - d / ((float)GLOW_R + 0.5f);
        if (a <= 0) continue;
        a = fminf(1, a * 1.6f) * show;
        float y = (float)g->h[z][x] * GV_UNIT;
        if (fabsf(gv_ground((float)x + 0.5f, (float)z + 0.5f) - y) > 0.04f) continue; /* (still on its way there) */
        y += 0.035f;
        bool same = g->h[z][x] == here, theirs = g->claim[z][x] && g->st[g->claim[z][x] - 1].faction != 0;
        t3_color c = theirs ? rgb(0.35f, 0.05f, 0.03f) : same ? rgb(0.10f, 0.42f, 0.10f) : rgb(0.045f, 0.06f, 0.075f);
        c = rgb(c.r * a, c.g * a, c.b * a);
        t3_color e = rgb(c.r * 1.7f, c.g * 1.7f, c.b * 1.7f);
        float m = 0.05f, t = 0.05f, X = (float)x, Z = (float)z;
        glow_quad(X + m, Z + m, X + 1 - m, Z + 1 - m, y, rgb(c.r * 0.30f, c.g * 0.30f, c.b * 0.30f));
        glow_quad(X + m, Z + m, X + 1 - m, Z + m + t, y, e), glow_quad(X + m, Z + 1 - m - t, X + 1 - m, Z + 1 - m, y, e);
        glow_quad(X + m, Z + m + t, X + m + t, Z + 1 - m - t, y, e), glow_quad(X + 1 - m - t, Z + m + t, X + 1 - m, Z + 1 - m - t, y, e);
      }
  }
  V.glow_geo->draw_start = 0, V.glow_geo->draw_count = G_V / 4 * 6;
  if (!G_V) { V.glow->base.visible = false; return; }
  t3_attribute_add_update_range(V.glow_geo->attributes[T3_ATTR_POSITION], 0, G_V), t3_attribute_add_update_range(V.glow_geo->attributes[T3_ATTR_COLOR], 0, G_V);
  V.glow_geo->attributes[T3_ATTR_POSITION]->version++, V.glow_geo->attributes[T3_ATTR_COLOR]->version++;
}
/* the square: what a home under the cursor would have, or what the level tool would level */
#define ZN 4 /* vertices a tile side (the mesh's own samples) */
static void frame_zone(const gs_world *g, const gv_ui *ui) {
  int tx = ui->zone_x, tz = ui->zone_z;
  V.zone->base.visible = ui->zone;
  if (!ui->zone) return;
  float *pos = t3_attribute_f32(V.zone_geo->attributes[T3_ATTR_POSITION]), *col = t3_attribute_f32(V.zone_geo->attributes[T3_ATTR_COLOR]);
  int k = 0;
  float pulse = 0.78f + 0.22f * sinf(V.time * 2.5f);
  for (int dz = -2; dz <= 2; dz++)
    for (int dx = -2; dx <= 2; dx++) {
      int x = clampi(tx + dx, 1, GS_W - 2), z = clampi(tz + dz, 1, GS_W - 2);
      bool ok = gs_flat(g, x, z) && g->h[z][x] == ui->zone_h && gs_dry(g, x, z) && !g->wood[z][x];
      bool taken = ok && !ui->zone_tool && g->claim[z][x] && (dx || dz);
      t3_color c = !dx && !dz && !ui->zone_tool ? rgb(1.0f, 0.75f, 0.2f) : taken ? rgb(0.8f, 0.5f, 0.1f) : ok ? rgb(0.16f, 0.85f, 0.20f) : ui->zone_tool ? rgb(1.0f, 0.55f, 0.08f) : rgb(0.85f, 0.14f, 0.07f);
      float a = (ok ? 0.42f : 0.36f) * pulse;
      for (int b = 0; b < ZN; b++)
        for (int q = 0; q < ZN; q++) {
          float fx = (float)x + fminf(0.94f, fmaxf(0.06f, (float)q / (ZN - 1))), fz = (float)z + fminf(0.94f, fmaxf(0.06f, (float)b / (ZN - 1)));
          pos[k * 3] = fx - OFF, pos[k * 3 + 1] = gv_ground(fx, fz) + 0.06f, pos[k * 3 + 2] = fz - OFF;
          col[k * 3] = c.r * a, col[k * 3 + 1] = c.g * a, col[k * 3 + 2] = c.b * a;
          k++;
        }
    }
  V.zone_geo->attributes[T3_ATTR_POSITION]->version++, V.zone_geo->attributes[T3_ATTR_COLOR]->version++;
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
static bool near_view(float x, float z, float r);
static void add_puff(float x, float y, float z, float vx, float vy, float vz, float life, float size, t3_color c, bool add) {
  if (!near_view(x, z, VIEW_R)) return;
  if (V.npuff >= MAX_PUFF) return;
  V.puffs[V.npuff++] = (puff){ x, y, z, vx, vy, vz, 0, life, size, c, add };
}
static void add_ring(float x, float y, float z, float r, float life, t3_color c) {
  if (V.nring >= MAX_RING) return;
  V.rings[V.nring++] = (ring){ x, y, z, 0, life, r, c };
}
float gv_home(const gs_settle *s, bool half) { return half ? gm_home_half(s->tier) * HOME_S * 0.8f : MAST[s->tier][kind_of(s)][1]; }
void gv_ring(float x, float y, float z, float r, float life, float cr, float cg, float cb) { add_ring(x, y, z, r, life, rgb(cr, cg, cb)); }
static void grave_at(float x, float z, int faction) {
  float ga = PI * 0.25f + (frand() - 0.5f) * 0.8f;
  GRAVE[NGRAVE].x = x + cosf(ga) * 1.2f, GRAVE[NGRAVE].z = z + sinf(ga) * 1.2f, GRAVE[NGRAVE].yaw = PI * 0.25f + (frand() - 0.5f) * 0.5f, GRAVE[NGRAVE].t = V.time + 8, GRAVE[NGRAVE].faction = faction;
  if (GRAVE[NGRAVE].x > 2 && GRAVE[NGRAVE].z > 2 && GRAVE[NGRAVE].x < GS_W - 2 && GRAVE[NGRAVE].z < GS_W - 2) NGRAVE++;
}
void gv_events(const gs_world *g) {
  fx_events(g);
  for (int i = 0; i < g->nev; i++) {
    const gs_event *e = &g->ev[i];
    float x = (float)e->x + 0.5f, z = (float)e->z + 0.5f;
    switch (e->kind) {
    case GS_EV_SHAPE: {
      float px = (float)e->x, pz = (float)e->z, y = (float)g->h[e->z][e->x] * GV_UNIT;
      START[START_I].x = px, START[START_I].z = pz, START[START_I].t = V.time, START_I = (START_I + 1) % STARTS;
      /* clods thrown up, and dust that rolls off the edge */
      for (int k = 0; k < 7; k++) {
        float a = frand() * 2 * PI, r = 0.35f + frand() * 0.4f;
        add_puff(px + cosf(a) * r, y + 0.1f, pz + sinf(a) * r, cosf(a) * 1.1f, 1.6f + frand() * 0.9f, sinf(a) * 1.1f, 0.55f + frand() * 0.2f, 0.09f + frand() * 0.05f, rgb(0.20f, 0.12f, 0.06f), false);
      }
      for (int k = 0; k < 12; k++) {
        float a = (float)k / 12 * 2 * PI + frand(), r = 0.55f + frand() * 0.5f, x2 = px + cosf(a) * r, z2 = pz + sinf(a) * r;
        add_puff(x2, gv_ground(x2, z2) + 0.12f, z2, cosf(a) * 0.8f, 0.30f + frand() * 0.3f, sinf(a) * 0.8f, 0.7f + frand() * 0.5f, 0.50f + frand() * 0.40f, rgb(0.62f, 0.50f, 0.36f), false);
      }
      add_ring(px, y + 0.10f, pz, 1.5f, 0.5f, e->a > 0 ? rgb(0.75f, 0.55f, 0.20f) : rgb(0.20f, 0.45f, 0.70f));
      break;
    }
    case GS_EV_SETTLE:
      add_ring(x, gv_ground(x, z) + 0.06f, z, 1.2f, 1.1f, e->b ? FACTION[1] : rgb(1.0f, 0.85f, 0.45f));
      for (int k = 0; k < 8; k++)
        add_puff(x + (frand() - 0.5f) * 0.6f, gv_ground(x, z) + 0.2f, z + (frand() - 0.5f) * 0.6f, 0, 0.5f + frand() * 0.4f, 0, 1.0f, 0.12f,
                 rgb(1.0f, 0.85f, 0.45f), true);
      break;
    case GS_EV_TIER:
      if (e->b < e->c && e->c >= 3 && e->a >= 0 && e->a < GS_MAX_SETTLE) { gs_settle was = g->st[e->a]; was.tier = (uint8_t)e->c; wrecked(&was, 2); } /* (the greater house comes down about the lesser) */
      if (e->b > e->c) {
        add_ring(x, gv_ground(x, z) + 0.06f, z, 2.6f, 1.4f, rgb(1.0f, 0.9f, 0.55f));
        for (int k = 0; k < 16; k++) {
          float a = (float)k / 16 * 2 * PI;
          add_puff(x + cosf(a) * 0.5f, gv_ground(x, z) + 0.3f, z + sinf(a) * 0.5f, cosf(a) * 0.4f, 0.7f + frand() * 0.4f, sinf(a) * 0.4f, 1.3f, 0.14f,
                   rgb(1.0f, 0.9f, 0.55f), true);
        }
      }
      break;
    case GS_EV_DIE:
      if (e->b >= 0 && e->b < GS_MAX_WALKERS) { /* one of its front rank, over backward from whoever struck it */
        const gs_walker *w = &g->wk[e->b];
        float a = w->face, side = (frand() - 0.5f) * 0.9f, fw = 0.1f + 0.3f * frand();
        BODY[BODY_I].x = w->x + sinf(a) * fw + cosf(a) * side, BODY[BODY_I].z = w->z + cosf(a) * fw - sinf(a) * side, BODY[BODY_I].yaw = a + (frand() - 0.5f) * 1.6f, BODY[BODY_I].t = V.time + 0.001f, BODY[BODY_I].faction = e->a, BODY[BODY_I].id = w->id * 7 + (uint32_t)BODY_I * 13;
        BODY_I = (BODY_I + 1) % BODIES;
        for (int k = 0; k < 2; k++) add_puff(w->x + (frand() - 0.5f) * 0.4f, gv_ground(w->x, w->z) + 0.12f, w->z + (frand() - 0.5f) * 0.4f, 0, 0.2f, 0, 1.0f, 0.3f, rgb(0.62f, 0.55f, 0.42f), false);
      }
      break;
    case GS_EV_FALL:
      LEFT[LEFT_I].x = x, LEFT[LEFT_I].z = z, LEFT[LEFT_I].yaw = frand() * 6, LEFT[LEFT_I].t = V.time, LEFT_I = (LEFT_I + 1) % LEFTS;
      if (NLEFT < LEFTS) NLEFT++;
      for (int k = 0; k < 4; k++) add_puff(x + (frand() - 0.5f) * 0.3f, gv_ground(x, z) + 0.2f, z + (frand() - 0.5f) * 0.3f, 0, 0.25f, 0, 1.6f, 0.4f, rgb(0.62f, 0.58f, 0.50f), false);
      break;
    case GS_EV_TAKEN:
      if (e->a >= 0 && e->a < GS_MAX_SETTLE) AL[e->a].taken = V.time, AL[e->a].on = false, AL[e->a].t1 = V.time;
      if (e->a >= 0 && e->a < GS_MAX_SETTLE) {
        /* across the view, so they are seen, to the side the storming band is not on */
        float side = 0, ux, uz, l;
        for (int k = 0; k < g->nwk; k++)
          if (g->wk[k].alive && g->wk[k].faction == e->b && fabsf(g->wk[k].x - x) < 6 && fabsf(g->wk[k].z - z) < 6) side += (g->wk[k].x - x) - (g->wk[k].z - z);
        side = side > 0 ? -1 : 1, ux = side * 0.75f + 0.34f, uz = -side * 0.75f + 0.34f, l = sqrtf(ux * ux + uz * uz);
        FLED[FLED_I].x = x, FLED[FLED_I].z = z, FLED[FLED_I].ux = ux / l, FLED[FLED_I].uz = uz / l, FLED[FLED_I].t = V.time, FLED[FLED_I].faction = e->c, FLED[FLED_I].id = (uint32_t)(e->a * 137 + 5), FLED_I = (FLED_I + 1) % FLIGHTS;
      }
      if (NGRAVE < GRAVES) {
        float ga = PI * 0.25f + (frand() - 0.5f) * 0.8f;
        GRAVE[NGRAVE].x = x + cosf(ga) * 2.4f, GRAVE[NGRAVE].z = z + sinf(ga) * 2.4f, GRAVE[NGRAVE].yaw = PI * 0.25f + (frand() - 0.5f) * 0.5f, GRAVE[NGRAVE].t = V.time, GRAVE[NGRAVE].faction = e->c;
        if (GRAVE[NGRAVE].x > 2 && GRAVE[NGRAVE].z > 2 && GRAVE[NGRAVE].x < GS_W - 2 && GRAVE[NGRAVE].z < GS_W - 2) NGRAVE++;
      }
      add_ring(x, gv_ground(x, z) + 0.06f, z, 2.4f, 1.4f, FACTION[e->b]);
      /* fall through */
    case GS_EV_RUIN:
      if (e->kind == GS_EV_RUIN && e->b && NGRAVE < GRAVES) grave_at(x, z, e->c);
      if (e->kind == GS_EV_RUIN && e->a >= 0 && e->a < GS_MAX_SETTLE && (e->b || near_view(x, z, VIEW_R))) wrecked(&g->st[e->a], e->b);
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
      for (int k = 0; k < 6; k++)
        add_puff(x + (frand() - 0.5f) * 0.4f, gv_ground(x, z) + 0.35f, z + (frand() - 0.5f) * 0.4f, (frand() - 0.5f) * 1.2f, 0.6f + frand() * 0.6f,
                 (frand() - 0.5f) * 1.2f, 0.5f, 0.09f, rgb(1.0f, 0.6f, 0.25f), true);
      break;
    case GS_EV_LEADER: add_ring(x, gv_ground(x, z) + 0.06f, z, 1.8f, 1.4f, e->b ? FACTION[1] : rgb(1.0f, 0.82f, 0.3f)); break;
    case GS_EV_CLEAR:
      START[START_I].x = x, START[START_I].z = z, START[START_I].t = V.time, START_I = (START_I + 1) % STARTS;
      for (int k = 0; k < 9; k++)
        add_puff(x + (frand() - 0.5f) * 0.6f, gv_ground(x, z) + 0.2f + frand() * 0.5f, z + (frand() - 0.5f) * 0.6f, (frand() - 0.5f) * 1.4f, 1.2f + frand(), (frand() - 0.5f) * 1.4f, 0.8f, 0.12f + frand() * 0.03f, rgb(0.15f + 0.2f * frand(), 0.36f, 0.06f), false);
      break;
    case GS_EV_WEARY:
      for (int k = 0; k < 5; k++)
        add_puff(x + (frand() - 0.5f) * 0.3f, gv_ground(x, z) + 0.3f, z + (frand() - 0.5f) * 0.3f, 0, 0.35f + frand() * 0.2f, 0, 1.4f, 0.16f, rgb(0.5f, 0.55f, 0.65f), true);
      break;
    default: break;
    }
  }
  /* battles keep throwing a spark or two */
  for (int i = 0; i < g->nwk; i += 1) {
    const gs_walker *w = &g->wk[i];
    if (w->alive && (w->state == GS_W_BATTLE || w->state == GS_W_SIEGE) && (g->tick + (uint32_t)i) % 12 == 0)
      add_puff(w->x, gv_ground(w->x, w->z) + 0.35f, w->z, (frand() - 0.5f), 0.8f, (frand() - 0.5f), 0.4f, 0.07f, rgb(1.0f, 0.7f, 0.3f), true);
  }
  /* a home just taken burns a while, then smokes */
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    float age = V.time - AL[i].taken;
    bool alight = s->alive && s->burn > 0; /* (a champion's fire, or a mountain's) */
    if (alight) age = 6;
    if (!s->alive || (AL[i].taken <= 0 && !alight) || age > 24 || (g->tick + (uint32_t)i) % (age < 15 ? 4 : 10)) continue;
    if (!near_view((float)s->tx, (float)s->tz, 24)) continue;
    /* out of its windows and off its roof, each place taking and dying down in its own time, its smoke over it */
    float hw = gm_home_half(s->tier) * HOME_S * 0.85f, g0 = gv_ground((float)s->tx + 0.5f, (float)s->tz + 0.5f);
    for (int q = 0; q < SPOTS * 2; q++) {
      bool roof = q < SPOTS;
      if (q % SPOTS >= (roof ? ON[s->tier][kind_of(s)].nroof : ON[s->tier][kind_of(s)].nwin)) continue;
      float x, y, z, ox, oy, oz, from = roof ? 0.4f + 3.0f * hash2(q, i) : 1.2f * hash2(i, q), to = roof ? 11.0f + 5.0f * hash2(i * 3, q) : 8.0f + 5.0f * hash2(q, i * 5);
      if (!spot_at(s, roof, q % SPOTS, &x, &y, &z, &ox, &oy, &oz) || age < from || age > to + 5) continue;
      float k = fminf(1, (age - from) * 0.9f) * fminf(1, fmaxf(0, to - age) * 0.5f), sz = (roof ? 0.95f : 0.60f) * (0.5f + 0.5f * k) * (0.85f + 0.3f * frand());
      x += ox * 0.03f + (frand() - 0.5f) * 0.10f, z += oz * 0.03f + (frand() - 0.5f) * 0.10f, y += oy * 0.02f - (roof ? 0.08f : 0.04f);
      if (k > 0.05f && frand() < 0.55f) fx_flame(x, y, z, sz, 0.55f + 0.25f * frand());
      if (frand() < (age > to ? 0.10f : 0.07f)) fx_smoke(x, y + sz * 0.8f, z, 1.0f, roof ? 0.75f : 0.5f, 2.8f, 0.13f, age > to ? 0.45f : 0.8f);
    }
    if (age < 15 && frand() < 0.5f) add_puff((float)s->tx + 0.5f + hw, g0 + 0.5f, (float)s->tz + 0.5f + hw, 0, 0.1f, 0, 2.2f, 3.4f, rgb(0.045f, 0.017f, 0.004f), true); /* its light on all about it, slow to come and go */
  }
  /* smoke from the hearths of the bigger homes */
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive || s->tier < 2 || s->tier > 4 || !s->pop || (g->tick + (uint32_t)i * 7) % 11) continue;
    const float *CH = HEARTH[s->tier][kind_of(s)];
    float ox = CH[0], oz = CH[2], yw = home_turn(s), cs = cosf(yw), sn = sinf(yw);
    float x = (float)s->tx + 0.5f + ox * cs + oz * sn, z = (float)s->tz + 0.5f - ox * sn + oz * cs;
    add_puff(x, gv_ground((float)s->tx + 0.5f, (float)s->tz + 0.5f) + CH[1], z, 0.14f + 0.10f * frand(), 0.34f, 0.08f + 0.08f * frand(), 3.0f, 0.24f, rgb(0.84f, 0.83f, 0.82f), false);
  }
}
static float BEACON_Y, BEACON_A; /* the pillar of light where the Groundswell will rise: how bright */
/* of soft beads strung up it, so that it stands on the ground with no edge */
#define BEADS 22
static void pillar(int *n, float x, float y, float z, float w, float a, t3_quat q) {
  if (a < 0.01f) return;
  for (int k = 0; k < BEADS; k++) {
    float u = (float)k / BEADS, h = w * 0.45f + (float)k * w * 0.36f, b = a * 0.20f * (1 - u * 0.5f) * (0.9f + 0.1f * sinf(V.time * 3 - (float)k * 0.9f));
    put_q(V.puff_add, (*n)++, x, y + h, z, q, w * (0.75f + 0.25f * u), w, 1, rgb(1.0f * b, 0.70f * b, 0.28f * b));
    put_q(V.puff_add, (*n)++, x, y + h, z, q, w * 0.26f, w, 1, rgb(1.6f * b, 1.2f * b, 0.6f * b));
  }
}
/* what drifts in a season's air: snow, leaves off the trees, fireflies */
static void frame_air(float dt) {
  static float owed;
  float rate = SEASON == GW_SNOW ? 26 : SEASON == GW_AUTUMN ? 6 : SEASON == GW_DUSK || SEASON == GW_NIGHT || SEASON == GW_MARSH ? 4 : 0;
  owed = fminf(owed + rate * dt, 4);
  for (; owed >= 1; owed--) {
    float x = V.at[0] + OFF + (frand() - 0.5f) * 34 * Z, z = V.at[2] + OFF + (frand() - 0.5f) * 34 * Z, y;
    if (x < 2 || z < 2 || x > GS_W - 2 || z > GS_W - 2) continue;
    y = fmaxf(gv_ground(x, z), GS_SEA * GV_UNIT);
    if (SEASON == GW_SNOW) add_puff(x, y + 5, z, 0.35f + frand() * 0.3f, -0.8f - frand() * 0.5f, 0.2f, 4.5f, 0.17f, rgb(0.95f, 0.97f, 1.0f), false);
    else if (y < 1) continue;
    else if (SEASON == GW_AUTUMN) add_puff(x, y + 2.6f, z, 0.5f + frand() * 0.5f, -0.35f - frand() * 0.2f, 0.4f * frand(), 4.0f, 0.17f, frand() < 0.5f ? rgb(0.80f, 0.30f, 0.05f) : rgb(0.85f, 0.52f, 0.08f), false);
    else add_puff(x, y + 0.4f + frand() * 1.2f, z, (frand() - 0.5f) * 0.5f, 0.10f + frand() * 0.15f, (frand() - 0.5f) * 0.5f, 3.5f, 0.15f, rgb(1.0f, 0.82f, 0.30f), true);
  }
}
static void frame_effects(float dt) {
  frame_air(dt);
  int na = 0, nd = 0;
  float shx, shz, sh = fx_shaft(&shx, &shz);
  t3_quat pq = t3_quat_from_euler((t3_euler){ -PITCH, gv_yaw(), 0, T3_YXZ });
  pillar(&na, GS_MID, BEACON_Y, GS_MID, 5.0f, BEACON_A, pq);
  for (int i = 0, n = 0; i < WG->nwk && n < HEROES; i++) /* a champion goes in a light of its own */
    if (WG->wk[i].alive && WG->wk[i].hero && near_view(WG->wk[i].x, WG->wk[i].z, VIEW_R)) n++, pillar(&na, WG->wk[i].x, gv_ground(WG->wk[i].x, WG->wk[i].z), WG->wk[i].z, 2.6f, 0.75f, pq);
  pillar(&na, shx, sh > 0 ? gv_ground(shx, shz) : 0, shz, 2.4f, sh * 0.9f, pq);
  float yaw = gv_yaw(), pitch = PITCH;
  t3_quat bq = t3_quat_from_euler((t3_euler){ -pitch, yaw, 0, T3_YXZ });
  for (int i = 0; i < V.npuff;) {
    puff *p = &V.puffs[i];
    p->t += dt;
    if (p->t >= p->life) { V.puffs[i] = V.puffs[--V.npuff]; continue; }
    p->x += p->vx * dt, p->y += p->vy * dt, p->z += p->vz * dt;
    p->vy -= p->add ? 0 : p->size < 0.16f ? 5.5f * dt : 0.1f * dt;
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
/* close by a home in trouble the view draws back a little, and up to take the home in, for as long as it lasts */
static struct { float a, dx, dz; } PULL;
static void trouble_by(const gs_world *g, const gv_ui *ui, float dt) {
  float bd = 8 * 8, dx = 0, dz = 0;
  bool on = false;
  for (int i = 0; i < g->nst && ui->zoom < 0.6f; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive || !((AL[i].on && V.time - AL[i].t0 > 0.6f) || (AL[i].taken > 0 && V.time - AL[i].taken < 16))) continue;
    float x = (float)s->tx + 0.5f - ui->cam_x, z = (float)s->tz + 0.5f - ui->cam_z, d = x * x + z * z;
    if (d < bd) bd = d, dx = x, dz = z, on = true;
  }
  if (on) PULL.dx += (dx - PULL.dx) * (PULL.a < 0.02f ? 1 : fminf(1, dt * 0.8f)), PULL.dz += (dz - PULL.dz) * (PULL.a < 0.02f ? 1 : fminf(1, dt * 0.8f));
  PULL.a += ((on ? 1.0f : 0.0f) - PULL.a) * fminf(1, dt * (on ? 0.9f : 0.5f));
}
static void frame_camera(const gs_world *g, const gv_ui *ui, float dt) {
  trouble_by(g, ui, dt);
  float cam_x = ui->cam_x + PULL.dx * 0.62f * PULL.a, cam_z = ui->cam_z + PULL.dz * 0.62f * PULL.a;
  Z = (ui->zoom > 0.1f ? ui->zoom : 1) + (ui->zoom < 0.6f ? 0.24f * PULL.a : 0);
  float goal = PI * 0.25f + (float)ui->quarter * PI * 0.5f;
  V.yaw += (goal - V.yaw) * fminf(1, dt * 7);
  float ground = gv_ground(cam_x, cam_z);
  if (ground < GS_SEA * GV_UNIT) ground = GS_SEA * GV_UNIT;
  V.cam_y += (ground - V.cam_y) * fminf(1, dt * 2.0f);
  V.at[0] = cam_x - OFF, V.at[1] = V.cam_y, V.at[2] = cam_z - OFF;
  V.eye[0] = V.at[0] + sinf(V.yaw) * cosf(PITCH) * DIST * ZOOM * Z;
  V.eye[1] = V.at[1] + sinf(PITCH) * DIST * ZOOM * Z;
  V.eye[2] = V.at[2] + cosf(V.yaw) * cosf(PITCH) * DIST * ZOOM * Z;
  cw_node3d_set_position(V.cam, (t3_vec3){ V.eye[0], V.eye[1], V.eye[2] });
  cw_node3d_look_at(V.cam, (t3_vec3){ V.at[0], V.at[1], V.at[2] }, (t3_vec3){ 0, 1, 0 });
  /* the sun's shadow camera follows the view (a little up it: more of it is seen there) */
  if (cw_node_valid(V.sun)) {
    float ax = V.at[0] - sinf(V.yaw) * 4, az = V.at[2] - cosf(V.yaw) * 4;
    cw_node3d_set_position(V.sun, (t3_vec3){ ax + V.sun_dir[0] * 60, V.at[1] + V.sun_dir[1] * 60, az + V.sun_dir[2] * 60 });
    cw_node3d_look_at(V.sun, (t3_vec3){ ax, V.at[1], az }, (t3_vec3){ 0, 1, 0 });
    static float ext;
    float want = 27.0f * Z;
    if (fabsf(want - ext) > 0.5f) ext = want, cw_node_set(V.sun, "shadow_extent", cw_val_float(want));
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
  for (float t = DIST * Z * 0.5f; t < DIST * Z * 2.0f; t += 0.08f) {
    float x = V.eye[0] + d[0] * t + OFF, y = V.eye[1] + d[1] * t, z = V.eye[2] + d[2] * t + OFF;
    if (x < 0 || z < 0 || x >= GS_W || z >= GS_W) continue;
    if (y <= fmaxf(gv_ground(x, z), GS_SEA * GV_UNIT)) { *ox = x, *oz = z; return true; }
  }
  return false;
}

/* how far from the eye the cursor lies (metres along the view): what the miniature blur keeps sharp */
float gv_focus(const gv_ui *ui, float dt) {
  static float at;
  float f[3], r[3], u[3];
  basis(f, r, u);
  float x = ui->cur_x - OFF, z = ui->cur_z - OFF, y = gv_ground(ui->cur_x, ui->cur_z);
  float d = (x - V.eye[0]) * f[0] + (y - V.eye[1]) * f[1] + (z - V.eye[2]) * f[2];
  if (d < DIST * Z * 0.75f || d > DIST * Z * 1.35f) d = DIST * Z; /* (off the screen, or no cursor yet) */
  if (at < 1) at = d;
  at += (d - at) * fminf(1, dt * 4);
  return at;
}

/* ── the frame ───────────────────────────────────────────────────────── */
void gv_reset(void) {
  memset(BODY, 0, sizeof BODY);
  V.first = true;
  V.npuff = V.nring = 0, NWRECK = 0;
  fx_reset();
  NGRAVE = NLEFT = LEFT_I = 0;
  memset(FLED, 0, sizeof FLED);
  V.beacon_a = 0;
  memset(V.bborn, 0xff, sizeof V.bborn);
  memset(V.anim, 0, sizeof V.anim);
}
void gv_stone(float x, float z, bool fresh) {
  if (NGRAVE >= GRAVES) return;
  GRAVE[NGRAVE].ox = x, GRAVE[NGRAVE].oz = z;
  GRAVE[NGRAVE].x = x, GRAVE[NGRAVE].z = z, GRAVE[NGRAVE].yaw = PI * 0.25f + (frand() - 0.5f) * 0.4f, GRAVE[NGRAVE].t = V.time - (fresh ? 0 : 1000), GRAVE[NGRAVE].faction = 0;
  NGRAVE++;
}
int gv_villagers(void) { return V.c_villagers; }
void gv_part(const char *what, bool on) {
  for (int k = 0; k < GROWN; k++) {
    bool tree = k < FIRST_LOW, low = low_of(k);
    if ((!strcmp(what, "trees") && tree) || (!strcmp(what, "bushes") && low) || (!strcmp(what, "grass") && k >= FIRST_GRASS && !low)) GROW[k]->mesh.base.visible = on;
    if (!strcmp(what, "leafshade") && (tree || low)) GROW[k]->mesh.base.cast_shadow = on;
  }
  t3_instanced_mesh *const ALL[] = { V.body, V.smock, V.sash, V.sleeve, V.legs, V.shins, V.head, V.arms, V.blob, V.hair[0], V.hair[1], V.hair[2], V.hair[3], V.hair[4], V.gown };
  for (int i = 0; i < 14; i++) if (!strcmp(what, "people")) ALL[i]->mesh.base.visible = on;
  for (int i = 0; i < 14; i++) if (!strcmp(what, "folkshade") && (i == 0 || i == 1 || i == 4 || i >= 7)) FOLK[i].im->mesh.base.cast_shadow = on;
  for (int b = 0; b < GS_CHUNKS * GS_CHUNKS; b++) if (!strcmp(what, "landshade")) V.land[0][b]->base.cast_shadow = on;
  if (!strcmp(what, "shadow")) cw_node_set(V.sun, "shadow", cw_val_bool(on));
  if (!strcmp(what, "land")) V.land_mat->visible = on;
  if (!strcmp(what, "water")) V.water_mat->visible = on;
  for (int t = 1; t <= GS_TIERS; t++)
    for (int kd = 0; kd < KINDS; kd++)
      for (int q = 0; q < HM[t][kd].n; q++) if (!strcmp(what, "homes")) HM[t][kd].part[q]->mesh.base.visible = on;
}
void gv_counts(int *land_chunks, int *water_chunks, int *walkers, int *buildings, int *trees) {
  *land_chunks = V.c_land, *water_chunks = V.c_water, *walkers = V.c_walkers, *buildings = V.c_bld, *trees = V.c_trees;
}

static void frame_land(const gs_world *g, float dt) {
  fx_spot sp[GS_ACTS];
  int nsp = fx_moving(g, sp, GS_ACTS);
  V.heaving = nsp > 0;
  gs_world *gw = (gs_world *)g; /* the view takes the rules' dirty marks (the only write it makes) */
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      if (!gw->land_dirty[cz][cx] && !V.first) continue;
      gw->land_dirty[cz][cx] = 0;
      target_chunk(g, cx, cz);
    }
  if (V.first) {
    memcpy(V.RH, V.TH, sizeof V.RH), memcpy(V.RO, V.TO, sizeof V.RO), memcpy(V.RC, V.TC, sizeof V.RC), memcpy(V.RM, V.TM, sizeof V.RM);
    for (int cz = 0; cz < GS_CHUNKS; cz++)
      for (int cx = 0; cx < GS_CHUNKS; cx++) V.anim[cz][cx].on = false, V.chunk_ver[cz][cx]++, land_verts(cx, cz, 0, RP, 0, RP);
    return;
  }
  /* where a power moves the ground, its waves run over it */
  for (int q = 0; q < nsp; q++)
    for (int cz = clampi((int)(sp[q].z - sp[q].r) / GS_CHUNK, 0, GS_CHUNKS - 1); cz <= clampi((int)(sp[q].z + sp[q].r) / GS_CHUNK, 0, GS_CHUNKS - 1); cz++)
      for (int cx = clampi((int)(sp[q].x - sp[q].r) / GS_CHUNK, 0, GS_CHUNKS - 1); cx <= clampi((int)(sp[q].x + sp[q].r) / GS_CHUNK, 0, GS_CHUNKS - 1); cx++) {
        int w = GS_CHUNK * SUB, i0 = clampi((int)((sp[q].x - sp[q].r) * SUB), cx * w, cx * w + w), i1 = clampi((int)((sp[q].x + sp[q].r) * SUB), cx * w, cx * w + w),
            j0 = clampi((int)((sp[q].z - sp[q].r) * SUB), cz * w, cz * w + w), j1 = clampi((int)((sp[q].z + sp[q].r) * SUB), cz * w, cz * w + w);
        if (!near_view(sp[q].x, sp[q].z, VIEW_R + sp[q].r)) continue;
        rect *r = &V.anim[cz][cx];
        if (!r->on) *r = (rect){ i0, i1, j0, j1, true };
        r->i0 = r->i0 < i0 ? r->i0 : i0, r->i1 = r->i1 > i1 ? r->i1 : i1, r->j0 = r->j0 < j0 ? r->j0 : j0, r->j1 = r->j1 > j1 ? r->j1 : j1;
      }
  float k = 1 - expf(-dt * 11.0f);
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      rect *r = &V.anim[cz][cx];
      if (!r->on) continue;
      bool still = true;
      for (int j = r->j0; j <= r->j1; j++)
        for (int i = r->i0; i <= r->i1; i++) {
          V.RO[j][i] += (V.TO[j][i] - V.RO[j][i]) * k, V.RC[j][i] += (V.TC[j][i] - V.RC[j][i]) * k, V.RM[j][i] += (V.TM[j][i] - V.RM[j][i]) * k;
          if (fabsf(V.TM[j][i] - V.RM[j][i]) < 0.01f) V.RM[j][i] = V.TM[j][i];
          else still = false;
          if (fabsf(V.TO[j][i] - V.RO[j][i]) < 0.01f) V.RO[j][i] = V.TO[j][i];
          else still = false;
          if (fabsf(V.TC[j][i] - V.RC[j][i]) < 0.01f) V.RC[j][i] = V.TC[j][i];
          else still = false;
          float d = V.TH[j][i] - V.RH[j][i];
          if (fabsf(d) < 0.003f) V.RH[j][i] = V.TH[j][i];
          else V.RH[j][i] += d * k, still = false;
        }
      /* the vertices over those samples, and two round them (their normals and shade), in this chunk and the next */
      int i0 = r->i0 - 2, i1 = r->i1 + 2, j0 = r->j0 - 2, j1 = r->j1 + 2, w = GS_CHUNK * SUB;
      for (int b = clampi((j0 - 1) / w, 0, GS_CHUNKS - 1); b <= clampi(j1 / w, 0, GS_CHUNKS - 1); b++)
        for (int a = clampi((i0 - 1) / w, 0, GS_CHUNKS - 1); a <= clampi(i1 / w, 0, GS_CHUNKS - 1); a++) {
          V.chunk_ver[b][a]++;
          land_verts(a, b, i0, i1, j0, j1);
        }
      if (still) r->on = false;
    }
}
/* the reach, easing to the rules' (a few times a second: it moves as the people do) */
static void frame_reach(const gs_world *g, const gv_ui *ui, float dt) {
  V.reach_show += ((ui->reach ? 1.0f : 0.0f) - V.reach_show) * fminf(1, dt * 4);
  /* the line itself only when the cursor comes near it, or past it */
  static float line;
  int cx = clampi((int)ui->cur_x, 0, GS_W - 1), cz = clampi((int)ui->cur_z, 0, GS_W - 1);
  float inside = ((float)g->reach[0][cz][cx] - 128) / 24.0f; /* tiles */
  line += ((ui->reach && ui->cursor && (ui->edge || inside < 1.6f) ? 1.0f : 0.0f) - line) * fminf(1, dt * 3);
  float unit[4] = { GV_UNIT, line, V.reach_show, V.time };
  cw_surface_set_global("gsland", "unit", unit, 4);
  unit[3] = fminf(1, fx_tide(g) * 4);
  cw_surface_set_global("gswater", "unit", unit, 4);
  if (!V.first && --V.reach_wait > 0) return;
  V.reach_wait = 4;
  bool changed = V.first;
  for (int f = 0; f < GS_FACTIONS; f++) {
    const uint8_t *src = &g->reach[f][0][0];
    uint8_t *dst = V.reach_px + f;
    for (int i = 0; i < GS_W * GS_W; i++, dst += 4) {
      int d = (int)src[i] - (int)*dst;
      if (!d) continue;
      changed = true;
      *dst = V.first ? src[i] : (uint8_t)((int)*dst + (d > 3 || d < -3 ? d * 3 / 8 : d > 0 ? 1 : -1));
    }
  }
  if (fx_paint(g, V.reach_px, V.first)) changed = true;
  if (changed) memcpy(V.reach->pixels, V.reach_px, sizeof V.reach_px), V.reach->version++;
}

void gv_frame(const gs_world *g, const gv_ui *ui, float alpha, float dt) {
  WG = g;
  V.time += dt;
  V.c_land = V.c_water = 0;
  {
    cw_sky_state sky;
    cw_sky_get_state(cw_scene_app_tree(), &sky);
    if (sky.active) V.sun_dir[0] = sky.sun_direction.x, V.sun_dir[1] = sky.sun_direction.y, V.sun_dir[2] = sky.sun_direction.z;
    V.sun_dir[3] = V.time;
    cw_surface_set_global("gswater", "sun", V.sun_dir, 4);
    cw_surface_set_global("gssway", "time", &V.time, 1);
  }
  frame_land(g, dt);
  /* the water */
  ease_flow(g, dt);
  /* a chunk's edge is worked out from its neighbours' water as well as its own, and from how far a tide is in: so while
   * a tide is in, when a chunk's water moves its neighbours are built again too; and every chunk whose tide is not the
   * tide now. Else the two sides of a chunk's edge disagree, and the ground shows through the water in a long straight
   * line. (Out of a tide the sea moves by so little that the two sides cannot be seen to differ) */
  static uint8_t NEIGH[GS_CHUNKS][GS_CHUNKS];
  static float BUILT_RUN[GS_CHUNKS][GS_CHUNKS];
  const float run = fx_tide(g);
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      gs_world *gw = (gs_world *)g;
      if (!V.first && !near_view(((float)cx + 0.5f) * GS_CHUNK, ((float)cz + 0.5f) * GS_CHUNK, VIEW_R + 24)) continue; /* (what is out of sight waits) */
      if (!V.first && ((int)(V.time * 60) + cx + cz * 3) % 6 && !near_view(((float)cx + 0.5f) * GS_CHUNK, ((float)cz + 0.5f) * GS_CHUNK, VIEW_R + 3)) continue; /* (and what is just out of it takes turns) */
      if (g->phase == GS_OMEN || g->phase == GS_RISING) { float ox = ((float)cx + 0.5f) * GS_CHUNK - GS_MID, oz = ((float)cz + 0.5f) * GS_CHUNK - GS_MID; if (ox * ox + oz * oz < 44 * 44 && gs_seconds_left(g) < 28) gw->water_dirty[cz][cx] = 1; }
      if (gw->water_dirty[cz][cx] && run > 0)
        for (int j = -1; j <= 1; j++)
          for (int i = -1; i <= 1; i++)
            if ((i || j) && cz + j >= 0 && cx + i >= 0 && cz + j < GS_CHUNKS && cx + i < GS_CHUNKS) NEIGH[cz + j][cx + i] = 1;
      if (gw->water_dirty[cz][cx] || NEIGH[cz][cx] || BUILT_RUN[cz][cx] != run || V.first)
        gw->water_dirty[cz][cx] = 0, NEIGH[cz][cx] = 0, BUILT_RUN[cz][cx] = run, build_water(g, cx, cz);
    }
  frame_reach(g, ui, dt);
  frame_camera(g, ui, dt);
  { /* what hides the cursor thins; a home it stands on does not */
    static float show;
    int tx = clampi((int)ui->cur_x, 0, GS_W - 1), tz = clampi((int)ui->cur_z, 0, GS_W - 1);
    /* (only when a roof or a wood truly stands between: out from the cursor toward the eye, is the line under a top?) */
    bool hidden = false;
    for (int q = 1; q <= 7 && !hidden; q++) {
      int hx = tx + (int)lrintf(sinf(V.yaw) * (float)q), hz = tz + (int)lrintf(cosf(V.yaw) * (float)q);
      if (hx < 0 || hz < 0 || hx >= GS_W || hz >= GS_W) break;
      float line = gv_ground(ui->cur_x, ui->cur_z) + (float)q * tanf(PITCH), top = -9;
      if (g->occ[hz][hx] && g->claim[hz][hx] && g->st[g->claim[hz][hx] - 1].alive) top = gm_home_top(g->st[g->claim[hz][hx] - 1].tier) * HOME_S * 0.8f;
      else if (g->wood[hz][hx] && !g->claim[hz][hx]) top = 3.4f;
      hidden = gv_ground((float)hx + 0.5f, (float)hz + 0.5f) + top > line;
    }
    show += ((ui->cursor && hidden && !g->occ[tz][tx] ? 1.0f : 0.0f) - show) * fminf(1, dt * 6);
    float at[4] = { ui->cur_x - OFF, gv_ground(ui->cur_x, ui->cur_z), ui->cur_z - OFF, 1.7f }, eye[4] = { V.eye[0] - V.at[0], V.eye[1] - V.at[1], V.eye[2] - V.at[2], show };
    float l = sqrtf(eye[0] * eye[0] + eye[1] * eye[1] + eye[2] * eye[2]) + 1e-5f;
    eye[0] /= l, eye[1] /= l, eye[2] /= l;
    static const char *const GHOSTS[2] = { "gssway", "gsghost" };
    for (int i = 0; i < 2; i++) cw_surface_set_global(GHOSTS[i], "at", at, 4), cw_surface_set_global(GHOSTS[i], "eye", eye, 4);
  }
  frame_walkers(g, alpha);
  frame_paths(g);
  frame_alarms(g, dt);
  frame_villagers(g);
  frame_life(g, dt);
  frame_buildings(g, ui, dt);
  frame_trees(g);
  frame_glow(g, ui);
  frame_zone(g, ui);
  frame_ways(g, ui, alpha);
  frame_effects(dt);
  fx_frame(g, ui, V.at, VIEW_R, V.yaw, PITCH, dt);
  /* the cursor: a ring on the point A and B shape and a soft beam over it; dull where nothing may be shaped, red over
   * a home that would fall */
  {
    float px = (float)ui->pt_x, pz = (float)ui->pt_z, y = fmaxf(gv_ground(px, pz), GS_SEA * GV_UNIT);
    float pulse = ui->shaping ? 1.15f + 0.10f * sinf(V.time * 9) : 1.0f + 0.04f * sinf(V.time * 3);
    set_obj(V.cursor_ring, px, y + 0.07f, pz, pulse, V.time * 0.6f, ui->cursor);
    set_obj(V.cursor_beam, px, y, pz, 1, 0, ui->cursor && !ui->barred);
    t3_material *rm = V.cursor_ring->materials[0];
    rm->color = ui->guard > 0 ? rgb(1.0f, 0.10f, 0.05f) : ui->barred ? rgb(0.35f, 0.35f, 0.40f) : ui->shaping > 0 ? rgb(1.0f, 0.72f, 0.2f) : ui->shaping < 0 ? rgb(0.25f, 0.65f, 1.0f) : rgb(1.0f, 1.0f, 1.0f);
  }
  {
    float gx = floorf(ui->cur_x) + 0.5f, gz = floorf(ui->cur_z) + 0.5f, y = gv_ground(gx, gz);
    set_obj(V.ghost_pole, gx, y, gz, 1, 0, ui->placing_flag);
    set_obj(V.ghost_cloth, gx, y + 2.75f, gz, 1.4f, V.yaw + PI * 0.12f, ui->placing_flag);
    if (ui->placing_flag) t3_object_set_scale(V.ghost_pole, 2.2f, 3.2f, 2.2f);
  }
  /* the rival's hand: over the ground it is at work on, dipping as it shapes */
  {
    V.hand_a += ((ui->hand ? 1.0f : 0.0f) - V.hand_a) * fminf(1, dt * 3);
    V.hand_dip += ((ui->hand_shaping ? 1.0f : 0.0f) - V.hand_dip) * fminf(1, dt * 8);
    bool on = V.hand_a > 0.02f;
    float y = on ? fmaxf(gv_ground(ui->hand_x, ui->hand_z), GS_SEA * GV_UNIT) : 0;
    float up = 2.1f - 1.05f * V.hand_dip + 0.12f * sinf(V.time * 1.7f);
    set_obj(V.hand, ui->hand_x, y + up, ui->hand_z, 1.15f * V.hand_a, V.yaw + 0.3f, on);
    set_obj(V.hand_ring, ui->hand_x, y + 0.08f, ui->hand_z, V.hand_a * (1.0f + 0.3f * V.hand_dip), V.time * -0.5f, on);
    set_obj(V.hand_beam, ui->hand_x, y, ui->hand_z, 1, 0, on);
    if (on) t3_object_set_scale(V.hand_beam, 1 + V.hand_dip, up, 1 + V.hand_dip);
  }
  /* the Groundswell: a pillar of light where it will rise */
  {
    float want = g->phase >= GS_OMEN && g->phase <= GS_CLASH ? 1.0f : 0.0f;
    V.beacon_a += (want - V.beacon_a) * fminf(1, dt * 0.6f);
    bool on = V.beacon_a > 0.01f;
    float y = on ? fmaxf(gv_ground(GS_MID, GS_MID), GS_SEA * GV_UNIT) : 0, a = V.beacon_a * (0.8f + 0.2f * sinf(V.time * 1.1f));
    BEACON_Y = y, BEACON_A = on ? a : 0;
  }
  V.first = false;
}

/* ── start up ────────────────────────────────────────────────────────── */
/* a chunk's mesh never leaves its column of the world: its bounds are set once */
static void bound(t3_geometry *geo, int cx, int cz) {
  geo->has_bounding_sphere = true;
  geo->bounding_sphere.center = (t3_vec3){ ((float)cx + 0.5f) * GS_CHUNK - OFF, 2.4f, ((float)cz + 0.5f) * GS_CHUNK - OFF };
  geo->bounding_sphere.radius = GS_CHUNK * 0.7072f + 5.5f;
}
/* n panes of m x m vertices each, coloured a vertex (written every frame) */
static t3_geometry *panes(int n, int m) {
  t3_geometry *geo = t3_geometry_new();
  int nv = n * m * m, k = 0;
  float *zero = calloc((size_t)nv * 3, sizeof(float));
  t3_geometry_set_attribute(geo, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
  t3_geometry_set_attribute(geo, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, zero, nv, 3));
  free(zero);
  uint16_t *idx = malloc(sizeof(uint16_t) * (size_t)(n * (m - 1) * (m - 1) * 6));
  for (int t = 0; t < n; t++)
    for (int b = 0; b + 1 < m; b++)
      for (int a = 0; a + 1 < m; a++) {
        uint16_t v0 = (uint16_t)(t * m * m + b * m + a), v1 = (uint16_t)(v0 + 1), v2 = (uint16_t)(v0 + m), v3 = (uint16_t)(v2 + 1);
        idx[k++] = v0, idx[k++] = v2, idx[k++] = v1, idx[k++] = v1, idx[k++] = v2, idx[k++] = v3;
      }
  t3_geometry_set_index(geo, t3_attribute_new(T3_UINT16, idx, k, 1));
  free(idx);
  return geo;
}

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
  V.sea = sea_texture();
  V.soft = soft_texture();
  V.reach = t3_data_texture_new(GS_W, GS_W, V.reach_px);
  V.paths = t3_data_texture_new(PT, PT, PATHS);
  V.paths->mag_filter = V.paths->min_filter = T3_LINEAR, V.paths->wrap_s = V.paths->wrap_t = T3_REPEAT;
  V.reach->mag_filter = V.reach->min_filter = T3_LINEAR;
  {
    static const cw_surface_param sp[] = { { "wind", CW_SURFACE_VEC4, .value = { 0.05f, 0.4f, 1, 0 } }, { "time", CW_SURFACE_FLOAT }, { "at", CW_SURFACE_VEC4 }, { "eye", CW_SURFACE_VEC4 }, { "leaf", CW_SURFACE_TEXTURE }, { "frost", CW_SURFACE_FLOAT } };
    static const cw_surface_param kp[] = { { "noise", CW_SURFACE_TEXTURE } };
    cw_surface_register(&(cw_surface_desc){ .name = "gscloth", .params = kp, .param_count = 1 });
    static const cw_surface_param gp[] = { { "at", CW_SURFACE_VEC4 }, { "eye", CW_SURFACE_VEC4 }, { "frost", CW_SURFACE_FLOAT } };
    cw_surface_register(&(cw_surface_desc){ .name = "gsghost", .params = gp, .param_count = 3 });
    cw_surface_register(&(cw_surface_desc){ .name = "gssway", .params = sp, .param_count = 6, .moves_vertices = true });
  }
  /* the land */
  {
    static const cw_surface_param lp[] = { { "noise", CW_SURFACE_TEXTURE }, { "reach", CW_SURFACE_TEXTURE }, { "lay", CW_SURFACE_TEXTURE }, { "grassc", CW_SURFACE_TEXTURE }, { "grassn", CW_SURFACE_TEXTURE }, { "rockc", CW_SURFACE_TEXTURE }, { "rockn", CW_SURFACE_TEXTURE }, { "soilc", CW_SURFACE_TEXTURE }, { "sandc", CW_SURFACE_TEXTURE }, { "unit", CW_SURFACE_VEC4, .value = { 0.78f, 0, 0, 0 } }, { "turf", CW_SURFACE_VEC4 }, { "cover", CW_SURFACE_VEC4 } };
    cw_surface_register(&(cw_surface_desc){ .name = "gsland", .params = lp, .param_count = 12 });
    V.land_mat = t3_mesh_standard_material_new(0xffffff);
    V.land_mat->roughness = 0.94f;
    cw_surface_apply(V.land_mat, "gsland");
    cw_surface_set_texture(V.land_mat, "gsland", "noise", V.noise);
    cw_surface_set_texture(V.land_mat, "gsland", "reach", V.reach);
    cw_surface_set_texture(V.land_mat, "gsland", "lay", V.paths);
    static const char *const LT[6][2] = { { "grassc", "grass" }, { "grassn", "grass" }, { "rockc", "rock" }, { "rockn", "rock" }, { "soilc", "dirt" }, { "sandc", "sand" } };
    for (int i = 0; i < 6; i++) cw_surface_set_texture(V.land_mat, "gsland", LT[i][0], photo(LT[i][1], LT[i][0][strlen(LT[i][0]) - 1]));
    cw_node n = holder("Land");
    for (int cz = 0; cz < GS_CHUNKS; cz++)
      for (int cx = 0; cx < GS_CHUNKS; cx++) {
        V.land_geo[cz][cx] = grid(CV, true);
        bound(V.land_geo[cz][cx], cx, cz);
        V.land[cz][cx] = mesh_in(n, V.land_geo[cz][cx], V.land_mat, true);
        V.land[cz][cx]->base.layers |= GV_DEPTH_FIRST;
        t3_release(V.land_geo[cz][cx]);
      }
    /* under the world's rim: a skirt of sea bed out to the open sea's edge */
    t3_geometry *bed = t3_plane_geometry_new(1400, 1400, 1, 1);
    t3_geometry_rotate_x(bed, -PI * 0.5f);
    t3_geometry_translate(bed, 0, (float)GS_HMIN * GV_UNIT - 0.2f, 0);
    float *zero = calloc(4 * 4, sizeof(float));
    for (int i = 0; i < 4; i++) zero[i * 4 + 1] = 1, zero[i * 4 + 2] = GS_HMIN; /* open sea bed */
    t3_geometry_set_named_attribute(bed, "gs", t3_attribute_new(T3_FLOAT32, zero, 4, 4));
    free(zero);
    t3_mesh *bm = mesh_in(n, bed, V.land_mat, false);
    bm->base.frustum_culled = false;
    t3_release(bed);
  }
  /* the water and the open sea */
  {
    static const cw_surface_param wp[] = {
      { "shallow", CW_SURFACE_COLOR, .value = { 0.20f, 0.56f, 0.49f, 1 } },
      { "deep", CW_SURFACE_COLOR, .value = { 0.010f, 0.120f, 0.215f, 1 } },
      { "sun", CW_SURFACE_VEC4, .value = { 0.5f, 0.7f, 0.3f, 0 } },
      { "ripples", CW_SURFACE_TEXTURE },
      { "sea", CW_SURFACE_TEXTURE },
      { "reach", CW_SURFACE_TEXTURE },
      { "unit", CW_SURFACE_VEC4, .value = { 0.78f, 0, 0, 0 } },
      { "air", CW_SURFACE_VEC4, .value = { 1, 1, 1, 0 } },
    };
    cw_surface_register(&(cw_surface_desc){ .name = "gswater", .params = wp, .param_count = 8 });
    V.water_mat = t3_mesh_standard_material_new(0xffffff);
    V.water_mat->roughness = 0.42f, V.water_mat->metalness = 0;
    V.water_mat->transparent = true, V.water_mat->depth_write = true;
    cw_surface_apply(V.water_mat, "gswater");
    cw_surface_set_texture(V.water_mat, "gswater", "ripples", V.ripples);
    cw_surface_set_texture(V.water_mat, "gswater", "sea", V.sea);
    cw_surface_set_texture(V.water_mat, "gswater", "reach", V.reach);
    cw_node n = holder("Water");
    for (int cz = 0; cz < GS_CHUNKS; cz++)
      for (int cx = 0; cx < GS_CHUNKS; cx++) {
        V.water_geo[cz][cx] = grid(WV, false);
        bound(V.water_geo[cz][cx], cx, cz);
        V.water[cz][cx] = mesh_in(n, V.water_geo[cz][cx], V.water_mat, false);
        V.water[cz][cx]->base.render_order = 1, V.water[cz][cx]->base.receive_shadow = false;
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
      float wd[16] = { 4, 0, 0, 4, 4, 0, 0, 4, 4, 0, 0, 4, 4, 0, 0, 4 };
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
  /* people */
  V.body = inst_lit("People", gm_tunic(), 0.98f, MAX_PEOPLE, true, true, NULL);
  V.smock = inst_lit("Smocks", gm_tunic(), 0.98f, MAX_PEOPLE, true, true, NULL);
  V.sash = inst_lit("Sashes", gm_sash(), 0.98f, MAX_PEOPLE, true, true, NULL);
  V.head = inst_lit("Heads", gm_head(), 0.98f, MAX_PEOPLE, true, true, NULL);
  V.arms = inst_lit("Arms", gm_arm(), 0.98f, MAX_PEOPLE * 2, true, true, NULL);
  V.sleeve = inst_lit("Sleeves", gm_sleeve(), 0.98f, MAX_PEOPLE * 2, true, true, NULL);
  V.legs = inst_lit("Legs", gm_leg(), 0.98f, MAX_PEOPLE * 2, true, true, NULL);
  V.shins = inst_lit("Shins", gm_shin(), 0.98f, MAX_PEOPLE * 2, true, true, NULL);
  V.gown = inst_lit("Gowns", gm_gown(), 0.98f, MAX_PEOPLE, true, true, NULL);
  for (int k = 0; k < 5; k++) {
    static const char *const HN[5] = { "HairShort", "HairLong", "HairBun", "Hats", "Beards" };
    V.hair[k] = inst_lit(HN[k], gm_hair(k), 0.98f, MAX_PEOPLE, true, true, NULL);
  }
  V.bucket = inst_lit("Buckets", gm_bucket(), 0.8f, MAX_PEOPLE, true, true, NULL);
  {
    t3_instanced_mesh *const WOVEN[] = { V.body, V.smock, V.sash, V.sleeve, V.legs, V.shins, V.gown };
    for (int i = 0; i < 7; i++) cw_surface_apply(WOVEN[i]->mesh.materials[0], "gscloth"), cw_surface_set_texture(WOVEN[i]->mesh.materials[0], "gscloth", "noise", V.noise);
  }
  { /* people close to are drawn fine, from further off coarse; only what is big enough to tell casts */
    static const struct { int hair; t3_geometry *(*make)(void); } F[14] = { { -1, gm_tunic }, { -1, gm_tunic }, { -1, gm_sash }, { -1, gm_sleeve }, { -1, gm_leg }, { -1, gm_head }, { -1, gm_arm }, { 0, NULL }, { 1, NULL }, { 2, NULL }, { 3, NULL }, { 4, NULL }, { -1, gm_gown }, { -1, gm_shin } };
    t3_instanced_mesh *const IM[14] = { V.body, V.smock, V.sash, V.sleeve, V.legs, V.head, V.arms, V.hair[0], V.hair[1], V.hair[2], V.hair[3], V.hair[4], V.gown, V.shins };
    gm_coarse = true;
    for (int i = 0; i < 14; i++) {
      FOLK[i].im = IM[i], FOLK[i].geo[0] = IM[i]->mesh.geometry, FOLK[i].geo[1] = F[i].make ? F[i].make() : gm_hair(F[i].hair);
      t3_retain(FOLK[i].geo[0]);
      IM[i]->mesh.base.cast_shadow = i == 0 || i == 1 || i == 4 || i >= 7;
    }
    for (int i = 0; i < 14; i++) FOLK[i].geo[1]->version += 1000; /* (on GL an instanced mesh knows it has another geometry by its version alone: one of the same version would be drawn with the first one's vertices) */
    gm_crowd = true, CROWD_HEAD = gm_head(), CROWD_HEAD->version += 2000, gm_crowd = false;
    gm_far = true;
    for (int i = 0; i < 14; i++) { /* (the head and the hair as from the normal view: they are what is told apart of a person that small) */
      if (i == 5 || !F[i].make) { FOLK[i].geo[2] = FOLK[i].geo[1]; continue; }
      FOLK[i].geo[2] = F[i].make(), FOLK[i].geo[2]->version += 4000;
    }
    gm_far = false;
    gm_coarse = false;
  }
  V.flowers = inst_lit("Flowers", gm_flowers(), 0.9f, 600, false, true, NULL);
  V.gull = inst_lit("Gulls", gm_gull(), 0.8f, 8, true, true, NULL), V.wing = inst_lit("Wings", gm_wing(), 0.8f, 16, true, true, NULL);
  V.boat = inst_lit("Boats", gm_boat(), 0.8f, 6, true, true, NULL);
  V.tail = inst_lit("Tails", gm_tail(), 0.98f, DOGS, false, true, NULL);
  V.washing = inst_lit("Washing", gm_washing(), 0.95f, DOGS, true, true, NULL);
  {
    static const float HANG[4] = { 0.11f, 0.42f, -2.0f, 0 };
    V.wash = inst_lit("Wash", gm_wash(), 0.97f, DOGS, true, true, HANG);
  }
  V.ladder = inst_lit("Ladders", gm_ladder(), 0.95f, DOGS, true, true, NULL), V.planks = inst_lit("Planks", gm_planks(), 0.95f, DOGS, true, true, NULL), V.patch = inst_lit("Patches", gm_patch(), 0.95f, DOGS, true, true, NULL);
  V.bell = inst_lit("Bells", gm_bell(), 0.6f, DOGS, true, true, NULL);
  V.bellpost = inst_lit("BellPosts", gm_bellpost(), 0.95f, DOGS, true, true, NULL);
  V.doorway = inst_lit("Doorways", gm_doorway(), 0.95f, DOGS, false, true, NULL);
  V.dog = inst_lit("Dogs", gm_dog(), 0.95f, DOGS, true, true, NULL);
  V.sheep = inst_lit("Sheep", gm_sheep(), 1.0f, SHEEP, true, true, NULL);
  V.hen = inst_lit("Hens", gm_hen(), 0.95f, SHEEP, true, true, NULL);
  V.stick = inst_lit("Sticks", gm_stick(), 0.95f, MAX_PEOPLE, true, true, NULL);
  V.fork = inst_lit("Forks", gm_fork(), 0.9f, MAX_PEOPLE, true, true, NULL);
  V.grave = inst_lit("Graves", gm_grave(), 0.95f, GRAVES, true, true, NULL);
  V.hoe = inst_lit("Hoes", gm_hoe(), 0.8f, MAX_PEOPLE, true, true, NULL);
  V.sheaf = inst_lit("Sheaves", gm_sheaf(), 0.95f, MAX_PEOPLE, true, true, NULL);
  V.pack = inst_lit("Packs", gm_pack(), 0.95f, MAX_PEOPLE, true, true, NULL);
  V.armour = inst_lit("Armour", gm_armour(), 0.30f, HEROES, true, true, NULL);
  V.armour->mesh.materials[0]->metalness = 0.55f;
  V.cape = inst_lit("Capes", gm_cape(), 0.95f, HEROES, true, true, NULL);
  V.blade = inst_lit("Blades", gm_blade(), 0.6f, HEROES, false, true, NULL);
  V.spear = inst_lit("Spears", gm_spear(), 0.7f, MAX_PEOPLE, true, true, NULL);
  home_models();
  {
    static const float WIND[4] = { 0.055f, 0.28f, 0.34f, 0 };
    LEAVES = t3_mesh_standard_material_new(0xffffff);
    LEAVES->vertex_colors = true, LEAVES->roughness = 0.9f, LEAVES->alpha_test = 0.36f;
    cw_res_texture_set_srgb("tex/leaf.png", true);
    t3_texture *lt = cw_res_texture(cw_res_load("tex/leaf.png", CW_RES_TEXTURE));
    if (lt) lt->anisotropy = 4;
    t3_material_set_map(LEAVES, lt);
    cw_surface_apply(LEAVES, "gssway"), cw_surface_set(LEAVES, "gssway", "wind", WIND, 4);
    if (lt) cw_surface_set_texture(LEAVES, "gssway", "leaf", lt);
  }
  {
    static const float CLOTH[4] = { 0.16f, 0.75f, 0, 1 };
    V.pole = inst_lit("Poles", gm_pole(), 0.8f, GS_MAX_SETTLE + 128, false, true, NULL);
    V.cloth = inst_lit("Flags", gm_cloth(), 0.85f, GS_MAX_SETTLE + 128, true, true, CLOTH);
    { uint8_t px[16]; memset(px, 255, sizeof px); t3_texture *solid = t3_data_texture_new(2, 2, px); cw_surface_set_texture(V.cloth->mesh.materials[0], "gssway", "leaf", solid), cw_surface_set_texture(V.wash->mesh.materials[0], "gssway", "leaf", solid); }
    for (int k = 0; k < GROWN; k++) {
      for (int q = 1; q >= 0; q--) gm_coarse = q, GROW_GEO[k][q] = gm_tree(GROWS[k].kind, GROWS[k].seed);
      GROW_GEO[k][1]->version += 1000; /* (as the people's) */
      GROW[k] = inst(GROWS[k].name, GROW_GEO[k][0], LEAVES, grow_cap(k), k < FIRST_LOW || low_of(k));
      GROW[k]->mesh.base.layers |= GV_DEPTH_FIRST;
    }
    t3_material *rm = t3_mesh_standard_material_new(0xffffff);
    rm->vertex_colors = true, rm->roughness = 1.0f;
    t3_material_set_map(rm, photo("rock", 'c')), t3_material_set_texture(rm, T3_NORMAL_MAP, photo("rock", 'n'));
    t3_geometry *rg = gm_rock();
    V.rock = inst("Rocks", rg, rm, 900, true);
    fx_init(root, V.noise, rg, rm, V.water_mat);
    t3_release(rg), t3_release(rm);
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
    V.puff_add = inst_glow("Sparkles", q, MAX_PUFF + BEADS * 2 * (2 + HEROES), T3_ADDITIVE_BLENDING, V.soft);
    t3_geometry *bl = t3_plane_geometry_new(1, 1, 1, 1);
    t3_geometry_rotate_x(bl, -PI * 0.5f);
    V.blob = inst_glow("Contact", bl, MAX_PEOPLE, T3_NORMAL_BLENDING, V.soft);
    V.blob->mesh.materials[0]->opacity = 0.55f, V.blob->mesh.base.render_order = 2;
    t3_geometry *q2 = t3_plane_geometry_new(1, 1, 1, 1);
    V.puff_dust = inst_glow("Dust", q2, MAX_PUFF, T3_NORMAL_BLENDING, V.soft);
    V.puff_dust->mesh.materials[0]->opacity = 0.5f;
  }
  /* the cursor and the flag */
  {
    cw_node n = holder("Cursor");
    t3_geometry *rg = t3_ring_geometry_new(0.34f, 0.46f, 40, 1);
    t3_geometry_rotate_x(rg, -PI * 0.5f);
    t3_material *rm = t3_mesh_basic_material_new(0xffffff);
    rm->transparent = true, rm->depth_write = false, rm->depth_test = false, rm->opacity = 0.9f;
    V.cursor_ring = mesh_in(n, rg, rm, false);
    V.cursor_ring->base.render_order = 5;
    t3_release(rg), t3_release(rm);
    t3_geometry *bg = t3_cylinder_geometry_new(0.015f, 0.05f, 2.2f, 8, 1, true);
    t3_geometry_translate(bg, 0, 1.1f, 0);
    t3_material *bm = t3_mesh_basic_material_new(0xfff0c0);
    bm->transparent = true, bm->depth_write = false, bm->blending = T3_ADDITIVE_BLENDING, bm->opacity = 0.35f;
    V.cursor_beam = mesh_in(n, bg, bm, false);
    V.cursor_beam->base.render_order = 4;
    t3_release(bg), t3_release(bm);
    t3_geometry *pg = gm_pole(), *cg = gm_cloth();
    t3_material *gm = t3_mesh_basic_material_new(0xffd24d);
    gm->transparent = true, gm->opacity = 0.55f, gm->depth_write = false;
    V.ghost_pole = mesh_in(n, pg, gm, false);
    V.ghost_cloth = mesh_in(n, cg, gm, false);
    t3_release(pg), t3_release(cg), t3_release(gm);
    /* the rival's hand */
    t3_geometry *hg = gm_hand(), *hr = t3_ring_geometry_new(0.46f, 0.60f, 40, 1), *hb = t3_cylinder_geometry_new(0.05f, 0.22f, 1.0f, 10, 1, true);
    t3_geometry_rotate_x(hr, -PI * 0.5f);
    t3_geometry_translate(hb, 0, 0.5f, 0);
    t3_material *hm = t3_mesh_standard_material_new(0xff3a22);
    hm->emissive = rgb(0.75f, 0.06f, 0.03f), hm->roughness = 0.6f, hm->vertex_colors = true;
    V.hand = mesh_in(n, hg, hm, true);
    t3_material *hrm = t3_mesh_basic_material_new(0xff3018);
    hrm->transparent = true, hrm->depth_write = false, hrm->depth_test = false, hrm->opacity = 0.85f;
    V.hand_ring = mesh_in(n, hr, hrm, false), V.hand_ring->base.render_order = 5;
    t3_material *hbm = t3_mesh_basic_material_new(0xff5030);
    hbm->transparent = true, hbm->depth_write = false, hbm->blending = T3_ADDITIVE_BLENDING, hbm->opacity = 0.30f, hbm->side = T3_DOUBLE_SIDE;
    V.hand_beam = mesh_in(n, hb, hbm, false), V.hand_beam->base.render_order = 4;
    t3_release(hg), t3_release(hr), t3_release(hb), t3_release(hm), t3_release(hrm), t3_release(hbm);
  }
  /* the lit ground and the square */
  V.glow_geo = panes(GLOW_Q, 2);
  V.zone_geo = panes(25, ZN);
  {
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    m->vertex_colors = true, m->transparent = true, m->depth_write = false, m->blending = T3_ADDITIVE_BLENDING;
    V.glow = mesh_in(holder("Level"), V.glow_geo, m, false);
    V.zone = mesh_in(holder("Square"), V.zone_geo, m, false);
    V.glow->base.render_order = V.zone->base.render_order = 2, V.glow->base.receive_shadow = V.zone->base.receive_shadow = false;
    V.glow->base.frustum_culled = V.zone->base.frustum_culled = false;
    t3_release(m), t3_release(V.glow_geo), t3_release(V.zone_geo);
  }
}
