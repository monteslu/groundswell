/* Groundswell's rules (sim.h). */
#include "sim.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const GS_TIER_NAME[GS_TIERS + 1] = { "", "camp", "lodge", "homestead", "hall", "citadel" };
const char *const GS_MODE_NAME[GS_MODE_COUNT] = { "Settle", "Gather", "Fight", "Rally" };

/* people a tier holds, and how fast it grows (people a second) */
static const int CAP[GS_TIERS + 1] = { 0, 3, 6, 12, 24, 40 };
static const float RATE[GS_TIERS + 1] = { 0, 0.12f, 0.17f, 0.22f, 0.27f, 0.32f };
#define SPEED (1.45f / GS_TPS)          /* tiles a tick */
#define MANA_PER_PERSON (0.2f / GS_TPS) /* mana a person a tick */
#define SITE_R 11                        /* how far a walker looks for a place to settle (tiles) */
#define DECIDE_BUDGET 20                 /* walkers that may plan a path in one tick */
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
static bool walkable(const gs_world *g, int tx, int tz) { return inside(tx, tz) && g->w[tz][tx] < GS_WET; }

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
  g->flag_field_dirty = true;
}

static int8_t TMP[GS_P][GS_P];
static int16_t QX[GS_P * GS_P], QZ[GS_P * GS_P];
static bool rim(int px, int pz) { return px <= 1 || pz <= 1 || px >= GS_P - 2 || pz >= GS_P - 2; }

/* the cascade of a shape into TMP; the points moved, or 0 when it cannot */
static int cascade(const gs_world *g, int px, int pz, int dir) {
  if (rim(px, pz)) return 0;
  int t = g->h[pz][px] + dir;
  if (t > GS_HMAX || t < GS_HMIN) return 0;
  memcpy(TMP, g->h, sizeof TMP);
  TMP[pz][px] = (int8_t)t;
  int qh = 0, qt = 0, moved = 1;
  QX[qt] = (int16_t)px, QZ[qt] = (int16_t)pz, qt++;
  while (qh < qt) {
    int x = QX[qh], z = QZ[qh];
    qh++;
    for (int dz = -1; dz <= 1; dz++)
      for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dz) continue;
        int nx = x + dx, nz = z + dz;
        if (nx < 0 || nz < 0 || nx >= GS_P || nz >= GS_P) continue;
        int want = TMP[nz][nx];
        if (dir > 0 && want < TMP[z][x] - 1) want = TMP[z][x] - 1;
        if (dir < 0 && want > TMP[z][x] + 1) want = TMP[z][x] + 1;
        if (want == TMP[nz][nx]) continue;
        if (rim(nx, nz)) return 0;
        TMP[nz][nx] = (int8_t)want;
        moved++;
        if (qt < GS_P * GS_P) QX[qt] = (int16_t)nx, QZ[qt] = (int16_t)nz, qt++;
      }
  }
  return moved;
}

int gs_shape_cost(const gs_world *g, int px, int pz, int dir) { return cascade(g, px, pz, dir); }

int gs_shape(gs_world *g, int faction, int px, int pz, int dir) {
  int moved = cascade(g, px, pz, dir);
  if (moved <= 0) return 0;
  float cost = (float)moved * GS_COST_LEVEL;
  if (g->mana[faction] < cost) {
    push_ev(g, GS_EV_NOMANA, px, pz, (int)cost, 0, 0);
    return -1;
  }
  g->mana[faction] -= cost;
  int x0 = GS_P, x1 = -1, z0 = GS_P, z1 = -1;
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++)
      if (TMP[z][x] != g->h[z][x]) {
        g->h[z][x] = TMP[z][x];
        mark_land(g, x, z);
        x0 = imin(x0, x), x1 = imax(x1, x), z0 = imin(z0, z), z1 = imax(z1, z);
      }
  (void)x0, (void)x1, (void)z0, (void)z1;
  g->shaped_points += moved;
  push_ev(g, GS_EV_SHAPE, px, pz, dir, moved, 0);
  return moved;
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

void gs_new(gs_world *g, uint32_t seed) {
  memset(g, 0, sizeof *g);
  g->seed = seed, g->rng = seed * 2654435761u + 12345u;
  if (!g->rng) g->rng = 1;
  /* two large islands (west: the player's people, east: the rival's) with smaller ones between and round them,
   * the land rough everywhere, so flat ground is something to make */
  const float cx[2] = { 38, 92 }, cz[2] = { 66, 60 };
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++) {
      float m = 0;
      for (int i = 0; i < 2; i++) {
        float dx = ((float)x - cx[i]) / 34.0f, dz = ((float)z - cz[i]) / 40.0f;
        float d = sqrtf(dx * dx + dz * dz);
        float k = 1.0f - d;
        if (k > m) m = k;
      }
      float n = fbm(seed, (float)x * 0.045f, (float)z * 0.045f);
      float rough = fbm(seed ^ 0x5151u, (float)x * 0.21f, (float)z * 0.21f), grain = vnoise(seed ^ 0x7177u, (float)x * 0.55f, (float)z * 0.55f);
      float hgt = m * 9.0f + (n - 0.5f) * 10.0f + (rough - 0.5f) * 4.0f + (grain - 0.5f) * 2.6f + (hashf(seed ^ 0x3131u, x, z) - 0.5f) * 1.9f - 0.5f;
      int e = imin(imin(x, z), imin(GS_P - 1 - x, GS_P - 1 - z));
      if (e < 6) hgt = fminf(hgt, -2.0f + (float)e * 0.6f);
      int hi = (int)floorf(hgt + 0.5f);
      g->h[z][x] = (int8_t)(hi < GS_HMIN ? GS_HMIN : hi > 9 ? 9 : hi);
    }
  /* where each people starts: a small flat pad on its island */
  pad(g, 34, 66, 1, 3);
  pad(g, 94, 60, 1, 3);
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++)
      if (rim(x, z)) g->h[z][x] = (int8_t)(g->h[z][x] > -2 ? -2 : g->h[z][x]);
  enforce_slopes(g);
  /* the sea */
  ground_cache(g, 0, 0, GS_W - 1, GS_W - 1);
  memset(g->wake, 1, sizeof g->wake);
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) {
      float gr = gs_ground(g, x, z);
      g->w[z][x] = gr < GS_SEA ? GS_SEA - gr : 0;
      g->wet_was[z][x] = g->w[z][x] >= GS_WET;
    }
  for (int i = 0; i < GS_FACTIONS; i++) g->mana[i] = 150, g->leader[i] = -1, g->mode[i] = GS_MODE_SETTLE;
  memset(g->land_dirty, 1, sizeof g->land_dirty);
  memset(g->water_dirty, 1, sizeof g->water_dirty);
  g->claims_dirty = true, g->flag_field_dirty = true;
  /* the first settlements and walkers */
  gs_found(g, 0, 34, 66, 2);
  gs_found(g, 1, 94, 60, 2);
  for (int i = 0; i < 6; i++) {
    gs_spawn_walker(g, 0, 33.5f + (float)(i % 2) * 2.0f, 64.5f + (float)(i / 2) * 4.0f, 1);
    gs_spawn_walker(g, 1, 93.5f + (float)(i % 2) * 2.0f, 58.5f + (float)(i / 2) * 4.0f, 1);
  }
}

/* ── settlements ─────────────────────────────────────────────────────── */
static bool room_for(const gs_world *g, int tx, int tz) {
  if (tx < 2 || tz < 2 || tx >= GS_W - 2 || tz >= GS_W - 2) return false;
  if (!gs_flat(g, tx, tz) || g->h[tz][tx] < 1 || !gs_dry(g, tx, tz) || g->occ[tz][tx]) return false;
  for (int dz = -1; dz <= 1; dz++)
    for (int dx = -1; dx <= 1; dx++)
      if (g->occ[tz + dz][tx + dx]) return false;
  return true;
}
static bool field_ok(const gs_world *g, int x, int z, int h) {
  return x >= 1 && z >= 1 && x < GS_W - 1 && z < GS_W - 1 && !g->occ[z][x] && gs_flat(g, x, z) && g->h[z][x] == h && gs_dry(g, x, z);
}

int gs_site(const gs_world *g, int tx, int tz, int faction, int *fields) {
  if (fields) *fields = 0;
  if (!room_for(g, tx, tz)) return 0;
  /* one's own people never build on their own fields, so a home keeps the ground it has */
  int c = g->claim[tz][tx];
  if (c && g->st[c - 1].alive && g->st[c - 1].faction == faction) return 0;
  int h = g->h[tz][tx], n = 0;
  for (int dz = -2; dz <= 2; dz++)
    for (int dx = -2; dx <= 2; dx++) {
      if (!dx && !dz) continue;
      int x = tx + dx, z = tz + dz;
      if (field_ok(g, x, z, h) && !g->claim[z][x]) n++;
    }
  if (fields) *fields = n;
  return gs_tier_of(n);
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
  push_ev(g, GS_EV_SETTLE, tx, tz, i, faction, 0);
  return i;
}

static void ruin(gs_world *g, int i, int why) {
  gs_settle *s = &g->st[i];
  if (!s->alive) return;
  s->alive = 0;
  g->occ[s->tz][s->tx] = 0;
  g->claims_dirty = true;
  g->settle_ver++;
  g->land_dirty[s->tz / GS_CHUNK][s->tx / GS_CHUNK] = 1;
  push_ev(g, GS_EV_RUIN, s->tx, s->tz, i, why, s->faction);
  /* the people come out (into the water: half are lost) */
  int out = why == 1 ? s->pop / 2 : why == 2 ? 0 : s->pop;
  if (out > 0) gs_spawn_walker(g, s->faction, (float)s->tx + 0.5f, (float)s->tz + 0.5f, out);
}

static void claims(gs_world *g) {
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
          if (field_ok(g, x, z, s->h) && !g->claim[z][x]) g->claim[z][x] = (int16_t)(i + 1);
        }
    }
  for (int i = 0; i < g->nst; i++) g->st[i].fields = 0;
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++)
      if (g->claim[z][x]) g->st[g->claim[z][x] - 1].fields++;
  g->claims_dirty = false;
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
  w->state = GS_W_IDLE, w->foe = -1, w->born = (int32_t)g->tick, w->id = ++g->next_id;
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

/* breadth-first search over walkable tiles round a start, in a box of radius r; score(tile) picks the goal (the
 * highest score wins, ties to the nearest); the path to it goes into the walker */
static uint32_t BFS_GEN, BFS_MARK[GS_W * GS_W];
static uint16_t BFS_PREV[GS_W * GS_W], BFS_D[GS_W * GS_W], BFS_Q[GS_W * GS_W];
static const int DX8[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DZ8[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

typedef float (*score_fn)(const gs_world *g, int x, int z, int d, const void *u);

static bool step_ok(const gs_world *g, int x, int z, int k) {
  int nx = x + DX8[k], nz = z + DZ8[k];
  if (!walkable(g, nx, nz)) return false;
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

static float score_site(const gs_world *g, int x, int z, int d, const void *u) {
  const gs_walker *w = u;
  int fields;
  int tier = gs_site(g, x, z, w->faction, &fields);
  if (!tier) return -1e9f;
  /* the most room first, then the nearest; a tile far from the people's own settlements is fine */
  return (float)fields * 2.0f + (float)tier * 3.0f - (float)d * 1.2f;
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
static bool is_enemy(const gs_walker *a, const gs_walker *b) { return a->faction != b->faction; }
static bool is_friend(const gs_walker *a, const gs_walker *b) {
  return a->faction == b->faction && b->state != GS_W_BATTLE && b->state != GS_W_LEAD && b->state != GS_W_SIEGE;
}
static int nearest_enemy_settle(const gs_world *g, const gs_walker *a, float r) {
  int best = -1;
  float bd = r * r;
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive || s->faction == a->faction) continue;
    float dx = (float)s->tx + 0.5f - a->x, dz = (float)s->tz + 0.5f - a->z, d = dx * dx + dz * dz;
    if (d < bd) bd = d, best = i;
  }
  return best;
}

typedef struct { int tx, tz; } goal_t;
static float score_goal(const gs_world *g, int x, int z, int d, const void *u) {
  (void)g;
  const goal_t *t = u;
  float dx = (float)(x - t->tx), dz = (float)(z - t->tz);
  return -(dx * dx + dz * dz) * 4.0f - (float)d * 0.1f;
}

/* the flag's distance field over dry land */
static void flag_field(gs_world *g) {
  memset(g->flag_dist, 0xff, sizeof g->flag_dist);
  g->flag_field_dirty = false;
  if (!g->flag_set[0]) return;
  int fx = g->flag_x[0], fz = g->flag_z[0];
  int qh = 0, qt = 0;
  g->flag_dist[fz][fx] = 0, BFS_Q[qt++] = (uint16_t)(fz * GS_W + fx);
  while (qh < qt) {
    int c = BFS_Q[qh++], x = c % GS_W, z = c / GS_W, d = g->flag_dist[z][x];
    for (int k = 0; k < 8; k++) {
      int nx = x + DX8[k], nz = z + DZ8[k];
      if (!inside(nx, nz) || g->flag_dist[nz][nx] != 0xffff || !step_ok(g, x, z, k)) continue;
      g->flag_dist[nz][nx] = (uint16_t)(d + 1), BFS_Q[qt++] = (uint16_t)(nz * GS_W + nx);
    }
  }
}
/* the way down the flag's field from the walker's tile */
static bool flag_path(gs_world *g, gs_walker *w) {
  int x = (int)w->x, z = (int)w->z;
  if (!inside(x, z) || g->flag_dist[z][x] == 0xffff) return false;
  int n = 0;
  while (g->flag_dist[z][x] > 0 && n < GS_PATH) {
    int best = -1, bd = g->flag_dist[z][x];
    for (int k = 0; k < 8; k++) {
      int nx = x + DX8[k], nz = z + DZ8[k];
      if (!inside(nx, nz) || !step_ok(g, x, z, k)) continue;
      if (g->flag_dist[nz][nx] < bd) bd = g->flag_dist[nz][nx], best = k;
    }
    if (best < 0) break;
    x += DX8[best], z += DZ8[best];
    w->path[n++] = (uint16_t)(z * GS_W + x);
  }
  w->path_n = (uint8_t)n, w->path_i = 0;
  w->tx = (int16_t)g->flag_x[0], w->tz = (int16_t)g->flag_z[0];
  return true;
}

static void merge_into(gs_world *g, int into, int from) {
  g->wk[into].str = (int16_t)imin(30000, g->wk[into].str + g->wk[from].str);
  kill_walker(g, from);
}

static bool settle_here(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  int tx = (int)w->x, tz = (int)w->z;
  int tier = gs_site(g, tx, tz, w->faction, NULL);
  if (!tier) return false;
  int s = gs_found(g, w->faction, tx, tz, 0);
  if (s < 0) return false;
  int cap = gs_capacity(tier);
  int put = imin(w->str, cap);
  g->st[s].pop = (int16_t)put;
  w->str = (int16_t)(w->str - put);
  if (w->str <= 0) kill_walker(g, i);
  else w->state = GS_W_IDLE, w->timer = 30;
  return true;
}

static void plan_settle(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  float sc;
  int c = bfs(g, (int)w->x, (int)w->z, SITE_R, score_site, w, &sc);
  if (c >= 0 && sc > -1e8f) {
    take_path(w, c);
    w->tx = (int16_t)(c % GS_W), w->tz = (int16_t)(c / GS_W), w->state = GS_W_SETTLE;
    return;
  }
  c = bfs(g, (int)w->x, (int)w->z, 9, score_wander, w, &sc);
  if (c >= 0 && sc > -1e8f) {
    take_path(w, c);
    w->tx = (int16_t)(c % GS_W), w->tz = (int16_t)(c / GS_W), w->state = GS_W_WANDER;
    return;
  }
  w->state = GS_W_IDLE, w->timer = 60 + (int)(rnd(g) % 60), w->path_n = 0;
}

static void decide(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  gs_mode mode = g->mode[w->faction];
  w->path_n = w->path_i = 0;
  if (w->leader && mode != GS_MODE_FLAG) w->leader = 0, g->leader[w->faction] = -1;
  switch (mode) {
  case GS_MODE_FLAG:
    if (w->faction == 0 && g->flag_set[0]) {
      int x = (int)w->x, z = (int)w->z;
      if (x == g->flag_x[0] && z == g->flag_z[0]) {
        int L = g->leader[0];
        if (L < 0 || !g->wk[L].alive) {
          g->leader[0] = i, w->leader = 1, w->state = GS_W_LEAD;
          push_ev(g, GS_EV_LEADER, x, z, i, 0, 0);
        } else if (L != i) merge_into(g, L, i);
        else w->state = GS_W_LEAD;
        return;
      }
      if (flag_path(g, w)) { w->state = GS_W_FLAG; return; }
    }
    plan_settle(g, i); /* no flag, or none it can reach: settle */
    return;
  case GS_MODE_GATHER: {
    if (w->str < 12) {
      int j = nearest_walker(g, i, 20, is_friend);
      if (j >= 0) {
        goal_t t = { (int)g->wk[j].x, (int)g->wk[j].z };
        int c = bfs(g, (int)w->x, (int)w->z, 22, score_goal, &t, NULL);
        if (c >= 0 && c != (int)w->z * GS_W + (int)w->x) {
          take_path(w, c);
          w->tx = (int16_t)t.tx, w->tz = (int16_t)t.tz, w->state = GS_W_GATHER, w->foe = (int16_t)j;
          return;
        }
      }
    }
    plan_settle(g, i);
    return;
  }
  case GS_MODE_FIGHT: {
    int j = nearest_walker(g, i, 24, is_enemy);
    int s = nearest_enemy_settle(g, w, 24);
    goal_t t = { -1, -1 };
    if (j >= 0) t.tx = (int)g->wk[j].x, t.tz = (int)g->wk[j].z;
    else if (s >= 0) t.tx = g->st[s].tx, t.tz = g->st[s].tz;
    if (t.tx >= 0) {
      int c = bfs(g, (int)w->x, (int)w->z, 26, score_goal, &t, NULL);
      if (c >= 0) {
        take_path(w, c);
        w->tx = (int16_t)t.tx, w->tz = (int16_t)t.tz, w->state = GS_W_HUNT, w->foe = (int16_t)(j >= 0 ? -1 : s);
        return;
      }
    }
    plan_settle(g, i);
    return;
  }
  default:
    plan_settle(g, i);
    return;
  }
}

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
  /* one falls a blow: the stronger side wins more blows */
  float p = (float)w->str / (float)(w->str + v->str);
  gs_walker *loser = frnd(g) < p ? v : w;
  loser->str--;
  if (loser->str <= 0) {
    int li = loser == w ? i : j, wi = loser == w ? j : i;
    push_ev(g, GS_EV_FALL, (int)loser->x, (int)loser->z, loser->faction, 0, 0);
    g->fallen_total++;
    kill_walker(g, li);
    g->wk[wi].state = GS_W_IDLE, g->wk[wi].foe = -1, g->wk[wi].timer = 20;
  }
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
  float p = (float)w->str / (float)(w->str + t->pop + 1);
  if (frnd(g) < p) t->pop--;
  else w->str--;
  if (w->str <= 0) {
    push_ev(g, GS_EV_FALL, (int)w->x, (int)w->z, w->faction, 0, 0);
    g->fallen_total++;
    kill_walker(g, i);
    return;
  }
  if (t->pop <= 0) {
    ruin(g, s, 2);
    w->state = GS_W_IDLE, w->foe = -1, w->timer = 0;
    w->x = (float)t->tx + 0.5f, w->z = (float)t->tz + 0.5f;
  }
}

static void move_along(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  int c = path_next(w);
  if (c < 0) return;
  int cx = c % GS_W, cz = c / GS_W;
  if (!walkable(g, cx, cz)) { /* the way flooded: think again */
    w->state = GS_W_IDLE, w->timer = 0, w->path_n = 0;
    return;
  }
  float tx = (float)cx + 0.5f, tz = (float)cz + 0.5f, dx = tx - w->x, dz = tz - w->z, d = sqrtf(dx * dx + dz * dz);
  /* uphill is slower */
  float up = gs_ground(g, cx, cz) - gs_ground(g, imin(GS_W - 1, (int)w->x), imin(GS_W - 1, (int)w->z));
  float sp = SPEED * (up > 0.2f ? 0.7f : 1.0f) * (w->leader ? 0.9f : 1.0f);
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
  int tx = imin(GS_W - 1, imax(0, (int)w->x)), tz = imin(GS_W - 1, imax(0, (int)w->z));
  /* in the water: out to dry land, or drown */
  if (g->w[tz][tx] > 0.25f) {
    if (++w->wet_t > 150) {
      push_ev(g, GS_EV_DROWN, tx, tz, w->faction, w->str, 0);
      g->drowned_total += w->str;
      kill_walker(g, i);
      return;
    }
    if (w->state == GS_W_BATTLE || w->state == GS_W_SIEGE) w->state = GS_W_IDLE;
  } else w->wet_t = 0;
  if (w->state == GS_W_BATTLE) { battle_tick(g, i); return; }
  if (w->state == GS_W_SIEGE) { siege_tick(g, i); return; }
  /* meeting an enemy: a battle */
  int e = nearest_walker(g, i, 0.75f, is_enemy);
  if (e >= 0 && g->wk[e].state != GS_W_BATTLE && g->wk[e].state != GS_W_SIEGE) {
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
    if (dx * dx + dz * dz < 1.6f * 1.6f) { w->state = GS_W_SIEGE, w->timer = 0, w->path_n = 0; return; }
  }
  if (w->state == GS_W_FLAG && g->flag_field_dirty == false && done) w->state = GS_W_IDLE;
  /* a settler passing a good empty spot on its way settles there */
  if (w->state == GS_W_IDLE || done) {
    if (w->timer > 0) { w->timer--; return; }
    if (*budget <= 0) return;
    (*budget)--;
    if ((w->state == GS_W_IDLE || w->state == GS_W_WANDER || w->state == GS_W_SETTLE) && g->mode[w->faction] == GS_MODE_SETTLE && settle_here(g, i)) return;
    decide(g, i);
    /* re-plan now and then even mid-way, so a walker heading for a spot someone else took turns aside */
    w->timer = 0;
  }
  move_along(g, i);
}

void gs_set_mode(gs_world *g, int faction, gs_mode m) {
  if (g->mode[faction] == m) return;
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
  g->flag_set[faction] = true, g->flag_x[faction] = (int16_t)tx, g->flag_z[faction] = (int16_t)tz;
  g->flag_field_dirty = true;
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
static void water(gs_world *g) {
  static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
  /* the outflows, in awake chunks */
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) {
      if (!g->wake[cz][cx]) continue;
      for (int z = cz * GS_CHUNK; z < (cz + 1) * GS_CHUNK; z++)
        for (int x = cx * GS_CHUNK; x < (cx + 1) * GS_CHUNK; x++) {
          float wv = g->w[z][x], s = g->gr[z][x] + wv, *f = g->f[z][x], sum = 0;
          for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], nz = z + DZ[d];
            float sn = (nx < 0 || nz < 0 || nx >= GS_W || nz >= GS_W) ? GS_SEA : g->gr[nz][nx] + g->w[nz][nx];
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
        if (cx + 1 < GS_CHUNKS && !g->wake[cz][cx + 1] && g->f[z0 + k][x1][0] > 1e-5f) g->f[z0 + k][x1][0] = 0, wake(g, cx + 1, cz);
        if (cx > 0 && !g->wake[cz][cx - 1] && g->f[z0 + k][x0][1] > 1e-5f) g->f[z0 + k][x0][1] = 0, wake(g, cx - 1, cz);
        if (cz + 1 < GS_CHUNKS && !g->wake[cz + 1][cx] && g->f[z1][x0 + k][2] > 1e-5f) g->f[z1][x0 + k][2] = 0, wake(g, cx, cz + 1);
        if (cz > 0 && !g->wake[cz - 1][cx] && g->f[z0][x0 + k][3] > 1e-5f) g->f[z0][x0 + k][3] = 0, wake(g, cx, cz - 1);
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
            float v = WATER_K * (GS_SEA - s);
            if (v > 0) in += v;
          }
          float nw = g->w[z][x] + in - out;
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
            g->flag_field_dirty = true;
            g->claims_dirty = true;
            if (wet && g->gr[z][x] >= GS_SEA - 0.01f) push_ev(g, GS_EV_FLOOD, x, z, 0, 0, 0);
            g->land_dirty[cz][cx] = 1; /* the land's wet shading */
          }
        }
      if (moved) g->water_dirty[cz][cx] = 1, g->water_ver++;
      /* still for a second: sleep, its pipes closed */
      if (most < 2e-5f && fl < 2e-4f) {
        if (++g->calm[cz][cx] > GS_TPS) {
          g->wake[cz][cx] = 0;
          for (int z = cz * GS_CHUNK; z < (cz + 1) * GS_CHUNK; z++)
            for (int x = cx * GS_CHUNK; x < (cx + 1) * GS_CHUNK; x++) g->f[z][x][0] = g->f[z][x][1] = g->f[z][x][2] = g->f[z][x][3] = 0, g->vx[z][x] = g->vz[z][x] = 0;
        }
      } else g->calm[cz][cx] = 0;
    }
}

/* ── the tick ─────────────────────────────────────────────────────────── */
void gs_tick(gs_world *g) {
  g->nev = 0;
  g->tick++;
  water(g);
  if (g->flag_field_dirty && (g->tick % 8) == 0) flag_field(g);
  /* settlements: the land under them, their fields, their people */
  if (g->claims_dirty && (g->tick % 6) == 0) {
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive) continue;
      if (!gs_dry(g, s->tx, s->tz)) ruin(g, i, 1);
      else if (!gs_flat(g, s->tx, s->tz) || g->h[s->tz][s->tx] != s->h) ruin(g, i, 0);
    }
    claims(g);
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive) continue;
      int t = gs_tier_of(s->fields);
      if (t != s->tier) {
        push_ev(g, GS_EV_TIER, s->tx, s->tz, i, t, s->tier);
        if (t > s->tier) g->tier_ups++;
        s->tier = (uint8_t)t, s->tier_t = (int32_t)g->tick;
        g->settle_ver++;
      }
    }
  }
  float mana_gain[GS_FACTIONS] = { 0 };
  for (int i = 0; i < g->nst; i++) {
    gs_settle *s = &g->st[i];
    if (!s->alive) continue;
    if (s->siege > 0) { s->siege--; continue; }
    int cap = gs_capacity(s->tier);
    if (s->pop < cap) {
      s->grow += RATE[s->tier] / GS_TPS;
      while (s->grow >= 1) s->grow -= 1, s->pop++;
    }
    if (s->pop > cap) s->pop = (int16_t)cap; /* (a tier lost: the overflow leaves below) */
    if (s->pop >= cap) {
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
    mana_gain[f] = (float)g->pop[f] * MANA_PER_PERSON;
    g->mana[f] = fminf(GS_MANA_MAX, g->mana[f] + mana_gain[f]);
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
