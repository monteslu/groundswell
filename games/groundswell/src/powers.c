/* The powers' rules (powers.h): no engine calls, deterministic. */
#include "powers.h"
#include "battle.h"
#include "sim_in.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const GS_POWER_NAME[GS_POWERS] = { "Landbreak", "Mire", "Champion", "Firemount", "Great Tide", "The Call" };
const char *const GS_POWER_SAYS[GS_POWERS] = {
  "the ground tears open and drops",
  "a bog that swallows people and homes",
  "a hero goes out to burn their homes",
  "a mountain of fire, and lava down its sides",
  "the sea rises over all the low land",
  "the last battle comes now",
};
const float GS_POWER_PRICE[GS_POWERS] = { 150, 300, 400, 500, 600, 800 };
const float GS_POWER_R[GS_POWERS] = { 6.8f, 6.4f, 0, 8.4f, 0, 0 };
const int32_t GS_POWER_OMEN[GS_POWERS] = { 3 * GS_TPS, 3 * GS_TPS, 2 * GS_TPS, 4 * GS_TPS, 8 * GS_TPS, 2 * GS_TPS };
/* how long each stays at work, after its omen */
static const int32_t LASTS[GS_POWERS] = { 10 * GS_TPS, GS_MIRE_T, 4 * GS_TPS, GS_MOUNT_T + GS_POUR_T + 50 * GS_TPS, GS_TIDE_RISE + GS_TIDE_HOLD + GS_TIDE_FALL + 20 * GS_TPS, 4 * GS_TPS };

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }
static float hash3(uint32_t s, int x, int z) {
  uint32_t h = s ^ ((uint32_t)x * 73856093u) ^ ((uint32_t)z * 19349663u);
  h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
  return (float)(h & 0xffff) / 65535.0f;
}
int32_t gs_act_age(const gs_world *g, const gs_act *a) { return (int32_t)g->tick - a->t - GS_POWER_OMEN[a->power]; }

/* ── the land moved by a power: as shaping moves it, free, anybody's, the slope rule kept ── */
static int32_t QP[1 << 14];
static void set_pt(gs_world *g, int x, int z, int h, int rubble) {
  bool up = h > g->h[z][x];
  g->h[z][x] = (int8_t)h;
  gsi_mark_land(g, x, z);
  if (up) gsi_shed(g, x, z);
  for (int dz = -1; dz <= 0; dz++)
    for (int dx = -1; dx <= 0; dx++) {
      int tx = x + dx, tz = z + dz;
      g->mire[tz][tx] = 0;
      if (rubble && !g->occ[tz][tx]) g->rock[tz][tx] = (uint8_t)rubble, g->wood[tz][tx] = 0;
    }
}
static void move_pt(gs_world *g, int px, int pz, int h, int rubble) {
  if (gsi_rim(px, pz) || h < GS_HMIN || h > GS_HMAX || h == g->h[pz][px]) return;
  int dir = h > g->h[pz][px] ? 1 : -1, qh = 0, qt = 0;
  set_pt(g, px, pz, h, rubble);
  QP[qt++] = pz * GS_P + px;
  while (qh < qt) {
    int x = QP[qh] % GS_P, z = QP[qh] / GS_P, hv = g->h[z][x];
    qh++;
    for (int dz = -1; dz <= 1; dz++)
      for (int dx = -1; dx <= 1; dx++) {
        int nx = x + dx, nz = z + dz, want;
        if ((!dx && !dz) || gsi_rim(nx, nz)) continue;
        want = g->h[nz][nx];
        if (dir > 0 && want < hv - 1) want = hv - 1;
        if (dir < 0 && want > hv + 1) want = hv + 1;
        if (want == g->h[nz][nx]) continue;
        set_pt(g, nx, nz, want, rubble);
        if (qt < (int)(sizeof QP / sizeof QP[0])) QP[qt++] = nz * GS_P + nx;
      }
  }
}

/* ── casting ─────────────────────────────────────────────────────────── */
static bool at_work(const gs_world *g, int power, int f) {
  for (int i = 0; i < GS_ACTS; i++)
    if (g->act[i].on && g->act[i].power == power && (f < 0 || g->act[i].f == f)) {
      if (power == GS_P_MIRE || power == GS_P_QUAKE) continue; /* (as many as it can pay for) */
      return true;
    }
  return false;
}
int gs_power_test(const gs_world *g, int f, int power, float x, float z) {
  if (power < 0 || power >= GS_POWERS || !(g->allow[f] >> power & 1)) return GS_NO_POWER;
  if (power < 0 || power >= GS_POWERS || g->phase >= GS_OVER || (g->phase == GS_CLASH && power >= GS_P_TIDE)) return GS_NO_TIME;
  if (power == GS_P_CALL && (g->phase != GS_PLAYING || gs_seconds_left(g) < 180 || g->tick < 240 * GS_TPS)) return GS_NO_TIME;
  if (at_work(g, power, power == GS_P_HERO ? f : -1)) return GS_NO_TIME;
  if (power == GS_P_HERO) {
    for (int i = 0; i < g->nwk; i++)
      if (g->wk[i].alive && g->wk[i].hero && g->wk[i].faction == f) return GS_NO_TIME;
    if (g->foe_steps[f] >= GS_FAR && g->phase != GS_CLASH) return GS_NO_WAY;
  }
  bool room = false;
  for (int i = 0; i < GS_ACTS; i++) room = room || !g->act[i].on;
  if (!room) return GS_NO_TIME;
  if (power != GS_P_CALL && g->phase != GS_CLASH && g->settles[1 - f] <= GS_MERCY) return GS_NO_MERCY;
  if (GS_POWER_R[power] > 0 && (x < 18 || z < 18 || x > GS_W - 18 || z > GS_W - 18)) return GS_NO_PLACE;
  if (g->mana[f] < GS_POWER_PRICE[power]) return GS_NO_MANA;
  return 1;
}
int gs_cast(gs_world *g, int f, int power, float x, float z) {
  int r = gs_power_test(g, f, power, x, z);
  if (r <= 0) return r;
  int i = 0;
  while (g->act[i].on) i++;
  gs_act *a = &g->act[i];
  memset(a, 0, sizeof *a);
  a->on = 1, a->power = (uint8_t)power, a->f = (uint8_t)f, a->t = (int32_t)g->tick;
  a->x = (int16_t)lroundf(x), a->z = (int16_t)lroundf(z), a->seed = gsi_rnd(g), a->ang = gsi_frnd(g) * 3.14159265f;
  a->base = g->h[imax(0, imin(GS_P - 1, a->z))][imax(0, imin(GS_P - 1, a->x))];
  g->mana[f] -= GS_POWER_PRICE[power];
  g->cast_t[f][power] = (int32_t)g->tick, g->casts[f][power]++;
  gsi_event(g, GS_EV_CAST, a->x, a->z, power, f, i);
  /* those in its way look up */
  for (int k = 0; k < g->nwk; k++) {
    gs_walker *w = &g->wk[k];
    if (w->alive && !w->hero && w->state != GS_W_BATTLE && w->state != GS_W_SIEGE && gs_threat(g, w->x, w->z) == a) w->state = GS_W_IDLE, w->path_n = 0, w->timer = (int)(gsi_rnd(g) % 40);
  }
  return i + 1;
}
void gs_power_hits(const gs_world *g, int f, int power, float x, float z, int *homes, int *people, int *own) {
  int n = 0, p = 0, o = 0;
  float R = GS_POWER_R[power];
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive) continue;
    if (power == GS_P_TIDE) {
      if (s->h > 1) continue;
    } else {
      float dx = (float)s->tx + 0.5f - x, dz = (float)s->tz + 0.5f - z;
      if (dx * dx + dz * dz > R * R) continue;
    }
    if (s->faction == f) o++;
    else n++, p += s->pop;
  }
  if (g->phase == GS_CLASH) { /* (in the last battle: the people there. own: bands of the caster's) */
    n = p = o = 0;
    for (int i = 0; i < g->nwk; i++) {
      const gs_walker *w = &g->wk[i];
      float dx = w->x - x, dz = w->z - z;
      if (!w->alive || dx * dx + dz * dz > R * R) continue;
      if (w->faction == f) o++;
      else p += w->str;
    }
  }
  *homes = n, *people = p, *own = o;
}
const gs_act *gs_threat(const gs_world *g, float x, float z) {
  if (g->phase >= GS_CLASH) return NULL;
  int tx = imax(0, imin(GS_W - 1, (int)x)), tz = imax(0, imin(GS_W - 1, (int)z));
  for (int i = 0; i < GS_ACTS; i++) {
    const gs_act *a = &g->act[i];
    if (!a->on) continue;
    int32_t age = gs_act_age(g, a);
    if (a->power == GS_P_TIDE) {
      if (age < GS_TIDE_RISE + GS_TIDE_HOLD + GS_TIDE_FALL && g->gr[tz][tx] < GS_TIDE_H + 0.1f) return a;
      continue;
    }
    float R = GS_POWER_R[a->power];
    if (R <= 0 || a->power == GS_P_MIRE ? age > 4 * GS_TPS : age > (a->power == GS_P_MOUNT ? GS_MOUNT_T + GS_POUR_T : GS_QUAKE_T)) continue;
    if (R <= 0) continue;
    if (a->power == GS_P_MOUNT && age > GS_MOUNT_T) R += 3; /* (the lava) */
    float dx = x - (float)a->x, dz = z - (float)a->z;
    if (dx * dx + dz * dz < (R + 1.5f) * (R + 1.5f)) return a;
  }
  return NULL;
}

/* ── the landbreak ───────────────────────────────────────────────────── */
void gs_tear(const gs_act *a, float x, float z, float *along, float *off) {
  float dx = x - (float)a->x, dz = z - (float)a->z, c = cosf(a->ang), s = sinf(a->ang), u = dx * c + dz * s, v = -dx * s + dz * c;
  float p = (float)(a->seed & 255) * 0.11f;
  *along = u;
  *off = v - sinf(u * 0.62f + p) * 1.25f - sinf(u * 1.9f + p * 2.3f) * 0.45f;
}
static void quake_tick(gs_world *g, gs_act *a) {
  int32_t age = gs_act_age(g, a);
  if (age <= 0 || age > GS_QUAKE_T) return;
  const int R = 8;
  float was = (float)(age - 1) / (float)GS_QUAKE_T, now = (float)age / (float)GS_QUAKE_T;
  for (int z = a->z - R; z <= a->z + R; z++)
    for (int x = a->x - R; x <= a->x + R; x++) {
      float u, v, d = sqrtf((float)((x - a->x) * (x - a->x) + (z - a->z) * (z - a->z)));
      gs_tear(a, (float)x, (float)z, &u, &v);
      if (d > GS_POWER_R[GS_P_QUAKE]) continue;
      /* the tear runs out both ways from its middle; what is off it goes after */
      float when = fabsf(u) / 8.0f * 0.62f + fminf(0.25f, fabsf(v) * 0.05f) + 0.10f * hash3(a->seed, x, z);
      if (when < was || when >= now) continue;
      if (x < GS_W && z < GS_W && !g->occ[z][x] && g->w[z][x] < GS_WET) {
        if (hash3(a->seed ^ 3u, x, z) < 0.75f) g->wood[z][x] = 0; /* (its trees go over) */
        if (fabsf(v) < 1.3f) g->rock[z][x] = 1, g->wood[z][x] = 0;
        g->claims_dirty = true, g->land_dirty[z / GS_CHUNK][x / GS_CHUNK] = 1;
      }
      /* a home astride it goes */
      if (x < GS_W && z < GS_W && g->occ[z][x] && fabsf(v) < 1.8f) g->struck[a->f][GS_P_QUAKE]++, gsi_ruin(g, g->occ[z][x] - 1, 2, 0.6f);
      float lim = 1 - d / (GS_POWER_R[GS_P_QUAKE] + 0.5f); /* (shallower at its ends) */
      int h = g->h[z][x], drop = fabsf(v) < 0.9f ? 2 : fabsf(v) < 1.9f ? 1 : 0;
      if (drop > 1 && lim < 0.3f) drop--;
      if (!drop && hash3(a->seed ^ 77u, x, z) < 0.30f) drop = hash3(a->seed ^ 99u, x, z) < 0.6f ? 1 : -1;
      if (!drop || h < 0) continue;
      if (h - drop < 1 && h >= 1) drop = h > 1 ? h - 1 : fabsf(v) < 1.9f && hash3(a->seed ^ 11u, x, z) < 0.5f ? 0 : -1; /* (it stays land, heaved up where it cannot drop) */
      if (!drop) continue;
      move_pt(g, x, z, h - drop, fabsf(v) < 1.4f || hash3(a->seed ^ 5u, x, z) < 0.6f ? 1 : 0);
    }
}

/* ── the mire ────────────────────────────────────────────────────────── */
static void mire_tick(gs_world *g, gs_act *a) {
  int32_t age = gs_act_age(g, a);
  if (age < 0 || age > 3 * GS_TPS || age % 10) return;
  float grown = GS_POWER_R[GS_P_MIRE] * fminf(1, 0.35f + (float)age / (2.5f * GS_TPS));
  int R = 8;
  for (int z = a->z - R; z <= a->z + R; z++)
    for (int x = a->x - R; x <= a->x + R; x++) {
      float dx = (float)x + 0.5f - (float)a->x, dz = (float)z + 0.5f - (float)a->z, d = sqrtf(dx * dx + dz * dz) + (hash3(a->seed, x, z) - 0.5f) * 1.1f;
      if (d > grown || g->w[z][x] >= GS_WET || g->gr[z][x] < 1 || g->rock[z][x] == 2 || g->mire[z][x] || !gs_flat(g, x, z)) continue; /* (it lies level) */
      g->mire[z][x] = (uint8_t)(GS_MIRE_T / GS_TPS);
      g->wood[z][x] = 0;
      g->claims_dirty = true, g->land_dirty[z / GS_CHUNK][x / GS_CHUNK] = 1;
    }
}

/* ── the champion ────────────────────────────────────────────────────── */
static void hero_tick(gs_world *g, gs_act *a) {
  if (gs_act_age(g, a) != 0) return;
  int f = a->f, w = g->leader[f];
  if (w >= 0 && !g->wk[w].alive) w = -1;
  if (w < 0)
    for (int i = 0; i < g->nwk; i++)
      if (g->wk[i].alive && g->wk[i].faction == f && g->wk[i].state != GS_W_BATTLE && g->flow[f][GS_FLOW_FOE][imin(GS_W - 1, (int)g->wk[i].z)][imin(GS_W - 1, (int)g->wk[i].x)] < GS_FAR &&
          g->wk[i].str >= 8 && (w < 0 || g->wk[i].str > g->wk[w].str)) w = i;
  if (w < 0) { /* out of the biggest home that has a way to the rival */
    int best = -1;
    for (int i = 0; i < g->nst; i++)
      if (g->st[i].alive && g->st[i].faction == f && g->flow[f][GS_FLOW_FOE][g->st[i].tz + 1][g->st[i].tx] < GS_FAR && (best < 0 || g->st[i].pop > g->st[best].pop)) best = i;
    if (best >= 0) {
      w = gs_spawn_walker(g, f, (float)g->st[best].tx + 0.5f, (float)g->st[best].tz + 0.5f, g->st[best].pop / 2);
      if (w >= 0) g->st[best].pop = (int16_t)(g->st[best].pop - g->st[best].pop / 2);
    }
  }
  if (w < 0) { g->mana[f] += GS_POWER_PRICE[GS_P_HERO]; return; } /* (nobody to send: paid back) */
  gs_walker *k = &g->wk[w];
  k->hero = 1, k->leader = 0, k->state = GS_W_IDLE, k->path_n = 0, k->timer = 30;
  k->str = (int16_t)imin(70, imax(42, k->str + 14));
  if (g->leader[f] == w) g->leader[f] = -1;
  a->x = (int16_t)k->x, a->z = (int16_t)k->z;
  gsi_event(g, GS_EV_HERO, a->x, a->z, w, f, 0);
}

float gs_river(const gs_act *a, float x, float z) {
  float dx = x - (float)a->x, dz = z - (float)a->z, d = sqrtf(dx * dx + dz * dz), an = atan2f(dz, dx), best = 99;
  for (int i = 0; i < 4; i++) {
    float w = (float)(a->seed & 63) * 0.1f + (float)i * 1.5707963f + (hash3(a->seed, i, 7) - 0.5f) * 0.8f + sinf(d * 0.75f + (float)i * 2) * 0.22f, off = an - w;
    while (off > 3.14159265f) off -= 6.2831853f;
    while (off < -3.14159265f) off += 6.2831853f;
    off = fabsf(off) > 1.5f ? d : d * fabsf(sinf(off));
    if (off < best) best = off;
  }
  return best;
}
/* ── the firemount ───────────────────────────────────────────────────── */
static void mount_tick(gs_world *g, gs_act *a) {
  int32_t age = gs_act_age(g, a);
  if (age > 0 && age <= GS_MOUNT_T && age % 6 == 0) {
    /* the cone, as far up as it has come */
    float p = (float)age / (float)GS_MOUNT_T, top = (float)imax(1, a->base) + 1 + 5.4f * p;
    for (int z = a->z - 10; z <= a->z + 10; z++)
      for (int x = a->x - 10; x <= a->x + 10; x++) {
        float d = sqrtf((float)((x - a->x) * (x - a->x) + (z - a->z) * (z - a->z))), k = top - d * 0.70f + (hash3(a->seed, x, z) - 0.5f) * 0.35f;
        if (d > GS_POWER_R[GS_P_MOUNT] + 0.5f) continue;
        if (d < 0.5f) k = top - 1.0f; /* its crater */
        int h = imin(GS_HMAX, (int)floorf(k));
        if (h > g->h[z][x]) move_pt(g, x, z, h, 2);
      }
  }
  /* the lava wells up in the crater */
  int32_t pour = age - GS_MOUNT_T + 60;
  if (pour > 0 && pour < GS_POUR_T && pour % 4 == 0) {
    float k = 1 - (float)pour / (float)GS_POUR_T;
    for (int q = 0; q < 4; q++) {
      int x = a->x - (q & 1), z = a->z - (q >> 1);
      g->lava[z][x] += 0.036f + 0.050f * fminf(1, k * 2), g->heat[z][x] = 1;
      g->rock[z][x] = 2;
    }
  }
}
/* the lava, fifteen times a second, in the square round each mountain: thick stuff, downhill, the steepest way most */
#define LAVA_R 26
static float NL[GS_W][GS_W], NH[GS_W][GS_W];
static void burn_home(gs_world *g, int i, const gs_act *a) {
  g->struck[a->f][GS_P_MOUNT]++, g->burned_total++;
  gsi_ruin(g, i, 4, 0.3f);
}
/* (on the mountain it keeps to its gullies) */
static float bank(const gs_act *a, int x, int z) {
  float dx = (float)x + 0.5f - (float)a->x, dz = (float)z + 0.5f - (float)a->z, d = sqrtf(dx * dx + dz * dz);
  if (d > 9) return 0;
  return fminf(0.85f, fmaxf(0, gs_river(a, (float)x + 0.5f, (float)z + 0.5f) - 0.55f) * 0.9f) * fminf(1, (9 - d) * 0.5f) * fminf(1, d * 0.5f);
}
static void lava_tick(gs_world *g, gs_act *a) {
  int x0 = imax(2, a->x - LAVA_R), x1 = imin(GS_W - 3, a->x + LAVA_R), z0 = imax(2, a->z - LAVA_R), z1 = imin(GS_W - 3, a->z + LAVA_R);
  if (g->tick % 4 == 0) {
    static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DZ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    for (int z = z0; z <= z1; z++) memset(&NL[z][x0], 0, sizeof(float) * (size_t)(x1 - x0 + 1)), memset(&NH[z][x0], 0, sizeof(float) * (size_t)(x1 - x0 + 1));
    for (int z = z0; z <= z1; z++)
      for (int x = x0; x <= x1; x++) {
        float l = g->lava[z][x], t = g->heat[z][x];
        if (l < 0.08f || t < 0.25f) continue;
        float s = g->gr[z][x] + l, drop[8], sum = 0, steep = 0;
        for (int k = 0; k < 8; k++) {
          int nx = x + DX[k], nz = z + DZ[k];
          drop[k] = 0;
          if (nx < x0 || nz < z0 || nx > x1 || nz > z1) continue;
          float d = (s - g->gr[nz][nx] - g->lava[nz][nx] + (hash3(a->seed, nx, nz) - 0.5f) * 0.30f - bank(a, nx, nz)) * (k < 4 ? 1 : 0.75f) - 0.15f;
          if (d > 0) drop[k] = d * d * d * d, sum += drop[k], steep = fmaxf(steep, d);
        }
        if (sum <= 0) continue;
        /* (on a steep side it runs off thin; on the flat it piles up) */
        float go = fminf(l - 0.06f - 0.20f * fmaxf(0, 1 - steep), steep * 0.20f * (0.35f + 0.65f * t));
        go = fminf(go, l * 0.34f);
        if (go <= 0) continue;
        NL[z][x] -= go;
        for (int k = 0; k < 8; k++)
          if (drop[k] > 0) { float q = go * drop[k] / sum; NL[z + DZ[k]][x + DX[k]] += q, NH[z + DZ[k]][x + DX[k]] += q * t; }
      }
    for (int z = z0; z <= z1; z++)
      for (int x = x0; x <= x1; x++) {
        float l = g->lava[z][x], in = NH[z][x], nl = l + NL[z][x];
        if (nl <= 0 && l <= 0) continue;
        float got = NL[z][x] < 0 ? 0 : NL[z][x];
        (void)got;
        float t = g->heat[z][x];
        if (in > 0) { float q = in; t = fminf(1, (t * l + q) / fmaxf(0.01f, l + q)); }
        bool live = t >= 0.25f;
        t -= nl < 0.16f ? 0.0090f : 0.0052f;
        if (g->w[z][x] > 0.04f && live) { /* the sea, or a pond */
          t -= 0.05f, g->w[z][x] *= 0.9f, gsi_wake(g, x / GS_CHUNK, z / GS_CHUNK);
          if (gsi_rnd(g) % 7 == 0) gsi_event(g, GS_EV_STEAM, x, z, 0, 0, 0);
          if (t < 0.3f && nl > 0.16f && g->gr[z][x] < 1) /* it makes new land there */
            for (int q = 0; q < 4; q++) { int px = x + (q & 1), pz = z + (q >> 1); if (g->h[pz][px] < 1) move_pt(g, px, pz, g->h[pz][px] + 1, 2); }
          if (g->gr[z][x] > GS_SEA) g->w[z][x] = 0;
        }
        if (t < 0) t = 0;
        if (nl > 0.05f && g->rock[z][x] != 2) g->rock[z][x] = 2, g->mire[z][x] = 0, g->claims_dirty = true;
        if (t < 0.25f) { nl -= 0.0035f; if (!g->rock[z][x]) nl = 0; } /* cold: it sinks into the ground it made (or was cleared) */
        if (nl < 0.001f) nl = 0, t = 0;
        g->lava[z][x] = nl, g->heat[z][x] = t;
      }
  }
  if (g->tick % 6) return;
  /* what it sets alight */
  for (int z = z0; z <= z1; z++)
    for (int x = x0; x <= x1; x++) {
      bool hot = g->lava[z][x] > 0.04f && g->heat[z][x] > 0.3f;
      int fl = g->fire[z][x];
      if (hot)
        for (int dz = -1; dz <= 1; dz++)
          for (int dx = -1; dx <= 1; dx++)
            if (g->wood[z + dz][x + dx] && !g->fire[z + dz][x + dx] && g->w[z + dz][x + dx] < GS_WET && gsi_rnd(g) % 12 == 0) g->fire[z + dz][x + dx] = 85;
      if (!fl) continue;
      if (g->w[z][x] >= GS_WET) { g->fire[z][x] = 0; continue; }
      if (fl > 34 && gsi_rnd(g) % 36 == 0) {
        int nx = x + (int)(gsi_rnd(g) % 3) - 1, nz = z + (int)(gsi_rnd(g) % 3) - 1;
        if (g->wood[nz][nx] && !g->fire[nz][nx]) g->fire[nz][nx] = (uint8_t)(fl - 6);
      }
      if (--g->fire[z][x] == 0 && g->wood[z][x]) g->wood[z][x] = 0, g->land_dirty[z / GS_CHUNK][x / GS_CHUNK] = 1, g->settle_ver++;
    }
  for (int i = 0; i < g->nst; i++) {
    gs_settle *s = &g->st[i];
    if (!s->alive || s->tx < x0 + 1 || s->tx > x1 - 1 || s->tz < z0 + 1 || s->tz > z1 - 1) continue;
    int by = 0;
    for (int dz = -1; dz <= 1; dz++)
      for (int dx = -1; dx <= 1; dx++)
        if (g->lava[s->tz + dz][s->tx + dx] > 0.06f && g->heat[s->tz + dz][s->tx + dx] > 0.3f) by = dx || dz ? imax(by, 1) : 3;
    if (by) s->burn = (int16_t)(s->burn + 6 * by);
    if (s->burn > 180) burn_home(g, i, a);
  }
}

/* ── the tide ──────────────────────────────────────────────────────────
 * The sea draws back; then a wave comes in out of the deep, a tile after a tile, over the shallows, up the shore and
 * across all the land it can reach that lies under the tide's height (ground raised in its way stops it); the sea stands
 * there a while, and drains. */
#define BORE_T 8 /* ticks the wave takes to cross a tile */
static uint8_t WAS_DRY[GS_W][GS_W];
static float ease(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
static void tide_tick(gs_world *g, gs_act *a) {
  int32_t age = gs_act_age(g, a);
  const int32_t full = GS_TIDE_RISE + GS_TIDE_HOLD;
  if (age == -GS_POWER_OMEN[GS_P_TIDE] + 1 || age == 0)
    for (int z = 0; z < GS_W; z++)
      for (int x = 0; x < GS_W; x++) WAS_DRY[z][x] = g->w[z][x] < GS_WET, g->bore[z][x] = age == 0 && !WAS_DRY[z][x] && g->gr[z][x] <= -2.2f;
  if (age < 0) { /* it draws back first */
    g->sea = GS_SEA - 0.22f * ease(1 + (float)age / (float)GS_POWER_OMEN[GS_P_TIDE]);
    return;
  }
  g->sea = age < full ? GS_SEA - 0.22f + (GS_TIDE_H - GS_SEA + 0.22f) * ease((float)age / 90.0f) : GS_SEA + (GS_TIDE_H - GS_SEA) * (1 - ease((float)(age - full) / GS_TIDE_FALL));
  if (age < full && age % BORE_T == 0) { /* the wave goes on a tile */
    for (int z = 1; z < GS_W - 1; z++)
      for (int x = 1; x < GS_W - 1; x++) {
        if (g->bore[z][x] || g->gr[z][x] > GS_TIDE_H - 0.06f) continue;
        for (int k = 0; k < 4; k++) {
          int b = g->bore[z + (k == 0) - (k == 1)][x + (k == 2) - (k == 3)];
          if (b && b <= age) { g->bore[z][x] = (uint16_t)(age + 1); break; }
        }
      }
  }
  /* a home it takes is wreckage over its fields, till they are cleared (or the ground is shaped) */
  if (age > 0 && age < full && age % 6 == 0)
    for (int i = 0; i < g->nst; i++) {
      const gs_settle *s = &g->st[i];
      if (!s->alive || gs_dry(g, s->tx, s->tz)) continue;
      if (s->faction != a->f) g->struck[a->f][GS_P_TIDE]++;
      for (int dz = -2; dz <= 2; dz++)
        for (int dx = -2; dx <= 2; dx++)
          if (g->w[s->tz + dz][s->tx + dx] >= GS_WET && g->gr[s->tz + dz][s->tx + dx] >= 1 && hash3(a->seed, s->tx + dx, s->tz + dz) < 0.8f) g->rock[s->tz + dz][s->tx + dx] = 1, g->wood[s->tz + dz][s->tx + dx] = 0;
      g->claims_dirty = true, g->land_dirty[s->tz / GS_CHUNK][s->tx / GS_CHUNK] = 1;
    }
  /* the low homes empty by ones and twos as they see it come */
  if (age % 20 == 0 && age <= GS_TIDE_RISE / 2)
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive || s->h > 1 || s->pop < 4 || gsi_rnd(g) % 5) continue;
      int out = s->pop / 2;
      if (gs_spawn_walker(g, s->faction, (float)s->tx + 0.5f, (float)s->tz + 0.5f, out) >= 0) s->pop = (int16_t)(s->pop - out);
    }
}
/* the sea's water, where the wave has been: the rest as it was drawn back */
static void sea_tick(gs_world *g) {
  bool tide = false;
  int32_t age = 0;
  for (int i = 0; i < GS_ACTS; i++)
    if (g->act[i].on && g->act[i].power == GS_P_TIDE) tide = true, age = gs_act_age(g, &g->act[i]);
  if (!tide) g->sea = GS_SEA;
  if (!tide && g->sea_was == GS_SEA) return;
  float was = g->sea_was, now = g->sea;
  for (int cz = 0; cz < GS_CHUNKS; cz++)
    for (int cx = 0; cx < GS_CHUNKS; cx++) gsi_wake(g, cx, cz);
  bool in = age >= 0 && age < GS_TIDE_RISE + GS_TIDE_HOLD, out = age >= GS_TIDE_RISE + GS_TIDE_HOLD;
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) {
      float w = g->w[z][x], gr = g->gr[z][x], s = gr + w;
      if (in) {
        if (g->bore[z][x]) g->w[z][x] = now > gr ? now - gr : 0;
        else if (WAS_DRY[z][x]) { if (gr < GS_TIDE_H) g->w[z][x] = 0; }
        else if (s < GS_SEA + 0.4f) g->w[z][x] = GS_SEA - 0.22f > gr ? GS_SEA - 0.22f - gr : 0.02f;
      } else if (w > 0.005f && s > was - 0.10f && s < was + 0.14f) g->w[z][x] = now > gr ? now - gr : 0;
      else if (out && w > 0 && WAS_DRY[z][x] && s > now) g->w[z][x] = w * 0.985f - 0.0005f > 0 ? w * 0.985f - 0.0005f : 0;
    }
  g->sea_was = now;
}

/* ── all of it ───────────────────────────────────────────────────────── */
void gs_powers_tick(gs_world *g) {
  bool mount = false;
  for (int i = 0; i < GS_ACTS; i++) {
    gs_act *a = &g->act[i];
    if (!a->on) continue;
    int32_t age = gs_act_age(g, a);
    if (age == 0) gsi_event(g, GS_EV_STRIKE, a->x, a->z, a->power, a->f, i);
    if (g->phase == GS_CLASH && a->power == GS_P_QUAKE && age == GS_QUAKE_T / 2) gsi_battle_torn(g, a);
    if (g->phase >= GS_OVER && a->power != GS_P_TIDE) { a->on = a->power == GS_P_MOUNT && age < LASTS[a->power]; if (!a->on) continue; }
    switch (a->power) {
    case GS_P_QUAKE: quake_tick(g, a); break;
    case GS_P_MIRE: mire_tick(g, a); break;
    case GS_P_HERO: hero_tick(g, a); break;
    case GS_P_MOUNT: mount_tick(g, a), lava_tick(g, a), mount = true; break;
    case GS_P_TIDE: tide_tick(g, a); break;
    case GS_P_CALL:
      if (age == 0 && g->phase == GS_PLAYING) g->rise_s = (int32_t)(g->tick / GS_TPS) + 60;
      break;
    default: break;
    }
    if (age > LASTS[a->power]) a->on = 0;
  }
  sea_tick(g);
  if (!mount && g->tick % 60 == 0 && g->burned_total) memset(g->fire, 0, sizeof g->fire);
  /* bogs dry, a few rows a tick */
  int z0 = (int)(g->tick * 4 % GS_W);
  for (int z = z0; z < z0 + 4; z++)
    for (int x = 0; x < GS_W; x++)
      if (g->mire[z][x] && --g->mire[z][x] == 0) g->claims_dirty = true, g->land_dirty[z / GS_CHUNK][x / GS_CHUNK] = 1;
  /* homes in one go under, slowly */
  for (int i = 0; i < g->nst; i++) {
    gs_settle *s = &g->st[i];
    if (!s->alive) continue;
    if (g->mire[s->tz][s->tx]) {
      if (++s->sink > 10 * GS_TPS) {
        g->swallowed_total += s->pop / 2;
        g->struck[1 - s->faction][GS_P_MIRE]++;
        gsi_ruin(g, i, 3, 0.35f);
      }
    } else if (s->sink > 0) s->sink = (int16_t)imax(0, s->sink - 3);
    if (s->burn > 0 && g->tick % 3 == 0) s->burn--;
  }
}
