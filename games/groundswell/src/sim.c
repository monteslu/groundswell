/* Groundswell's rules (sim.h). */
#include "sim.h"
#include "battle.h"
#include "powers.h"
#include "sim_in.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const GS_TIER_NAME[GS_TIERS + 1] = { "", "camp", "lodge", "homestead", "hall", "citadel" };
const char *const GS_MODE_NAME[GS_MODE_COUNT] = { "Settle", "Gather", "Fight", "Rally" };

/* people a tier holds, and how fast it grows (people a second) */
static const int CAP[GS_TIERS + 1] = { 0, 3, 6, 12, 24, 40 };
static const float RATE[GS_TIERS + 1] = { 0, 0.02f, 0.03f, 0.07f, 0.17f, 0.34f };
#define SPEED GS_SPEED
#define SITE_R 11              /* how far a walker looks for the best place to settle (tiles); further, any place */
#define DECIDE_BUDGET 32       /* the walkers' planning in a tick: a way along a field is 1, a search 4 */
#define FLOW_BUDGET 3000       /* tiles of a distance field a tick */
#define REACH_HOME 10          /* tiles a home's people let their god reach */
#define REACH_WALK 6           /* and a walker */
#define WEARY_T (150 * GS_TPS)  /* ticks a walker goes without a home before it tires */
#define WATER_K 0.21f
#define WATER_DAMP 0.985f

static uint32_t rnd(gs_world *g) {
  uint32_t x = g->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return g->rng = x ? x : 0x9e3779b9u;
}
static float frnd(gs_world *g) { return (float)(rnd(g) >> 8) / 16777216.0f; }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

static void push_ev(gs_world *g, gs_evkind k, int x, int z, int a, int b, int c) {
  if (g->nev >= GS_MAX_EV) return;
  g->ev[g->nev++] = (gs_event){ (uint8_t)k, (int16_t)x, (int16_t)z, a, b, c };
}

int gs_tier_of(int fields) {
  if (fields >= 22) return 5;
  if (fields >= 15) return 4;
  if (fields >= 8) return 3;
  if (fields >= 3) return 2;
  return 1;
}
int gs_capacity(int tier) { return CAP[tier < 0 ? 0 : tier > GS_TIERS ? GS_TIERS : tier]; }
float gs_mana_rate(int people) { return people <= 0 ? 0 : 0.8f + 3.2f * (1.0f - expf(-(float)people / 250.0f)) + 0.001f * (float)people; }
int gs_seconds_left(const gs_world *g) {
  if (!g->rise_s) return 0;
  int t = g->rise_s - (int)(g->tick / GS_TPS);
  return t > 0 ? t : 0;
}
void gs_call(gs_world *g, int f) {
  if (g->phase != GS_PLAYING || g->rise_s) return;
  g->rise_s = (int32_t)(g->tick / GS_TPS) + GS_CALL_T, g->caller = (int8_t)f;
}

/* ── the land ────────────────────────────────────────────────────────── */
float gs_ground(const gs_world *g, int tx, int tz) {
  return 0.25f * (float)(g->h[tz][tx] + g->h[tz][tx + 1] + g->h[tz + 1][tx] + g->h[tz + 1][tx + 1]);
}
bool gs_flat(const gs_world *g, int tx, int tz) {
  int a = g->h[tz][tx];
  return a == g->h[tz][tx + 1] && a == g->h[tz + 1][tx] && a == g->h[tz + 1][tx + 1];
}
bool gs_dry(const gs_world *g, int tx, int tz) { return g->w[tz][tx] < GS_WET; }
static bool inside(int tx, int tz) { return tx >= 1 && tz >= 1 && tx < GS_W - 1 && tz < GS_W - 1; }
/* (at the Groundswell everyone walks the water too: nobody is left out of it) */
static bool SWIM; /* whoever is running for their life swims */
static bool hot(const gs_world *g, int tx, int tz) { return g->lava[tz][tx] > 0.04f && g->heat[tz][tx] > 0.25f; }
static bool walkable(const gs_world *g, int tx, int tz) { return inside(tx, tz) && (g->w[tz][tx] < GS_WET || SWIM || g->phase == GS_CLASH) && (!hot(g, tx, tz) || g->phase == GS_CLASH); }

static void wake(gs_world *g, int cx, int cz);
static void ground_cache(gs_world *g, int x0, int z0, int x1, int z1);
static void mark_land(gs_world *g, int px, int pz) {
  /* the tiles round a point: their chunks */
  for (int dz = -1; dz <= 0; dz++)
    for (int dx = -1; dx <= 0; dx++) {
      int tx = px + dx, tz = pz + dz;
      if (tx < 0 || tz < 0 || tx >= GS_W || tz >= GS_W) continue;
      g->land_dirty[tz / GS_CHUNK][tx / GS_CHUNK] = 1;
      g->water_dirty[tz / GS_CHUNK][tx / GS_CHUNK] = 1;
    }
  ground_cache(g, px - 1, pz - 1, px, pz);
  for (int dz = -1; dz <= 1; dz++)
    for (int dx = -1; dx <= 1; dx++) wake(g, (px + dx * 2) / GS_CHUNK, (pz + dz * 2) / GS_CHUNK);
  g->land_ver++;
  g->claims_dirty = true;
}

/* a shape's cascade: the points round the shaped one that must move with it, in a box round it (it can spread no
 * further than the land is tall) */
#define CR (GS_HMAX - GS_HMIN + 1)
static int8_t TMP[2 * CR + 1][2 * CR + 1];
static int16_t QX[4096], QZ[4096];
static bool rim(int px, int pz) { return px <= 1 || pz <= 1 || px >= GS_P - 2 || pz >= GS_P - 2; }
#define TMPH(x, z) TMP[(z) - pz + CR][(x) - px + CR]

/* the points moved, or 0 when it cannot */
static int cascade(const gs_world *g, int px, int pz, int dir) {
  if (rim(px, pz)) return 0;
  int t = g->h[pz][px] + dir;
  if (t > GS_HMAX || t < GS_HMIN) return 0;
  int z0 = imax(0, pz - CR), z1 = imin(GS_P - 1, pz + CR), x0 = imax(0, px - CR), x1 = imin(GS_P - 1, px + CR);
  for (int z = z0; z <= z1; z++) memcpy(&TMPH(x0, z), &g->h[z][x0], (size_t)(x1 - x0 + 1));
  TMPH(px, pz) = (int8_t)t;
  int qh = 0, qt = 0, moved = 1;
  QX[qt] = (int16_t)px, QZ[qt] = (int16_t)pz, qt++;
  while (qh < qt) {
    int x = QX[qh], z = QZ[qh], hv = TMPH(x, z);
    qh++;
    for (int dz = -1; dz <= 1; dz++)
      for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dz) continue;
        int nx = x + dx, nz = z + dz;
        if (nx < x0 || nz < z0 || nx > x1 || nz > z1) continue;
        int want = TMPH(nx, nz);
        if (dir > 0 && want < hv - 1) want = hv - 1;
        if (dir < 0 && want > hv + 1) want = hv + 1;
        if (want == TMPH(nx, nz)) continue;
        if (rim(nx, nz)) return 0;
        if (TMPH(nx, nz) == g->h[nz][nx]) moved++;
        TMPH(nx, nz) = (int8_t)want;
        if (qt < 4096) QX[qt] = (int16_t)nx, QZ[qt] = (int16_t)nz, qt++;
      }
  }
  return moved;
}

bool gs_reach(const gs_world *g, int faction, int px, int pz) {
  for (int dz = -1; dz <= 0; dz++)
    for (int dx = -1; dx <= 0; dx++) {
      int x = px + dx, z = pz + dz;
      if (x >= 0 && z >= 0 && x < GS_W && z < GS_W && g->reach[faction][z][x] >= 128) return true;
    }
  return false;
}

/* what shaping a point answers (its cascade left in TMP) */
static int FALLS; /* the home of its own that the last shape tried would pull down (index), or -1 */
int gs_shape_falls(void) { return FALLS; }
static int shape_try(const gs_world *g, int faction, int px, int pz, int dir, bool force, float *cost) {
  *cost = 0;
  FALLS = -1;
  if (px < 0 || pz < 0 || px >= GS_P || pz >= GS_P) return GS_NO_MOVE;
  if (!gs_reach(g, faction, px, pz)) return GS_NO_REACH;
  if (!dir) {
    if (px >= GS_W || pz >= GS_W || !(g->wood[pz][px] || g->rock[pz][px] || g->mire[pz][px])) return GS_NO_MOVE;
    *cost = g->mire[pz][px] ? 2 : GS_COST_LEVEL;
    return g->mana[faction] < *cost ? GS_NO_MANA : 1;
  }
  int moved = cascade(g, px, pz, dir);
  if (moved <= 0) return GS_NO_MOVE;
  bool own = false;
  for (int z = imax(0, pz - CR); z <= imin(GS_P - 1, pz + CR); z++)
    for (int x = imax(0, px - CR); x <= imin(GS_P - 1, px + CR); x++) {
      int nh = TMPH(x, z);
      if (nh == g->h[z][x]) continue;
      *cost += (float)abs(nh - g->h[z][x]) * GS_COST_LEVEL * (dir > 0 && nh <= 1 ? 2.0f : 1.0f);
      for (int dz = -1; dz <= 0; dz++)
        for (int dx = -1; dx <= 0; dx++) {
          int tx = x + dx, tz = z + dz;
          if (tx < 0 || tz < 0 || tx >= GS_W || tz >= GS_W) continue;
          int o = g->occ[tz][tx], c = g->claim[tz][tx];
          if (o && g->st[o - 1].alive) {
            if (g->st[o - 1].faction != faction) return GS_NO_THEIRS;
            own = true, FALLS = o - 1;
          }
          if (c && g->st[c - 1].alive && g->st[c - 1].faction != faction) return GS_NO_THEIRS;
        }
    }
  if (own && !force) return GS_NO_OWN;
  if (g->mana[faction] < *cost) return GS_NO_MANA;
  return moved;
}
int gs_shape_test(const gs_world *g, int faction, int px, int pz, int dir, float *cost) {
  float c;
  int r = shape_try(g, faction, px, pz, dir, false, &c);
  if (cost) *cost = c;
  return r;
}
int gs_shape(gs_world *g, int faction, int px, int pz, int dir, bool force) {
  if (g->phase == GS_OVER) return GS_NO_MOVE;
  float cost;
  int moved = shape_try(g, faction, px, pz, dir, force, &cost);
  if (moved <= 0) {
    if (moved == GS_NO_MANA) push_ev(g, GS_EV_NOMANA, px, pz, (int)cost, 0, faction);
    return moved;
  }
  g->mana[faction] -= cost;
  if (!dir) {
    g->wood[pz][px] = g->rock[pz][px] = g->mire[pz][px] = 0;
    g->claims_dirty = true, g->land_ver++;
    g->land_dirty[pz / GS_CHUNK][px / GS_CHUNK] = 1;
    g->shaped_by[faction]++;
    push_ev(g, GS_EV_CLEAR, px, pz, 0, 0, faction);
    return 1;
  }
  for (int z = imax(0, pz - CR); z <= imin(GS_P - 1, pz + CR); z++)
    for (int x = imax(0, px - CR); x <= imin(GS_P - 1, px + CR); x++)
      if (TMPH(x, z) != g->h[z][x]) {
        g->h[z][x] = TMPH(x, z);
        mark_land(g, x, z);
        for (int dz = -1; dz <= 0; dz++)
          for (int dx = -1; dx <= 0; dx++)
            if (x + dx >= 0 && z + dz >= 0 && x + dx < GS_W && z + dz < GS_W) g->wood[z + dz][x + dx] = g->rock[z + dz][x + dx] = g->mire[z + dz][x + dx] = 0;
      }
  g->shaped_points += moved;
  g->shaped_by[faction] += moved;
  push_ev(g, GS_EV_SHAPE, px, pz, dir, moved, faction);
  return moved;
}
bool gs_level_next(const gs_world *g, int faction, int tx, int tz, int r, int h, bool up_only, float nx, float nz, int *px, int *pz, int *dir, int *blocked) {
  /* the points still off the height, nearest first; the first the faction may shape */
  struct { float d; int16_t x, z; } c[256];
  int n = 0, bad = 0;
  for (int z = tz - r; z <= tz + r + 1; z++)
    for (int x = tx - r; x <= tx + r + 1; x++) {
      if (x < 2 || z < 2 || x > GS_P - 3 || z > GS_P - 3 || g->h[z][x] == h || n >= 256 || (up_only && g->h[z][x] > h)) continue;
      float d = ((float)x - nx) * ((float)x - nx) + ((float)z - nz) * ((float)z - nz);
      int at = n++;
      while (at > 0 && c[at - 1].d > d) c[at] = c[at - 1], at--;
      c[at].d = d, c[at].x = (int16_t)x, c[at].z = (int16_t)z;
    }
  bool found = false;
  for (int i = 0; i < n; i++) {
    int dd = g->h[c[i].z][c[i].x] < h ? 1 : -1;
    float cost;
    int a = shape_try(g, faction, c[i].x, c[i].z, dd, false, &cost);
    if (a > 0 || a == GS_NO_MANA) {
      if (!found) *px = c[i].x, *pz = c[i].z, *dir = dd, found = true;
      if (!blocked) break;
    } else bad++;
  }
  if (blocked) *blocked = bad;
  if (!found && !up_only) { /* level: now what grows on it */
    float bd = 1e9f, cost;
    for (int z = tz - r; z <= tz + r; z++)
      for (int x = tx - r; x <= tx + r; x++) {
        if (x < 1 || z < 1 || x >= GS_W - 1 || z >= GS_W - 1 || !(g->wood[z][x] || g->rock[z][x] || g->mire[z][x]) || g->h[z][x] != h || !gs_flat(g, x, z)) continue;
        float d = ((float)x - nx) * ((float)x - nx) + ((float)z - nz) * ((float)z - nz);
        if (d < bd && shape_try(g, faction, x, z, 0, false, &cost) != GS_NO_REACH) bd = d, *px = x, *pz = z, *dir = 0, found = true;
      }
  }
  return found;
}

void gs_set_height(gs_world *g, int px, int pz, int h) {
  if (px < 0 || pz < 0 || px >= GS_P || pz >= GS_P) return;
  g->h[pz][px] = (int8_t)(h < GS_HMIN ? GS_HMIN : h > GS_HMAX ? GS_HMAX : h);
  mark_land(g, px, pz);
}

/* the slope rule over the whole lattice: no point more than a level above any neighbour (diagonals too) */
static void enforce_slopes(gs_world *g) {
  for (int pass = 0; pass < 64; pass++) {
    bool changed = false;
    for (int z = 0; z < GS_P; z++)
      for (int x = 0; x < GS_P; x++) {
        int m = g->h[z][x];
        for (int dz = -1; dz <= 1; dz++)
          for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx, nz = z + dz;
            if (nx < 0 || nz < 0 || nx >= GS_P || nz >= GS_P) continue;
            if (g->h[nz][nx] + 1 < m) m = g->h[nz][nx] + 1;
          }
        if (m != g->h[z][x]) g->h[z][x] = (int8_t)m, changed = true;
      }
    if (!changed) break;
  }
}

/* ── generation ─────────────────────────────────────────────────────── */
static float hashf(uint32_t seed, int x, int z) {
  uint32_t h = seed ^ ((uint32_t)x * 73856093u) ^ ((uint32_t)z * 19349663u);
  h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
  return (float)(h & 0xffff) / 65535.0f;
}
static float vnoise(uint32_t seed, float x, float z) {
  int ix = (int)floorf(x), iz = (int)floorf(z);
  float fx = x - (float)ix, fz = z - (float)iz;
  fx = fx * fx * (3 - 2 * fx), fz = fz * fz * (3 - 2 * fz);
  float a = hashf(seed, ix, iz), b = hashf(seed, ix + 1, iz), c = hashf(seed, ix, iz + 1), d = hashf(seed, ix + 1, iz + 1);
  return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}
static float fbm(uint32_t seed, float x, float z) {
  float s = 0, amp = 0.5f, f = 1;
  for (int o = 0; o < 5; o++) s += amp * vnoise(seed + (uint32_t)o * 1013u, x * f, z * f), amp *= 0.5f, f *= 2.03f;
  return s;
}

/* a small flat pad at height h round tile (tx, tz) */
static void pad(gs_world *g, int tx, int tz, int r, int h) {
  for (int z = tz - r; z <= tz + r + 1; z++)
    for (int x = tx - r; x <= tx + r + 1; x++)
      if (x > 1 && z > 1 && x < GS_P - 2 && z < GS_P - 2) g->h[z][x] = (int8_t)h;
}

static void sites(gs_world *g, int z0, int z1);
static void reach_of(gs_world *g, int f);
static void kill_walker(gs_world *g, int i);
static void claims(gs_world *g);

void gs_new(gs_world *g, uint32_t seed) {
  memset(g, 0, sizeof *g);
  g->seed = seed, g->rng = seed * 2654435761u + 12345u;
  g->fell_s = GS_FELL_S;
  if (!g->rng) g->rng = 1;
  /* islands: the player's people's in the west, the rival's in the east, and smaller ones to grow onto; wherever two
   * come near each other the sea keeps them apart, so the first step across is somebody's choice */
  typedef struct { float x, z, rx, rz; } isle;
  const float M = GS_W * 0.5f;
  /* The world is the same seen from either side (turned half round), so neither people is dealt the better land. */
  isle is[9] = { { M - 48, M, 36, 42 }, { M + 48, M, 36, 42 }, { M, M - 74, 24, 18 }, { M, M + 74, 24, 18 }, { M - 84, M - 80, 20, 20 },
                 { M + 84, M + 80, 20, 20 }, { M - 84, M + 78, 18, 20 }, { M + 84, M - 78, 18, 20 }, { M, M, 6, 6 } };
  for (int i = 0; i < 8; i += 2) {
    float jx = (hashf(seed, i, 11) - 0.5f) * (i < 2 ? 4.0f : 9.0f), jz = (hashf(seed, i, 12) - 0.5f) * (i < 2 ? 16.0f : 9.0f);
    is[i].x += jx, is[i].z += jz, is[i + 1].x -= jx, is[i + 1].z -= jz;
  }
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++) {
      /* (the point and its twin across the world: what is even in the two is the same for both) */
      float ax = (float)x, az = (float)z, bx = (float)(GS_W - x), bz = (float)(GS_W - z);
      bool twin = z * GS_P + x > (GS_W - z) * GS_P + (GS_W - x);
      int cx = twin ? GS_W - x : x, cz = twin ? GS_W - z : z;
#define EVEN(s, k) ((fbm((s), ax * (k), az * (k)) + fbm((s), bx * (k), bz * (k)) - 1.0f) * 0.75f + 0.5f)
      /* how far inside the nearest island's shore (tiles), and the next one's: the coast wanders by the noise */
      float wx = ax + (fbm(seed ^ 0x99u, ax * 0.05f, az * 0.05f) - fbm(seed ^ 0x99u, bx * 0.05f, bz * 0.05f)) * 15.0f;
      float wz = az + (fbm(seed ^ 0xabu, ax * 0.05f, az * 0.05f) - fbm(seed ^ 0xabu, bx * 0.05f, bz * 0.05f)) * 15.0f;
      float k1 = -99, k2 = -99;
      for (int i = 0; i < 9; i++) {
        float dx = (wx - is[i].x) / is[i].rx, dz = (wz - is[i].z) / is[i].rz;
        float k = (1.0f - sqrtf(dx * dx + dz * dz)) * fminf(is[i].rx, is[i].rz);
        if (k > k1) k2 = k1, k1 = k;
        else if (k > k2) k2 = k;
      }
      float in = fminf(k1, (k1 - k2) * 0.5f - 5.5f); /* (the channel between two islands: eleven tiles at least) */
      float n = EVEN(seed, 0.04f), hills = EVEN(seed ^ 0x5151u, 0.085f), rough = EVEN(seed ^ 0x7177u, 0.3f);
      float land = fminf(1, fmaxf(0, in / 12.0f));
      /* steep little hills all over: ground to stand on, and hardly any to build on */
      float hgt = in < 0 ? fmaxf(-3, in * 0.55f + 0.3f) : 0.75f + land * 1.9f + land * fmaxf(0, (n - 0.40f) * 10.0f) + (hills - 0.47f) * 12.0f * (0.3f + 0.7f * land) +
                  (rough - 0.5f) * 1.4f + (hashf(seed ^ 0x3131u, cx, cz) - 0.5f) * 0.3f;
      if (in > 1.5f && hgt < 0.6f) hgt = 0.6f + (hgt < -2.6f ? -1.2f : 0); /* few inland ponds */
      int hi = (int)floorf(hgt + 0.5f);
      g->h[z][x] = (int8_t)(hi < GS_HMIN ? GS_HMIN : hi > 10 ? 10 : hi);
    }
#undef EVEN
  /* where each people starts: a small flat pad on its island, on the side of the sea between them */
  for (int f = 0; f < GS_FACTIONS; f++) {
    g->start_x[f] = (int16_t)(f ? GS_W - 1 - g->start_x[0] : (int)is[0].x + 17), g->start_z[f] = (int16_t)(f ? GS_W - 1 - g->start_z[0] : (int)is[0].z);
    pad(g, g->start_x[f], g->start_z[f], 1, 3);
  }
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++) {
      int e = imin(imin(x, z), imin(GS_P - 1 - x, GS_P - 1 - z));
      if (e < 4 && g->h[z][x] > -2) g->h[z][x] = -2;
    }
  enforce_slopes(g);
  /* the wild: woods and clearings, the same on both sides */
  for (int z = 1; z < GS_W - 1; z++)
    for (int x = 1; x < GS_W - 1; x++) {
      int mx = x, mz = z;
      if (z * GS_W + x > (GS_W - 1 - z) * GS_W + (GS_W - 1 - x)) mx = GS_W - 1 - x, mz = GS_W - 1 - z;
      float thick = vnoise(seed ^ 0xb00bu, (float)mx * 0.10f, (float)mz * 0.10f) > 0.47f ? 0.75f : 0.5f;
      g->wood[z][x] = hashf(seed ^ 0x700du, mx, mz) < thick;
    }
  for (int f = 0; f < GS_FACTIONS; f++)
    for (int z = g->start_z[f] - 2; z <= g->start_z[f] + 2; z++)
      for (int x = g->start_x[f] - 2; x <= g->start_x[f] + 2; x++) g->wood[z][x] = 0;
  /* the sea (still: its chunks sleep until the land under them changes) */
  ground_cache(g, 0, 0, GS_W - 1, GS_W - 1);
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) {
      float gr = gs_ground(g, x, z);
      g->w[z][x] = gr < GS_SEA ? GS_SEA - gr : 0;
      g->wet_was[z][x] = g->w[z][x] >= GS_WET;
    }
  for (int i = 0; i < GS_FACTIONS; i++) g->mana[i] = 120, g->leader[i] = -1, g->mode[i] = GS_MODE_SETTLE, g->foe_steps[i] = GS_FAR;
  memset(g->land_dirty, 1, sizeof g->land_dirty);
  memset(g->water_dirty, 1, sizeof g->water_dirty);
  memset(g->flow, 0xff, sizeof g->flow);
  g->claims_dirty = true;
  g->allow[0] = g->allow[1] = 0xff, g->tools = GS_TOOL_ALL;
  g->winner = -1, g->sea = g->sea_was = GS_SEA, g->rise_s = 0, g->caller = -1;
  /* the first settlements and walkers */
  for (int f = 0; f < GS_FACTIONS; f++) {
    int x = g->start_x[f], z = g->start_z[f];
    gs_found(g, f, x, z, 2);
    for (int i = 0; i < 4; i++) gs_spawn_walker(g, f, (float)x - 0.5f + (float)(i % 2) * 2.0f, (float)z - 0.5f + (float)(i / 2) * 2.0f, 1);
  }
  sites(g, 0, GS_W);
  for (int f = 0; f < GS_FACTIONS; f++) reach_of(g, f);
}

/* ── settlements ─────────────────────────────────────────────────────── */
static bool field_ok(const gs_world *g, int x, int z, int h) {
  return x >= 1 && z >= 1 && x < GS_W - 1 && z < GS_W - 1 && !g->occ[z][x] && !g->wood[z][x] && !g->rock[z][x] && !g->mire[z][x] && g->lava[z][x] < 0.02f && gs_flat(g, x, z) && g->h[z][x] == h && gs_dry(g, x, z);
}
int gs_site(const gs_world *g, int tx, int tz, int *fields) {
  if (fields) *fields = 0;
  if (tx < 3 || tz < 3 || tx >= GS_W - 3 || tz >= GS_W - 3) return 0;
  if (!gs_flat(g, tx, tz) || g->h[tz][tx] < 1 || !gs_dry(g, tx, tz) || g->claim[tz][tx] || g->wood[tz][tx] || g->rock[tz][tx] || g->mire[tz][tx] || g->lava[tz][tx] >= 0.02f) return 0;
  for (int z = imax(0, tz - GS_ROOM + 1); z <= imin(GS_W - 1, tz + GS_ROOM - 1); z++)
    for (int x = imax(0, tx - GS_ROOM + 1); x <= imin(GS_W - 1, tx + GS_ROOM - 1); x++)
      if (g->occ[z][x]) return 0;
  int h = g->h[tz][tx], n = 0;
  for (int dz = -2; dz <= 2; dz++)
    for (int dx = -2; dx <= 2; dx++)
      if ((dx || dz) && field_ok(g, tx + dx, tz + dz, h) && !g->claim[tz + dz][tx + dx]) n++;
  if (fields) *fields = n;
  return n < GS_MIN_FIELDS ? 0 : gs_tier_of(n);
}
/* the sites map's rows z0..z1 (a few rows a tick) */
static void sites(gs_world *g, int z0, int z1) {
  for (int z = z0; z < z1; z++)
    for (int x = 0; x < GS_W; x++) {
      int n;
      g->site[z][x] = (int8_t)(gs_site(g, x, z, &n) ? n : -1);
    }
}
/* steps along a field from a home's door (the tiles round it: the home's own is nobody's way) */
static int door(const gs_world *g, const gs_settle *s, int k) {
  int lo = GS_FAR;
  for (int dz = -1; dz <= 1; dz++)
    for (int dx = -1; dx <= 1; dx++) lo = imin(lo, g->flow[s->faction][k][s->tz + dz][s->tx + dx]);
  return lo;
}
bool gs_wants_room(const gs_world *g, int i) {
  const gs_settle *s = &g->st[i];
  return s->alive && s->pop >= CAP[s->tier] && g->phase < GS_CLASH && (g->mode[s->faction] == GS_MODE_SETTLE || g->mode[s->faction] == GS_MODE_GATHER) &&
         door(g, s, GS_FLOW_SITE) == GS_FAR;
}

int gs_found(gs_world *g, int faction, int tx, int tz, int pop) {
  int i = 0;
  while (i < g->nst && g->st[i].alive) i++;
  if (i >= GS_MAX_SETTLE) return -1;
  if (i == g->nst) g->nst++;
  gs_settle *s = &g->st[i];
  memset(s, 0, sizeof *s);
  s->tx = (int16_t)tx, s->tz = (int16_t)tz, s->faction = (uint8_t)faction, s->alive = 1, s->tier = 1;
  s->h = (uint8_t)g->h[tz][tx];
  s->pop = (int16_t)pop, s->born = (int32_t)g->tick, s->tier_t = (int32_t)g->tick;
  g->occ[tz][tx] = (int16_t)(i + 1);
  g->claims_dirty = true;
  g->settle_ver++;
  g->settled_total++;
  g->land_dirty[tz / GS_CHUNK][tx / GS_CHUNK] = 1;
  sites(g, imax(0, tz - GS_ROOM), imin(GS_W, tz + GS_ROOM + 1)); /* nobody else walks to the ground it took */
  push_ev(g, GS_EV_SETTLE, tx, tz, i, faction, 0);
  return i;
}

/* the showcase (a test's scene): a town of middling size on terraced land by the shore, at (cx, cz) of a new world */
void gs_enforce_slopes(gs_world *g) {
  enforce_slopes(g);
  ground_cache(g, 0, 0, GS_W - 1, GS_W - 1);
  memset(g->land_dirty, 1, sizeof g->land_dirty), memset(g->water_dirty, 1, sizeof g->water_dirty);
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) {
      float gr = g->gr[z][x];
      g->w[z][x] = gr < GS_SEA ? GS_SEA - gr : 0;
    }
  g->claims_dirty = true;
}
void gs_showcase(gs_world *g, int cx, int cz, bool few) {
  for (int z = cz - 30; z <= cz + 30; z++)
    for (int x = cx - 30; x <= cx + 30; x++) {
      if (x < 3 || z < 3 || x > GS_P - 4 || z > GS_P - 4) continue;
      /* across the screen to the right, and up it (the first view's own directions) */
      float u = ((float)(x - cx) - (float)(z - cz)) * 0.7071f, v = -((float)(x - cx) + (float)(z - cz)) * 0.7071f;
      float n = fbm(99u, (float)x * 0.075f, (float)z * 0.075f) - 0.5f, sh = u + 6.0f + v * 0.18f + n * 6.0f;
      float hgt = sh < 0 ? fmaxf(-3, sh * 0.7f + 0.4f) : 1.1f + sh * 0.13f + fmaxf(0, v) * 0.10f + n * 2.6f;
      int hi = (int)floorf(hgt + 0.5f);
      g->h[z][x] = (int8_t)(hi < GS_HMIN ? GS_HMIN : hi > 9 ? 9 : hi);
    }
  static const struct { int8_t x, z, x0, x1, z0, z1, pop; } H[] = {
    { 0, 0, 2, 2, 2, 2, 34 }, { 1, -7, 2, 2, 2, 1, 20 }, { -8, 1, 2, 1, 2, 2, 18 }, { 8, -3, 2, 1, 1, 1, 10 }, { -6, -6, 1, 2, 1, 1, 9 }, { 5, 6, 1, 2, 1, 1, 11 },
    { -2, 7, 1, 1, 1, 1, 5 }, { 8, -10, 1, 1, 0, 1, 5 }, { -13, -4, 1, 1, 1, 0, 4 }, { -8, 8, 1, 1, 0, 1, 3 }, { 10, 4, 1, 0, 0, 1, 2 }, { -3, -13, 1, 0, 1, 0, 2 } };
  enforce_slopes(g);
  for (int i = 0; i < (int)(sizeof H / sizeof H[0]); i++) {
    int x = cx + H[i].x, z = cz + H[i].z, lo = 9;
    if (g->h[z][x] < 1 || g->h[z + 1][x + 1] < 1) continue; /* (the sea's) */
    for (int b = z - H[i].z0; b <= z + H[i].z1 + 1; b++)
      for (int a = x - H[i].x0; a <= x + H[i].x1 + 1; a++) lo = imin(lo, g->h[b][a] < 1 ? 1 : g->h[b][a]);
    for (int b = z - H[i].z0; b <= z + H[i].z1 + 1; b++)
      for (int a = x - H[i].x0; a <= x + H[i].x1 + 1; a++) g->h[b][a] = (int8_t)lo;
    enforce_slopes(g);
  }
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].faction == 0) g->st[i].alive = 0, g->occ[g->st[i].tz][g->st[i].tx] = 0;
  for (int i = 0; i < g->nwk; i++)
    if (g->wk[i].alive && g->wk[i].faction == 0) kill_walker(g, i);
  gs_enforce_slopes(g);
  for (int i = 0; i < (int)(sizeof H / sizeof H[0]); i++) {
    if (few && i != 0 && i != 3 && i != 6) continue;
    if (!gs_flat(g, cx + H[i].x, cz + H[i].z) || g->h[cz + H[i].z][cx + H[i].x] < 1) continue;
    for (int b = -2; b <= 2; b++)
      for (int a = -2; a <= 2; a++) g->wood[cz + H[i].z + b][cx + H[i].x + a] = 0;
    gs_found(g, 0, cx + H[i].x, cz + H[i].z, H[i].pop);
  }
  claims(g);
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive) g->st[i].tier = (uint8_t)gs_tier_of(g->st[i].fields), g->st[i].pop = (int16_t)imin(g->st[i].pop, CAP[g->st[i].tier]);
  static const int8_t W[][3] = { { 4, 2, 1 }, { -4, 3, 3 }, { 3, -3, 1 }, { -3, -4, 2 }, { 6, 1, 1 }, { -5, 5, 1 }, { 2, 10, 5 } };
  for (int i = 0; i < (int)(sizeof W / sizeof W[0]); i++)
    if (gs_dry(g, cx + W[i][0], cz + W[i][1])) gs_spawn_walker(g, 0, (float)(cx + W[i][0]) + 0.5f, (float)(cz + W[i][1]) + 0.5f, W[i][2]);
  g->mana[0] = 420;
  reach_of(g, 0);
}

static void ruin(gs_world *g, int i, int why, float share) {
  gs_settle *s = &g->st[i];
  if (!s->alive) return;
  s->alive = 0, s->fell = g->tick ? (int32_t)g->tick : 1;
  g->occ[s->tz][s->tx] = 0;
  g->claims_dirty = true;
  g->settle_ver++;
  g->land_dirty[s->tz / GS_CHUNK][s->tx / GS_CHUNK] = 1;
  push_ev(g, GS_EV_RUIN, s->tx, s->tz, i, why, s->faction);
  /* the people come out: those that can */
  int out = (int)((float)s->pop * share + 0.5f);
  if (out > 0) gs_spawn_walker(g, s->faction, (float)s->tx + 0.5f, (float)s->tz + 0.5f, out);
}

static void claim_dirty(gs_world *g, const gs_settle *s) {
  for (int dz = -2; dz <= 2; dz += 4)
    for (int dx = -2; dx <= 2; dx += 4) {
      int x = s->tx + dx, z = s->tz + dz;
      if (x >= 0 && z >= 0 && x < GS_W && z < GS_W) g->land_dirty[z / GS_CHUNK][x / GS_CHUNK] = 1;
    }
}
static void claims(gs_world *g) {
  static int16_t was[GS_MAX_SETTLE];
  for (int i = 0; i < g->nst; i++) was[i] = g->st[i].fields, g->st[i].fields = 0;
  memset(g->claim, 0, sizeof g->claim);
  /* ring by ring, oldest first: the near ring of every settlement before anyone's far ring */
  for (int r = 1; r <= 2; r++)
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive) continue;
      for (int dz = -r; dz <= r; dz++)
        for (int dx = -r; dx <= r; dx++) {
          if (imax(abs(dx), abs(dz)) != r) continue;
          int x = s->tx + dx, z = s->tz + dz;
          if (field_ok(g, x, z, s->h) && !g->claim[z][x]) g->claim[z][x] = (int16_t)(i + 1), s->fields++;
        }
    }
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].fields != was[i]) claim_dirty(g, &g->st[i]);
  g->claims_dirty = false;
}

/* ── the reach ───────────────────────────────────────────────────────── */
#define KR 20 /* a kernel's half width, at most */
static uint8_t KERN[2][2 * KR + 1][2 * KR + 1];
static void stamp(gs_world *g, int f, int k, int r, int x, int z) {
  int x0 = imax(0, x - r), x1 = imin(GS_W - 1, x + r), z0 = imax(0, z - r), z1 = imin(GS_W - 1, z + r);
  for (int b = z0; b <= z1; b++) {
    uint8_t *d = g->reach[f][b];
    const uint8_t *s = KERN[k][b - z + KR] + (KR - x);
    for (int a = x0; a <= x1; a++)
      if (s[a] > d[a]) d[a] = s[a];
  }
}
static void reach_of(gs_world *g, int f) {
  static const float R[2] = { REACH_HOME, REACH_WALK };
  if (!KERN[0][KR][KR])
    for (int k = 0; k < 2; k++)
      for (int z = -KR; z <= KR; z++)
        for (int x = -KR; x <= KR; x++) {
          float v = 128 + (R[k] + 0.5f - sqrtf((float)(x * x + z * z))) * 24.0f;
          KERN[k][z + KR][x + KR] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
  memset(g->reach[f], 0, sizeof g->reach[f]);
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].faction == f) stamp(g, f, 0, REACH_HOME + 5, g->st[i].tx, g->st[i].tz);
  /* and where a home of theirs fell, for a while: its ground can be made level again though nobody stands by it */
  for (int i = 0; i < g->nst; i++)
    if (!g->st[i].alive && g->st[i].fell && g->st[i].faction == f && (int32_t)g->tick - g->st[i].fell < g->fell_s * GS_TPS) stamp(g, f, 0, REACH_HOME + 5, g->st[i].tx, g->st[i].tz);
  /* walkers on the same tile pair reach the same */
  static uint8_t seen[GS_W / 2][GS_W / 2];
  memset(seen, 0, sizeof seen);
  for (int i = 0; i < g->nwk; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive || w->faction != f) continue;
    int x = imin(GS_W - 1, imax(0, (int)w->x)), z = imin(GS_W - 1, imax(0, (int)w->z));
    if (seen[z / 2][x / 2]) continue;
    seen[z / 2][x / 2] = 1;
    stamp(g, f, 1, REACH_WALK + 5, x, z);
  }
}

/* ── walkers ─────────────────────────────────────────────────────────── */
int gs_spawn_walker(gs_world *g, int faction, float x, float z, int str) {
  if (g->alive_walkers >= GS_MAX_WALKERS) return -1;
  int i = g->free_hint < g->nwk ? g->free_hint : 0;
  while (i < g->nwk && g->wk[i].alive) i++;
  if (i >= g->nwk) i = g->nwk;
  while (i < g->nwk && g->wk[i].alive) i++;
  if (i >= GS_MAX_WALKERS) return -1;
  if (i == g->nwk) g->nwk++;
  gs_walker *w = &g->wk[i];
  memset(w, 0, sizeof *w);
  w->x = w->px = x, w->z = w->pz = z, w->faction = (uint8_t)faction, w->alive = 1, w->str = (int16_t)(str < 1 ? 1 : str);
  w->state = GS_W_IDLE, w->foe = -1, w->out = 0, w->born = (int32_t)g->tick, w->id = ++g->next_id;
  w->face = frnd(g) * 6.2831853f;
  w->timer = (int)(rnd(g) % 20);
  g->alive_walkers++, g->free_hint = i + 1;
  return i;
}
static void kill_walker(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  w->alive = 0;
  g->alive_walkers--;
  if (i < g->free_hint) g->free_hint = i;
  if (g->leader[w->faction] == i) g->leader[w->faction] = -1;
}

/* ── finding a way ───────────────────────────────────────────────────── */
/* breadth-first search over walkable tiles round a start, in a box of radius r; score(tile) picks the goal (the
 * highest score wins, ties to the nearest); the path to it goes into the walker */
static uint32_t BFS_GEN, BFS_MARK[GS_W * GS_W];
static uint16_t BFS_PREV[GS_W * GS_W], BFS_D[GS_W * GS_W], BFS_Q[GS_W * GS_W];
static const int DX8[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DZ8[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

typedef float (*score_fn)(const gs_world *g, int x, int z, int d, const void *u);

static bool step_ok(const gs_world *g, int x, int z, int k) {
  int nx = x + DX8[k], nz = z + DZ8[k];
  if (!walkable(g, nx, nz) || g->occ[nz][nx]) return false; /* (nobody walks through a home) */
  if (k >= 4 && (!walkable(g, x + DX8[k], z) || !walkable(g, x, z + DZ8[k]))) return false; /* no corner cutting */
  return true;
}

static int bfs(const gs_world *g, int sx, int sz, int r, score_fn score, const void *u, float *best_score) {
  if (++BFS_GEN == 0) memset(BFS_MARK, 0, sizeof BFS_MARK), BFS_GEN = 1;
  int qh = 0, qt = 0, s0 = sz * GS_W + sx, best = -1;
  float bs = -1e30f;
  BFS_MARK[s0] = BFS_GEN, BFS_D[s0] = 0, BFS_PREV[s0] = (uint16_t)s0, BFS_Q[qt++] = (uint16_t)s0;
  while (qh < qt) {
    int c = BFS_Q[qh++], x = c % GS_W, z = c / GS_W, d = BFS_D[c];
    float sc = score(g, x, z, d, u);
    if (sc > bs) bs = sc, best = c;
    if (d >= r * 2) continue;
    for (int k = 0; k < 8; k++) {
      int nx = x + DX8[k], nz = z + DZ8[k];
      if (abs(nx - sx) > r || abs(nz - sz) > r) continue;
      int n = nz * GS_W + nx;
      if (BFS_MARK[n] == BFS_GEN || !step_ok(g, x, z, k)) continue;
      BFS_MARK[n] = BFS_GEN, BFS_D[n] = (uint16_t)(d + 1), BFS_PREV[n] = (uint16_t)c, BFS_Q[qt++] = (uint16_t)n;
    }
  }
  if (best_score) *best_score = bs;
  return best;
}
/* the path from the search's start to tile c into the walker (the start left out) */
static void take_path(gs_walker *w, int c) {
  uint16_t tmp[GS_W * 2];
  int n = 0;
  while (BFS_PREV[c] != c && n < (int)(sizeof tmp / sizeof tmp[0])) tmp[n++] = (uint16_t)c, c = BFS_PREV[c];
  if (n > GS_PATH) n = GS_PATH; /* (a search's paths are short; keep the first steps) */
  w->path_n = (uint8_t)n, w->path_i = 0;
  for (int i = 0; i < n; i++) w->path[i] = tmp[n - 1 - i];
}

/* a way to a tile (or as near it as there is), in a box of radius r */
static bool way_to(gs_world *g, gs_walker *w, int tx, int tz, int r) {
  int sx = (int)w->x, sz = (int)w->z;
  if (++BFS_GEN == 0) memset(BFS_MARK, 0, sizeof BFS_MARK), BFS_GEN = 1;
  int qh = 0, qt = 0, s0 = sz * GS_W + sx, best = s0, bd = 1 << 30;
  BFS_MARK[s0] = BFS_GEN, BFS_PREV[s0] = (uint16_t)s0, BFS_Q[qt++] = (uint16_t)s0;
  while (qh < qt) {
    int c = BFS_Q[qh++], x = c % GS_W, z = c / GS_W, d = (x - tx) * (x - tx) + (z - tz) * (z - tz);
    if (d < bd) bd = d, best = c;
    if (!d) break;
    for (int k = 0; k < 8; k++) {
      int nx = x + DX8[k], nz = z + DZ8[k];
      if (abs(nx - sx) > r || abs(nz - sz) > r) continue;
      int n = nz * GS_W + nx;
      if (BFS_MARK[n] == BFS_GEN || !step_ok(g, x, z, k)) continue;
      BFS_MARK[n] = BFS_GEN, BFS_PREV[n] = (uint16_t)c, BFS_Q[qt++] = (uint16_t)n;
    }
  }
  if (best == s0) return false;
  take_path(w, best);
  w->tx = (int16_t)(best % GS_W), w->tz = (int16_t)(best / GS_W);
  return true;
}

static float score_site(const gs_world *g, int x, int z, int d, const void *u) {
  (void)u;
  int n = g->site[z][x];
  if (n < 0) return -1e9f;
  return (float)n * 2.0f + (float)gs_tier_of(n) * 3.0f - (float)d * 1.2f; /* the most room first, then the nearest */
}
static float score_wander(const gs_world *g, int x, int z, int d, const void *u) {
  const gs_walker *w = u;
  /* somewhere a fair way off, high and dry, a little random */
  if (d < 5) return -1e9f;
  float h = gs_ground(g, x, z);
  return (float)d * 0.4f + h * 0.5f + hashf(w->id * 7919u + (uint32_t)(w->timer), x, z) * 4.0f;
}

static int path_next(const gs_walker *w) { return w->path_i < w->path_n ? w->path[w->path_i] : -1; }

/* the walker's spatial buckets (4 x 4 tiles), rebuilt every tick */
#define BK 4
#define NB (GS_W / BK)
static int16_t BHEAD[NB][NB], BNEXT[GS_MAX_WALKERS];
static void buckets(gs_world *g) {
  memset(BHEAD, 0xff, sizeof BHEAD);
  for (int i = 0; i < g->nwk; i++) {
    gs_walker *w = &g->wk[i];
    if (!w->alive) continue;
    int bx = imin(NB - 1, imax(0, (int)w->x / BK)), bz = imin(NB - 1, imax(0, (int)w->z / BK));
    BNEXT[i] = BHEAD[bz][bx], BHEAD[bz][bx] = (int16_t)i;
  }
}
/* the nearest walker within r tiles for which want() holds */
static int nearest_walker(const gs_world *g, int self, float r, bool (*want)(const gs_walker *a, const gs_walker *b)) {
  const gs_walker *a = &g->wk[self];
  int b0x = imax(0, (int)((a->x - r) / BK)), b1x = imin(NB - 1, (int)((a->x + r) / BK));
  int b0z = imax(0, (int)((a->z - r) / BK)), b1z = imin(NB - 1, (int)((a->z + r) / BK));
  int best = -1;
  float bd = r * r;
  for (int bz = b0z; bz <= b1z; bz++)
    for (int bx = b0x; bx <= b1x; bx++)
      for (int j = BHEAD[bz][bx]; j >= 0; j = BNEXT[j]) {
        if (j == self) continue;
        const gs_walker *b = &g->wk[j];
        if (!b->alive || !want(a, b)) continue;
        float dx = b->x - a->x, dz = b->z - a->z, d = dx * dx + dz * dz;
        if (d < bd) bd = d, best = j;
      }
  return best;
}
static bool is_enemy(const gs_walker *a, const gs_walker *b) { return a->faction != b->faction && b->state != GS_W_BATTLE; }
static bool is_friend(const gs_walker *a, const gs_walker *b) {
  return a->faction == b->faction && !b->hero && b->state != GS_W_BATTLE && b->state != GS_W_LEAD && b->state != GS_W_SIEGE;
}
static int nearest_enemy_settle(const gs_world *g, const gs_walker *a, float r) {
  int best = -1;
  float bd = r * r;
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive || s->faction == a->faction || (g->phase == GS_CLASH && s->pop <= 0)) continue;
    float dx = (float)s->tx + 0.5f - a->x, dz = (float)s->tz + 0.5f - a->z, d = dx * dx + dz * dz;
    if (d < bd) bd = d, best = i;
  }
  return best;
}


/* the distance fields, one at a time in turn, a budget of tiles a tick: steps over walkable land to each people's
 * flag (the hill, at the Groundswell), to the nearest of its enemies, and to the nearest room for a home */
static void flow_tick(gs_world *g) {
  int budget = FLOW_BUDGET;
  while (budget > 0) {
    if (!g->fb.on) {
      int n = g->fb_next;
      g->fb_next = (n + 1) % (GS_FACTIONS * GS_FLOWS);
      int f = n / GS_FLOWS, k = n % GS_FLOWS;
      budget -= 300; /* (its clearing and its seeds) */
      if (k == GS_FLOW_FLAG && !g->flag_set[f] && g->phase != GS_CLASH) continue;
      if (k == GS_FLOW_SITE && g->phase >= GS_CLASH) continue;
      g->fb.on = true, g->fb.f = f, g->fb.k = k, g->fb.qh = g->fb.qt = 0, g->fb.wet = g->phase != GS_CLASH;
      memset(g->fb.d, 0xff, sizeof g->fb.d);
#define SEED(x, z) do { int x_ = (x), z_ = (z); if (inside(x_, z_) && g->fb.d[z_][x_] == GS_FAR) g->fb.d[z_][x_] = 0, g->fb.q[g->fb.qt++] = (uint16_t)(z_ * GS_W + x_); } while (0)
      if (k == GS_FLOW_FLAG) {
        if (g->phase == GS_CLASH) SEED((int)g->host[f].x, (int)g->host[f].z); /* (the host) */
        else SEED(g->flag_x[f], g->flag_z[f]);
      } else if (k == GS_FLOW_FOE) {
        for (int i = 0; i < g->nst; i++)
          if (g->st[i].alive && g->st[i].faction != f && (g->phase != GS_CLASH || g->st[i].pop > 0)) SEED(g->st[i].tx, g->st[i].tz);
        for (int i = 0; i < g->nwk; i++)
          if (g->wk[i].alive && g->wk[i].faction != f) SEED((int)g->wk[i].x, (int)g->wk[i].z);
      } else {
        g->rooms = 0;
        for (int z = 1; z < GS_W - 1; z++)
          for (int x = 1; x < GS_W - 1; x++)
            if (g->site[z][x] >= GS_MIN_FIELDS) { SEED(x, z); g->rooms++; }
      }
    }
    while (g->fb.qh < g->fb.qt && budget > 0) {
      int c = g->fb.q[g->fb.qh++], x = c % GS_W, z = c / GS_W, d = g->fb.d[z][x];
      budget--;
      for (int k = 0; k < 8; k++) {
        int nx = x + DX8[k], nz = z + DZ8[k];
        if (g->fb.d[nz][nx] != GS_FAR || !step_ok(g, x, z, k)) continue;
        bool deep = g->phase == GS_CLASH && g->w[nz][nx] >= GS_WET;
        if (deep && !g->fb.wet) continue;
        g->fb.d[nz][nx] = (uint16_t)(d + (deep ? 8 : 1)), g->fb.q[g->fb.qt++] = (uint16_t)(nz * GS_W + nx);
      }
    }
    if (g->fb.qh >= g->fb.qt && !g->fb.wet) { /* (the last battle: wherever there is a dry way they take it; then those with none, through the water) */
      g->fb.wet = true, budget -= 1500;
      g->fb.qh = 0;
      continue;
    }
    if (g->fb.qh >= g->fb.qt) {
      int f = g->fb.f, k = g->fb.k;
      memcpy(g->flow[f][k], g->fb.d, sizeof g->fb.d);
      g->fb.on = false;
      if (k == GS_FLOW_FOE) {
        int lo = GS_FAR;
        for (int i = 0; i < g->nst; i++)
          if (g->st[i].alive && g->st[i].faction == f) lo = imin(lo, door(g, &g->st[i], k));
        g->foe_steps[f] = lo;
      }
    }
  }
}
/* the way down a field from the walker's tile, up to most steps; false when there is none */
static bool flow_path(gs_world *g, gs_walker *w, int k, int most) {
  int x = (int)w->x, z = (int)w->z;
  uint16_t (*fl)[GS_W] = g->flow[w->faction][k];
  if (!inside(x, z)) return false;
  int n = 0;
  if (fl[z][x] == 0) return false;
  while (fl[z][x] > 0 && n < most) {
    int best = -1, bd = fl[z][x];
    for (int j = 0; j < 8; j++) {
      int nx = x + DX8[j], nz = z + DZ8[j];
      if (!inside(nx, nz) || fl[nz][nx] >= bd || !step_ok(g, x, z, j)) continue;
      bd = fl[nz][nx], best = j;
    }
    if (best < 0) break;
    x += DX8[best], z += DZ8[best];
    w->path[n++] = (uint16_t)(z * GS_W + x);
  }
  if (!n) return false;
  w->path_n = (uint8_t)n, w->path_i = 0;
  w->tx = (int16_t)x, w->tz = (int16_t)z;
  return true;
}

static void merge_into(gs_world *g, int into, int from) {
  g->wk[into].str = (int16_t)imin(30000, g->wk[into].str + g->wk[from].str);
  g->wk[into].out = imin(g->wk[into].out, g->wk[from].out);
  kill_walker(g, from);
}

static bool settle_here(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  int tx = (int)w->x, tz = (int)w->z;
  int tier = gs_site(g, tx, tz, NULL);
  if (!tier) return false;
  int s = gs_found(g, w->faction, tx, tz, 0);
  if (s < 0) return false;
  int put = imin(w->str, gs_capacity(tier));
  g->st[s].pop = (int16_t)put;
  w->str = (int16_t)(w->str - put);
  if (w->str <= 0) kill_walker(g, i);
  else w->state = GS_W_IDLE, w->timer = 30, w->out = 0;
  return true;
}

/* (each answers what it cost of the planning budget) */
static float score_flee(const gs_world *g, int x, int z, int d, const void *u) {
  const gs_act *a = u;
  if (a->power == GS_P_TIDE) return g->gr[z][x] > GS_TIDE_H + 0.1f ? 100.0f - (float)d : g->gr[z][x] * 8.0f - (float)d * 0.5f;
  float dx = (float)x + 0.5f - (float)a->x, dz = (float)z + 0.5f - (float)a->z, far = sqrtf(dx * dx + dz * dz), most = GS_POWER_R[a->power] + 4;
  return fminf(far, most) * 3.0f - (float)d * 0.4f + g->gr[z][x] * (a->power == GS_P_MOUNT ? 1.0f : 0);
}
/* out of the way of what is coming, or stay put once clear of it */
static int plan_flee(gs_world *g, int i, const gs_act *a) {
  gs_walker *w = &g->wk[i];
  SWIM = true;
  int c = bfs(g, (int)w->x, (int)w->z, a->power == GS_P_TIDE ? 13 : 11, score_flee, a, NULL);
  SWIM = false;
  w->path_n = 0;
  if (c >= 0 && c != (int)w->z * GS_W + (int)w->x) take_path(w, c);
  w->tx = (int16_t)(c % GS_W), w->tz = (int16_t)(c / GS_W);
  if (w->path_n) w->state = GS_W_FLEE;
  else w->state = GS_W_IDLE, w->timer = 30 + (int)(rnd(g) % 30);
  return 5;
}
static int plan_settle(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  float sc;
  int c = bfs(g, (int)w->x, (int)w->z, SITE_R, score_site, w, &sc);
  if (c >= 0 && sc > -1e8f) {
    take_path(w, c);
    w->tx = (int16_t)(c % GS_W), w->tz = (int16_t)(c / GS_W), w->state = GS_W_SETTLE;
    return 4;
  }
  if (flow_path(g, w, GS_FLOW_SITE, 16)) { w->state = GS_W_WANDER; return 5; }
  c = bfs(g, (int)w->x, (int)w->z, 8, score_wander, w, &sc);
  if (c >= 0 && sc > -1e8f) {
    take_path(w, c);
    w->tx = (int16_t)(c % GS_W), w->tz = (int16_t)(c / GS_W), w->state = GS_W_WANDER;
    return 6;
  }
  w->state = GS_W_IDLE, w->timer = 60 + (int)(rnd(g) % 60), w->path_n = 0;
  return 6;
}
/* toward the nearest enemy: one in sight, else along the field */
static int plan_hunt(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  int j = nearest_walker(g, i, 7, is_enemy), s = nearest_enemy_settle(g, w, 6), cost = 1;
  if (j >= 0 && s >= 0) {
    float dj = (g->wk[j].x - w->x) * (g->wk[j].x - w->x) + (g->wk[j].z - w->z) * (g->wk[j].z - w->z);
    float ds = ((float)g->st[s].tx + 0.5f - w->x) * ((float)g->st[s].tx + 0.5f - w->x) + ((float)g->st[s].tz + 0.5f - w->z) * ((float)g->st[s].tz + 0.5f - w->z);
    if (ds < dj) j = -1;
  }
  if (j < 0 && s >= 0 && fabsf((float)g->st[s].tx + 0.5f - w->x) < 1.1f && fabsf((float)g->st[s].tz + 0.5f - w->z) < 1.1f) { /* at its door */
    w->state = GS_W_HUNT, w->foe = (int16_t)s;
    return 1;
  }
  if (j >= 0 || s >= 0) {
    cost = 3;
    if (way_to(g, w, j >= 0 ? (int)g->wk[j].x : g->st[s].tx, j >= 0 ? (int)g->wk[j].z : g->st[s].tz, 9)) {
      w->state = GS_W_HUNT, w->foe = (int16_t)(j >= 0 ? -1 : s);
      return cost;
    }
  }
  if (flow_path(g, w, GS_FLOW_FOE, 10)) { w->state = GS_W_HUNT, w->foe = -1; return cost; }
  return -cost;
}

static int decide(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  gs_mode mode = g->mode[w->faction];
  w->path_n = w->path_i = 0;
  if (w->leader && mode != GS_MODE_FLAG) w->leader = 0, g->leader[w->faction] = -1;
  int x = (int)w->x, z = (int)w->z, f = w->faction, r;
  if (w->hero && g->settles[1 - f] <= GS_MERCY) w->hero = 0; /* (there is nothing left to burn that it would) */
  const gs_act *threat = w->hero ? NULL : gs_threat(g, w->x, w->z);
  if (threat) return plan_flee(g, i, threat);
  if (w->hero) {
    if ((r = plan_hunt(g, i)) > 0) return r;
    w->state = GS_W_IDLE, w->timer = 40;
    return 2;
  }
  switch (mode) {
  case GS_MODE_FLAG:
    if (g->flag_set[f]) {
      if (x == g->flag_x[f] && z == g->flag_z[f]) {
        int L = g->leader[f];
        if (L < 0 || !g->wk[L].alive) {
          g->leader[f] = i, w->leader = 1, w->state = GS_W_LEAD;
          push_ev(g, GS_EV_LEADER, x, z, i, f, 0);
        } else if (L != i) merge_into(g, L, i);
        else w->state = GS_W_LEAD;
        return 1;
      }
      if (flow_path(g, w, GS_FLOW_FLAG, 24)) { w->state = GS_W_FLAG; return 1; }
    }
    return plan_settle(g, i); /* no flag, or none it can reach: settle */
  case GS_MODE_GATHER:
    if (w->str < 12) {
      int j = nearest_walker(g, i, 20, is_friend);
      if (j >= 0 && way_to(g, w, (int)g->wk[j].x, (int)g->wk[j].z, 22)) {
        w->state = GS_W_GATHER, w->foe = (int16_t)j;
        return 4;
      }
    }
    return plan_settle(g, i);
  case GS_MODE_FIGHT:
    if ((r = plan_hunt(g, i)) > 0) return r;
    return plan_settle(g, i) - r;
  default: return plan_settle(g, i);
  }
}

static int blow(const gs_walker *a) { return (1 + a->str / 24) * (a->hero ? 3 : 1); }
static float might(const gs_walker *a) { return (float)a->str * (a->hero ? 2.0f : 1.0f); } /* big bands strike harder: a long fight ends */
static void battle_tick(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  int j = w->foe;
  if (j < 0 || j >= g->nwk || !g->wk[j].alive || g->wk[j].state != GS_W_BATTLE || g->wk[j].foe != i) {
    w->state = GS_W_IDLE, w->foe = -1, w->timer = 0;
    return;
  }
  if (i > j) return; /* the pair is resolved once, from its lower index */
  gs_walker *v = &g->wk[j];
  if (++w->timer % 14) return;
  /* the stronger side wins more blows */
  float p = might(w) / (might(w) + might(v));
  gs_walker *loser = frnd(g) < p ? v : w, *winner = loser == w ? v : w;
  loser->str = (int16_t)(loser->str - imin(loser->str, blow(winner)));
  if (loser->str <= 0) {
    int li = loser == w ? i : j, wi = loser == w ? j : i;
    push_ev(g, GS_EV_FALL, (int)loser->x, (int)loser->z, loser->faction, loser->hero, 0);
    g->fallen_total++;
    kill_walker(g, li);
    g->wk[wi].state = GS_W_IDLE, g->wk[wi].foe = -1, g->wk[wi].timer = 20;
  }
}

/* a home stormed: the storming band moves in, some of it */
static void take(gs_world *g, int i, int s) {
  gs_walker *w = &g->wk[i];
  gs_settle *t = &g->st[s];
  int was = t->faction;
  t->faction = w->faction, t->born = (int32_t)g->tick, t->siege = 0, t->grow = 0;
  int in = g->phase == GS_CLASH ? 0 : imax(1, imin(w->str / 3, CAP[t->tier]));
  int join = g->phase == GS_CLASH ? 0 : CAP[t->tier] / 2; /* some of its people go over to whoever took it */
  t->pop = (int16_t)imin(in + join, CAP[t->tier]), w->str = (int16_t)(w->str - in);
  g->taken_by[w->faction]++;
  g->claims_dirty = true, g->settle_ver++;
  claim_dirty(g, t);
  push_ev(g, GS_EV_TAKEN, t->tx, t->tz, s, w->faction, was);
  w->out = 0;
  if (w->str <= 0) kill_walker(g, i);
  else w->state = GS_W_IDLE, w->foe = -1, w->timer = 0;
}
static void siege_tick(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  int s = w->foe;
  if (s < 0 || s >= g->nst || !g->st[s].alive || g->st[s].faction == w->faction) {
    w->state = GS_W_IDLE, w->foe = -1;
    return;
  }
  gs_settle *t = &g->st[s];
  t->siege = 30;
  if (++w->timer % 16) return;
  if (w->hero) t->burn = (int16_t)imin(150, t->burn + 22); /* (its roofs alight as it goes at them) */
  /* the walls help those inside */
  int all = 0; /* every band at its walls counts */
  for (int k = 0; k < g->nwk; k++)
    if (g->wk[k].alive && g->wk[k].state == GS_W_SIEGE && g->wk[k].foe == s) all += (int)might(&g->wk[k]);
  float p = (float)all / ((float)all + (float)t->pop * 1.0f + 1);
  if (frnd(g) < p) t->pop = (int16_t)(t->pop - blow(w));
  else w->str = (int16_t)(w->str - 1 - t->pop / 24);
  if (w->str <= 0) {
    push_ev(g, GS_EV_FALL, (int)w->x, (int)w->z, w->faction, w->hero, 0);
    g->fallen_total++;
    kill_walker(g, i);
    return;
  }
  if (t->pop > 0) return;
  if (w->hero) { /* a champion wants no home: it burns it, and goes on */
    g->struck[w->faction][GS_P_HERO]++, g->burned_total++;
    ruin(g, s, 4, 0);
    w->str = (int16_t)(w->str > 2 ? w->str - 2 : 1), w->state = GS_W_IDLE, w->foe = -1, w->timer = 30;
  } else take(g, i, s);
}

static void move_along(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  int c = path_next(w);
  if (c < 0) return;
  int cx = c % GS_W, cz = c / GS_W;
  SWIM = w->state == GS_W_FLEE;
  bool ok = walkable(g, cx, cz);
  SWIM = false;
  if (!ok) { /* the way flooded: think again */
    w->state = GS_W_IDLE, w->timer = 0, w->path_n = 0;
    return;
  }
  float tx = (float)cx + 0.5f, tz = (float)cz + 0.5f, dx = tx - w->x, dz = tz - w->z, d = sqrtf(dx * dx + dz * dz);
  /* uphill is slower */
  float up = gs_ground(g, cx, cz) - gs_ground(g, imin(GS_W - 1, (int)w->x), imin(GS_W - 1, (int)w->z));
  float sp = SPEED * (g->phase == GS_CLASH ? g->w[imin(GS_W - 1, (int)w->z)][imin(GS_W - 1, (int)w->x)] > 0.2f ? 0.8f : 1.35f : 1.0f) * (up > 0.2f ? 0.7f : 1.0f) * (w->leader ? 0.9f : 1.0f) * (w->hero ? 1.45f : 1.0f) * (w->state == GS_W_FLEE ? 1.35f : 1.0f) * (w->sink ? 0.3f : 1.0f);
  if (d <= sp) {
    w->x = tx, w->z = tz, w->path_i++;
  } else {
    w->x += dx / d * sp, w->z += dz / d * sp;
    float want = atan2f(dx, dz), diff = want - w->face;
    while (diff > 3.14159265f) diff -= 6.2831853f;
    while (diff < -3.14159265f) diff += 6.2831853f;
    w->face += diff * 0.25f;
  }
}

static void walker_tick(gs_world *g, int i, int *budget) {
  gs_walker *w = &g->wk[i];
  w->px = w->x, w->pz = w->z;
  if (g->phase == GS_CLASH) { gsi_battle_walker(g, i); return; }
  if (g->phase == GS_OVER && g->clash_all) { w->state = GS_W_IDLE; return; } /* (it is over: they stand where they are) */
  int tx = imin(GS_W - 1, imax(0, (int)w->x)), tz = imin(GS_W - 1, imax(0, (int)w->z));
  /* in the water: out to dry land, or drown */
  if (g->w[tz][tx] > 0.25f && g->phase != GS_CLASH) {
    if (++w->wet_t > (g->sea > GS_SEA + 0.05f ? 330 : 150)) {
      push_ev(g, GS_EV_DROWN, tx, tz, w->faction, w->str, 0);
      g->drowned_total += w->str;
      kill_walker(g, i);
      return;
    }
    if (w->state == GS_W_BATTLE || w->state == GS_W_SIEGE) w->state = GS_W_IDLE;
  } else w->wet_t = 0;
  /* a bog has them, or the fire of the mountain */
  if (g->mire[tz][tx] && g->phase != GS_CLASH) {
    if (++w->sink >= 40) {
      int lost = imin(w->str, 1 + w->str / 10);
      w->sink = 1, w->str = (int16_t)(w->str - lost), g->swallowed_total += lost;
      g->mire[tz][tx] = (uint8_t)(g->mire[tz][tx] > 14 ? g->mire[tz][tx] - 13 : 1); /* (it fills as it feeds) */
      if (w->str <= 0) {
        push_ev(g, GS_EV_SWALLOW, tx, tz, w->faction, 0, 0);
        kill_walker(g, i);
        return;
      }
    }
  } else w->sink = 0;
  if (hot(g, tx, tz) && g->phase != GS_CLASH && g->tick % 24 == 0) {
    int lost = imin(w->str, 1 + w->str / 4);
    w->str = (int16_t)(w->str - lost), g->scorched_total += lost;
    if (w->str <= 0) {
      push_ev(g, GS_EV_SCORCH, tx, tz, w->faction, 0, 0);
      kill_walker(g, i);
      return;
    }
  }
  if (g->phase != GS_CLASH && !w->hero && ++w->out > WEARY_T && w->out % (12 * GS_TPS) == 0) {
    g->weary_total++;
    if (--w->str <= 0) {
      push_ev(g, GS_EV_WEARY, tx, tz, w->faction, 0, 0);
      kill_walker(g, i);
      return;
    }
  }
  if (w->state == GS_W_BATTLE) { battle_tick(g, i); return; }
  if (w->state == GS_W_SIEGE) { siege_tick(g, i); return; }
  /* meeting an enemy: a battle */
  int e = nearest_walker(g, i, 0.75f, is_enemy);
  if (e >= 0 && g->wk[e].state != GS_W_BATTLE) {
    gs_walker *v = &g->wk[e];
    w->state = v->state = GS_W_BATTLE, w->foe = (int16_t)e, v->foe = (int16_t)i, w->timer = v->timer = 0;
    w->path_n = v->path_n = 0;
    g->battles++;
    push_ev(g, GS_EV_BATTLE, (int)((w->x + v->x) * 0.5f), (int)((w->z + v->z) * 0.5f), 0, 0, 0);
    return;
  }
  if (w->state == GS_W_LEAD) {
    if (g->mode[w->faction] != GS_MODE_FLAG || !g->flag_set[w->faction] || (int)w->x != g->flag_x[w->faction] || (int)w->z != g->flag_z[w->faction])
      w->state = GS_W_IDLE;
    else return;
  }
  /* arrived, or nothing to do: decide (a few walkers a tick plan their way) */
  bool done = path_next(w) < 0;
  if (w->state == GS_W_FLEE && done) w->state = GS_W_IDLE;
  if (w->state == GS_W_SETTLE && done) {
    if (settle_here(g, i)) return;
    w->state = GS_W_IDLE;
  }
  if (w->state == GS_W_GATHER) {
    int j = w->foe;
    if (j >= 0 && j < g->nwk && g->wk[j].alive && g->wk[j].faction == w->faction) {
      float dx = g->wk[j].x - w->x, dz = g->wk[j].z - w->z;
      if (dx * dx + dz * dz < 0.5f * 0.5f) {
        int keep = imin(i, j), go = imax(i, j);
        merge_into(g, keep, go);
        g->wk[keep].state = GS_W_IDLE, g->wk[keep].timer = 10;
        return;
      }
    } else w->state = GS_W_IDLE;
  }
  if (w->state == GS_W_HUNT && w->foe >= 0 && w->foe < g->nst && g->st[w->foe].alive) {
    const gs_settle *s = &g->st[w->foe];
    float dx = (float)s->tx + 0.5f - w->x, dz = (float)s->tz + 0.5f - w->z;
    if (g->st[w->foe].faction == w->faction) w->state = GS_W_IDLE;
    else if (dx * dx + dz * dz < 1.6f * 1.6f) { w->state = GS_W_SIEGE, w->timer = 0, w->path_n = 0; return; }
  }
  if (w->state == GS_W_FLAG && done) w->state = GS_W_IDLE;
  /* a settler passing a good empty spot on its way settles there */
  if (w->state == GS_W_IDLE || done) {
    if (w->timer > 0) { w->timer--; return; }
    if (*budget <= 0) return;
    if (!w->hero && (w->state == GS_W_IDLE || w->state == GS_W_WANDER || w->state == GS_W_SETTLE) && g->mode[w->faction] == GS_MODE_SETTLE && settle_here(g, i)) return;
    *budget -= decide(g, i);
    if (!w->alive) return; /* (it joined the leader) */
    /* re-plan now and then even mid-way, so a walker heading for a spot someone else took turns aside */
    w->timer = 0;
  }
  move_along(g, i);
}

void gs_set_mode(gs_world *g, int faction, gs_mode m) {
  if (g->phase == GS_CLASH) { /* in the last battle they hear two things: stand at the flag, and go for them */
    if (m == GS_MODE_FIGHT || m == GS_MODE_FLAG) g->mode[faction] = m, g->order[faction] = (uint8_t)m;
    return;
  }
  if (g->mode[faction] == m || g->phase >= GS_CLASH) return;
  g->mode[faction] = m;
  for (int i = 0; i < g->nwk; i++) {
    gs_walker *w = &g->wk[i];
    if (!w->alive || w->faction != faction) continue;
    if (w->state == GS_W_BATTLE || w->state == GS_W_SIEGE) continue;
    w->state = GS_W_IDLE, w->path_n = 0, w->timer = (int)(rnd(g) % 20);
  }
}

void gs_set_flag(gs_world *g, int faction, int tx, int tz) {
  tx = imin(GS_W - 2, imax(1, tx)), tz = imin(GS_W - 2, imax(1, tz));
  g->flag_t[faction] = (int32_t)g->tick;
  g->flag_set[faction] = true, g->flag_x[faction] = (int16_t)tx, g->flag_z[faction] = (int16_t)tz;
  if (g->fb.on && g->fb.f == faction && g->fb.k == GS_FLOW_FLAG) g->fb.on = false;
  g->fb_next = faction * GS_FLOWS + GS_FLOW_FLAG; /* its ways come next */
  if (g->phase >= GS_CLASH) return;
  int L = g->leader[faction];
  if (L >= 0) g->wk[L].state = GS_W_IDLE;
  for (int i = 0; i < g->nwk; i++) {
    gs_walker *w = &g->wk[i];
    if (w->alive && w->faction == faction && w->state == GS_W_FLAG) w->state = GS_W_IDLE, w->path_n = 0, w->timer = (int)(rnd(g) % 20);
  }
}

/* ── water ────────────────────────────────────────────────────────────
 * Virtual pipes between the four neighbours, the open sea all round. A chunk whose water has been still for a
 * second sleeps (no work, its pipes closed); a change of land in or beside it, or water running into it from an awake
 * chunk, wakes it. Most of the world's water is still most of the time. */
static float NW[GS_W][GS_W];
static void wake(gs_world *g, int cx, int cz) {
  if (cx < 0 || cz < 0 || cx >= GS_CHUNKS || cz >= GS_CHUNKS) return;
  g->wake[cz][cx] = 1, g->calm[cz][cx] = 0;
}
static void ground_cache(gs_world *g, int x0, int z0, int x1, int z1) {
  for (int z = imax(0, z0); z <= imin(GS_W - 1, z1); z++)
    for (int x = imax(0, x0); x <= imin(GS_W - 1, x1); x++) g->gr[z][x] = gs_ground(g, x, z);
}
typedef float v4 __attribute__((vector_size(16)));
static void water(gs_world *g) {
  static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
  /* the outflows, in awake chunks */
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      if (!g->wake[cz][cx]) continue;
      for (int z = cz * GS_CHUNK; z < (cz + 1) * GS_CHUNK; z++)
        for (int x = cx * GS_CHUNK; x < (cx + 1) * GS_CHUNK; x++) {
          float wv = g->w[z][x], s = g->gr[z][x] + wv, *f = g->f[z][x], sum = 0;
          if (wv <= 0) { f[0] = f[1] = f[2] = f[3] = 0; continue; }
          if (x > 0 && z > 0 && x < GS_W - 1 && z < GS_W - 1) { /* (the four at once) */
            v4 v, sn = { g->gr[z][x + 1] + g->w[z][x + 1], g->gr[z][x - 1] + g->w[z][x - 1], g->gr[z + 1][x] + g->w[z + 1][x], g->gr[z - 1][x] + g->w[z - 1][x] };
            memcpy(&v, f, sizeof v);
            v = v * WATER_DAMP + WATER_K * (s - sn);
            v = (v4)((v > 0) & (__typeof__(v > 0))v);
            sum = v[0] + v[1] + v[2] + v[3];
            if (sum > wv) v *= wv / sum;
            memcpy(f, &v, sizeof v);
            continue;
          }
          for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], nz = z + DZ[d];
            float sn = (nx < 0 || nz < 0 || nx >= GS_W || nz >= GS_W) ? g->sea : g->gr[nz][nx] + g->w[nz][nx];
            float v = f[d] * WATER_DAMP + WATER_K * (s - sn);
            f[d] = v > 0 ? v : 0;
            sum += f[d];
          }
          if (sum > wv) {
            float k = sum > 0 ? wv / sum : 0;
            for (int d = 0; d < 4; d++) f[d] *= k;
          }
        }
    }
  /* water running out of an awake chunk into a sleeping one wakes it (it moves from the next tick) */
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      if (!g->wake[cz][cx]) continue;
      int x0 = cx * GS_CHUNK, z0 = cz * GS_CHUNK, x1 = x0 + GS_CHUNK - 1, z1 = z0 + GS_CHUNK - 1;
      for (int k = 0; k < GS_CHUNK; k++) {
        if (cx + 1 < GS_CHUNKS && !g->wake[cz][cx + 1] && g->f[z0 + k][x1][0] > 3e-4f) g->f[z0 + k][x1][0] = 0, wake(g, cx + 1, cz);
        if (cx > 0 && !g->wake[cz][cx - 1] && g->f[z0 + k][x0][1] > 3e-4f) g->f[z0 + k][x0][1] = 0, wake(g, cx - 1, cz);
        if (cz + 1 < GS_CHUNKS && !g->wake[cz + 1][cx] && g->f[z1][x0 + k][2] > 3e-4f) g->f[z1][x0 + k][2] = 0, wake(g, cx, cz + 1);
        if (cz > 0 && !g->wake[cz - 1][cx] && g->f[z0][x0 + k][3] > 3e-4f) g->f[z0][x0 + k][3] = 0, wake(g, cx, cz - 1);
      }
    }
  /* the depths */
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      if (!g->wake[cz][cx]) continue;
      float most = 0, fl = 0;
      for (int z = cz * GS_CHUNK; z < (cz + 1) * GS_CHUNK; z++)
        for (int x = cx * GS_CHUNK; x < (cx + 1) * GS_CHUNK; x++) {
          const float *f = g->f[z][x];
          float out = f[0] + f[1] + f[2] + f[3], in = 0, inx = 0, inz = 0;
          if (x > 0) in += g->f[z][x - 1][0], inx += g->f[z][x - 1][0];
          if (x < GS_W - 1) in += g->f[z][x + 1][1], inx -= g->f[z][x + 1][1];
          if (z > 0) in += g->f[z - 1][x][2], inz += g->f[z - 1][x][2];
          if (z < GS_W - 1) in += g->f[z + 1][x][3], inz -= g->f[z + 1][x][3];
          float s = g->gr[z][x] + g->w[z][x];
          if (x == 0 || z == 0 || x == GS_W - 1 || z == GS_W - 1) {
            float v = WATER_K * (g->sea - s);
            if (v > 0) in += v;
          }
          float nw = g->w[z][x] + in - out;
          if (nw <= 0 && g->w[z][x] <= 0) { NW[z][x] = 0, g->vx[z][x] = g->vz[z][x] = 0; continue; } /* (dry, and stays so) */
          if (nw < 0.003f && in < 0.001f) nw = nw > 0.0002f ? nw * 0.9f : 0; /* a film dries */
          if (nw < 0) nw = 0;
          NW[z][x] = nw;
          float dep = fmaxf(0.05f, nw);
          g->vx[z][x] = (inx + f[0] - f[1]) * 0.5f / dep;
          g->vz[z][x] = (inz + f[2] - f[3]) * 0.5f / dep;
          float d = fabsf(nw - g->w[z][x]);
          if (d > most) most = d;
          if (out > fl) fl = out;
        }
      bool moved = false;
      for (int z = cz * GS_CHUNK; z < (cz + 1) * GS_CHUNK; z++)
        for (int x = cx * GS_CHUNK; x < (cx + 1) * GS_CHUNK; x++) {
          float d = NW[z][x] - g->w[z][x];
          if (d > 0.0015f || d < -0.0015f) moved = true;
          g->w[z][x] = NW[z][x];
          bool wet = NW[z][x] >= GS_WET;
          if (wet != g->wet_was[z][x]) {
            g->wet_was[z][x] = wet;
            g->claims_dirty = true;
            if (wet && g->gr[z][x] >= GS_SEA - 0.01f && g->nev < GS_MAX_EV / 2) push_ev(g, GS_EV_FLOOD, x, z, 0, 0, 0);
          }
        }
      if (moved) g->water_dirty[cz][cx] = 1, g->water_ver++;
      /* still for a second: sleep, its pipes closed */
      if (most < 1.5e-4f && fl < 1e-3f) {
        if (++g->calm[cz][cx] > GS_TPS) {
          g->wake[cz][cx] = 0;
          for (int z = cz * GS_CHUNK; z < (cz + 1) * GS_CHUNK; z++)
            for (int x = cx * GS_CHUNK; x < (cx + 1) * GS_CHUNK; x++) g->f[z][x][0] = g->f[z][x][1] = g->f[z][x][2] = g->f[z][x][3] = 0, g->vx[z][x] = g->vz[z][x] = 0;
        }
      } else g->calm[cz][cx] = 0;
    }
}

/* ── the match ───────────────────────────────────────────────────────── */
static void phase(gs_world *g, gs_phase p) {
  g->phase = (uint8_t)p, g->phase_t = (int32_t)g->tick;
  push_ev(g, GS_EV_PHASE, GS_MID, GS_MID, p, 0, 0);
}
/* the Groundswell's land: a hill in the middle of the world and a causeway to each people's first home. Its slopes keep
 * the slope rule, so it can be laid over the land as it is (the higher of the two) at any stage of its rising */
static void rise_plan(gs_world *g) {
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++) {
      float dx = (float)(x - GS_MID), dz = (float)(z - GS_MID), t = 5.4f - 0.36f * sqrtf(dx * dx + dz * dz);
      for (int f = 0; f < GS_FACTIONS; f++) {
        float ax = (float)(g->start_x[f] - GS_MID), az = (float)(g->start_z[f] - GS_MID);
        float u = (dx * ax + dz * az) / (ax * ax + az * az);
        u = u < 0 ? 0 : u > 1 ? 1 : u;
        float ex = dx - ax * u, ez = dz - az * u, c = 1.0f - 0.7f * fmaxf(0, sqrtf(ex * ex + ez * ez) - 2.6f);
        if (c > t) t = c;
      }
      int h = (int)floorf(t);
      if (rim(x, z) || h < GS_HMIN) h = GS_HMIN;
      g->rise[z][x] = (int8_t)h;
    }
}
/* the tiles round a point that has been heaved up out of the sea let its water go at once (it does not stand on them) */
static void shed(gs_world *g, int px, int pz) {
  for (int dz = -1; dz <= 0; dz++)
    for (int dx = -1; dx <= 0; dx++) {
      int x = px + dx, z = pz + dz;
      if (x < 0 || z < 0 || x >= GS_W || z >= GS_W || g->w[z][x] <= 0) continue;
      float most = g->sea - g->gr[z][x];
      if (g->w[z][x] > most) g->w[z][x] = most > 0 ? most : 0;
    }
}
void gsi_shed(gs_world *g, int px, int pz) { shed(g, px, pz); }
/* it spreads out from the middle, a swell that heaves the land up as it passes */
static void rise_tick(gs_world *g) {
  float R = (float)((int32_t)g->tick - g->phase_t) / (float)(GS_RISE_T * GS_TPS) * 110.0f;
  for (int z = 2; z < GS_P - 2; z++)
    for (int x = 2; x < GS_P - 2; x++) {
      int t = g->rise[z][x];
      if (t <= g->h[z][x]) continue;
      float dx = (float)(x - GS_MID), dz = (float)(z - GS_MID), d = sqrtf(dx * dx + dz * dz);
      int up = (int)floorf((float)GS_HMIN + 0.7f * (R - d));
      if (up < t) t = up;
      if (t > g->h[z][x]) {
        g->h[z][x] = (int8_t)t, mark_land(g, x, z);
        shed(g, x, z);
        for (int q = 0; q < 4; q++) g->wood[z - (q & 1)][x - (q >> 1)] = 0;
      }
    }
}
static void match_tick(gs_world *g) {
  if (!GS_MATCH) return;
  int sec = (int)(g->tick / GS_TPS);
  /* (no clock: nothing comes till a god has called it) */
  if (g->phase == GS_PLAYING && g->rise_s) phase(g, GS_OMEN);
  if (g->phase == GS_OMEN && sec >= g->rise_s) rise_plan(g), phase(g, GS_RISING), g->rising_t = (int32_t)g->tick;
  if (g->phase == GS_RISING) {
    if (g->tick % 6 == 0) rise_tick(g);
    if (sec >= g->rise_s + GS_RISE_T) {
      phase(g, GS_CLASH);
      for (int i = 0; i < g->nwk; i++)
        if (g->wk[i].alive) g->wk[i].state = GS_W_IDLE, g->wk[i].leader = 0, g->wk[i].path_n = 0, g->wk[i].timer = (int)(rnd(g) % 30);
      for (int f = 0; f < GS_FACTIONS; f++) g->leader[f] = -1;
      g->fb.on = false, g->fb_next = 0;
      gsi_battle_begin(g);
    }
  }
  if (g->phase == GS_CLASH)
    /* every home empties: its people march */
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive || s->pop <= 0 || s->siege > 0 || (g->tick + (uint32_t)i * 37) % 200) continue;
      if (gs_spawn_walker(g, s->faction, (float)s->tx + 0.5f, (float)s->tz + 0.5f, s->pop) >= 0) s->pop = 0;
    }
}

/* a test's scene: the last battle, n bands of str people a side about to come to the hill */
void gs_stage_clash(gs_world *g, int n0, int n1, int str) {
  rise_plan(g);
  for (int z = 2; z < GS_P - 2; z++)
    for (int x = 2; x < GS_P - 2; x++)
      if (g->rise[z][x] > g->h[z][x]) {
        g->h[z][x] = g->rise[z][x], mark_land(g, x, z), shed(g, x, z);
        for (int q = 0; q < 4; q++) g->wood[z - (q & 1)][x - (q >> 1)] = 0;
      }
  for (int i = 0; i < g->nwk; i++)
    if (g->wk[i].alive) kill_walker(g, i);
  for (int i = 0; i < g->nst; i++) g->st[i].pop = 0;
  g->pop[0] = n0 * str, g->pop[1] = n1 * str;
  g->rising_t = (int32_t)g->tick, g->met_t = 0;
  phase(g, GS_CLASH);
  gsi_battle_begin(g);
  for (int f = 0; f < GS_FACTIONS; f++)
    for (int i = 0; i < (f ? n1 : n0); i++) {
      float u = 5.0f + (float)(i / 9) * 1.2f, v = ((float)(i % 9) - 4) * 1.2f;
      const gs_host *h = &g->host[f];
      int w = gs_spawn_walker(g, f, (float)GS_MID - h->dx * u - h->dz * v, (float)GS_MID - h->dz * u + h->dx * v, str);
      if (w >= 0) g->wk[w].face = atan2f(h->dx, h->dz), g->wk[w].rank = -1;
    }
  g->phase_t -= 60 * GS_TPS; /* (they have waited long enough) */
}

/* ── the tick ─────────────────────────────────────────────────────────── */
void gs_tick(gs_world *g) {
  g->tick++;
  gs_powers_tick(g);
  water(g);
  sites(g, (int)(g->tick * 4 % GS_W), (int)(g->tick * 4 % GS_W) + 4);
  flow_tick(g);
  if (g->tick % 15 == 0) reach_of(g, (int)(g->tick / 15) & 1);
  match_tick(g);
  /* settlements: the land under them, their fields, their people */
  if (g->claims_dirty && (g->tick % 6) == 0) {
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive) continue;
      if (!gs_dry(g, s->tx, s->tz)) ruin(g, i, 1, 0.4f);
      else if (!gs_flat(g, s->tx, s->tz) || g->h[s->tz][s->tx] != s->h) {
        const gs_act *a = gs_threat(g, (float)s->tx + 0.5f, (float)s->tz + 0.5f);
        bool quake = a && (a->power == GS_P_QUAKE || a->power == GS_P_MOUNT) && gs_act_age(g, a) > 0;
        if (quake) g->struck[a->f][a->power]++;
        ruin(g, i, quake ? 2 : 0, quake ? 0.6f : 1);
      }
    }
    claims(g);
    bool shrink = false;
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive) continue;
      int t = gs_tier_of(s->fields);
      bool bog = false;
      for (int q = 0; q < 25 && t < s->tier; q++) bog = bog || g->mire[s->tz - 2 + q / 5][s->tx - 2 + q % 5];
      if (t < s->tier && (bog || gs_threat(g, (float)s->tx + 0.5f, (float)s->tz + 0.5f))) { shrink = true; continue; } /* (it stands or it falls; it does not dwindle while the ground is moving) */
      if (t != s->tier) {
        push_ev(g, GS_EV_TIER, s->tx, s->tz, i, t, s->tier);
        if (t > s->tier) g->tier_ups++;
        s->tier = (uint8_t)t, s->tier_t = (int32_t)g->tick;
        g->settle_ver++;
      }
    }
    g->claims_dirty = shrink;
  }
  memset(g->full, 0, sizeof g->full);
  for (int i = 0; i < g->nst; i++) {
    gs_settle *s = &g->st[i];
    if (!s->alive) continue;
    if (s->siege > 0) { s->siege--; continue; }
    if (g->phase >= GS_CLASH) continue;
    int cap = gs_capacity(s->tier);
    if (s->pop < cap) {
      s->grow += RATE[s->tier] / GS_TPS;
      while (s->grow >= 1) s->grow -= 1, s->pop++;
    }
    if (s->pop > cap) s->pop = (int16_t)cap; /* (a tier lost: the overflow leaves below) */
    if (gs_wants_room(g, i)) g->full[s->faction]++;
    if (s->pop >= cap && (g->mode[s->faction] >= GS_MODE_FIGHT || (door(g, s, GS_FLOW_SITE) < 110 && g->walkers[s->faction] < 4 + g->rooms / 6))) {
      int out = (cap + 1) / 2; /* half of them set out */
      int w = gs_spawn_walker(g, s->faction, (float)s->tx + 0.5f, (float)s->tz + 0.5f, out);
      if (w >= 0) {
        s->pop = (int16_t)(s->pop - out);
        g->released_total++;
        push_ev(g, GS_EV_RELEASE, s->tx, s->tz, i, w, 0);
      }
    }
  }
  buckets(g);
  if (g->phase == GS_CLASH) gsi_battle_tick(g);
  int budget = DECIDE_BUDGET;
  /* walkers in turn from a rotating start, so the decision budget is shared fairly */
  int n = g->nwk, start = n ? (int)(g->tick % (uint32_t)n) : 0;
  for (int k = 0; k < n; k++) {
    int i = (start + k) % n;
    if (g->wk[i].alive) walker_tick(g, i, &budget);
  }
  while (g->nwk > 0 && !g->wk[g->nwk - 1].alive) g->nwk--;
  while (g->nst > 0 && !g->st[g->nst - 1].alive) g->nst--;
  /* the counts and the mana */
  memset(g->pop, 0, sizeof g->pop), memset(g->walkers, 0, sizeof g->walkers), memset(g->settles, 0, sizeof g->settles);
  memset(g->tiers, 0, sizeof g->tiers);
  for (int i = 0; i < g->nwk; i++)
    if (g->wk[i].alive) g->pop[g->wk[i].faction] += g->wk[i].str, g->walkers[g->wk[i].faction]++;
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive) g->pop[g->st[i].faction] += g->st[i].pop, g->settles[g->st[i].faction]++, g->tiers[g->st[i].faction][g->st[i].tier]++;
  for (int f = 0; f < GS_FACTIONS; f++) {
    if (g->pop[f] > g->peak[f]) g->peak[f] = g->pop[f];
    if (g->phase <= GS_CLASH) g->mana[f] = fminf(GS_MANA_MAX, g->mana[f] + (g->phase == GS_CLASH ? GS_MANA_CLASH : gs_mana_rate(g->pop[f])) / GS_TPS);
  }
  if (GS_MATCH && g->phase != GS_OVER && (!g->pop[0] || !g->pop[1])) {
    g->winner = g->pop[0] ? 0 : 1;
    phase(g, GS_OVER);
  }
}

uint32_t gs_hash(const gs_world *g) {
  uint32_t h = 2166136261u;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++) MIX(g->h[z][x]);
  for (int i = 0; i < g->nwk; i++)
    if (g->wk[i].alive) MIX((int)(g->wk[i].x * 64)), MIX((int)(g->wk[i].z * 64)), MIX(g->wk[i].str);
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive) MIX(g->st[i].tx), MIX(g->st[i].tz), MIX(g->st[i].pop), MIX(g->st[i].tier);
  MIX((int)g->mana[0]);
#undef MIX
  return h;
}

static bool enemy_of(const gs_walker *a, const gs_walker *b) { return a->faction != b->faction; }
/* ── for powers.c and battle.c ────────────────────────────────────────────────────── */
uint32_t gsi_rnd(gs_world *g) { return rnd(g); }
float gsi_frnd(gs_world *g) { return frnd(g); }
void gsi_event(gs_world *g, gs_evkind k, int x, int z, int a, int b, int c) { push_ev(g, k, x, z, a, b, c); }
void gsi_mark_land(gs_world *g, int px, int pz) { mark_land(g, px, pz); }
bool gsi_rim(int px, int pz) { return rim(px, pz); }
void gsi_kill_walker(gs_world *g, int i) { kill_walker(g, i); }
void gsi_ruin(gs_world *g, int i, int why, float share) { ruin(g, i, why, share); }
void gsi_phase(gs_world *g, gs_phase p) { phase(g, p); }
int gsi_nearest_enemy(const gs_world *g, int i, float r) { return nearest_walker(g, i, r, enemy_of); }
bool gsi_flow_path(gs_world *g, int i, int k, int most) { return flow_path(g, &g->wk[i], k, most); }
void gsi_move_along(gs_world *g, int i) { move_along(g, i); }
void gsi_wake(gs_world *g, int cx, int cz) { wake(g, cx, cz); }
void gsi_begin(gs_world *g) {
  claims(g);
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive) g->st[i].tier = (uint8_t)gs_tier_of(g->st[i].fields);
  sites(g, 0, GS_W);
  for (int f = 0; f < GS_FACTIONS; f++) reach_of(g, f);
}
