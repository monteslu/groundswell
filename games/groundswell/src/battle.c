/* The last battle (sim.h): the two hosts, their ranks, and the fight between them. No engine calls, deterministic.
 *
 * Each people's bands march to its host, take places in its ranks, and go forward in step. Those in the front rank with
 * an enemy before them strike; as they fall those behind step up. How hard a band strikes is what its god can change:
 * from higher ground (gs_blow), dry-shod, out of the bog, by its own flag. The ranks stand only where the ground is dry:
 * where it is narrow the line is short, and numbers count for less. */
#include "battle.h"
#include "powers.h"
#include "sim_in.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define REACH 1.35f             /* how near an enemy is struck at (tiles) */
#define NEAR_HOST 15.0f         /* a band this near its host's place has a place in the ranks */
#define STRIKE_T 20             /* ticks between two blows */
#define ACROSS 1.02f            /* from a band to the next along a rank, and to the one behind */
#define DEEP 1.12f
#define MOST_WIDE GS_ABREAST
#define ROOMY 13.0f            /* dry ground this broad is room enough for anybody's host; a way this narrow takes from the */
#define NARROW 5.0f            /* bigger one all that its numbers are worth, or so much of it */
#define CRUSH 0.9f
#define BANDS 130             /* both hosts' together, or about that */
#define MUSTER_T (70 * GS_TPS)  /* they wait for each other so long */
#define BLOWS 7500.0f           /* the fight's length: the more, the longer (it is the same however many they are) */

static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
static float dist(float ax, float az, float bx, float bz) { return sqrtf((ax - bx) * (ax - bx) + (az - bz) * (az - bz)); }
static float ground(const gs_world *g, float x, float z) { return g->gr[clampi((int)z, 0, GS_W - 1)][clampi((int)x, 0, GS_W - 1)]; }
static float water(const gs_world *g, float x, float z) { return g->w[clampi((int)z, 0, GS_W - 1)][clampi((int)x, 0, GS_W - 1)]; }
static bool free_tile(const gs_world *g, float x, float z) { return x > 2 && z > 2 && x < GS_W - 2 && z < GS_W - 2 && !g->occ[(int)z][(int)x]; }

/* the flag it planted for this battle: its people stand there */
bool gs_holds(const gs_world *g, int f) {
  return g->phase == GS_CLASH && g->flag_set[f] && g->mode[f] == GS_MODE_FLAG && g->flag_t[f] >= g->rising_t;
}
float gs_blow(const gs_world *g, const gs_walker *a, const gs_walker *b) {
  float up = clampf(ground(g, a->x, a->z) - ground(g, b->x, b->z), -1.5f, 1.5f), k = 1 + GS_HIGH * up;
  if (water(g, a->x, a->z) > 0.2f) k *= 0.3f;
  if (g->mire[clampi((int)a->z, 0, GS_W - 1)][clampi((int)a->x, 0, GS_W - 1)]) k *= 0.5f;
  if (g->phase == GS_CLASH && g->flag_set[a->faction] && g->flag_t[a->faction] >= g->rising_t && dist(a->x, a->z, (float)g->flag_x[a->faction] + 0.5f, (float)g->flag_z[a->faction] + 0.5f) < GS_FLAG_R) k *= GS_FLAG_K;
  if (g->phase == GS_CLASH) k *= g->host[a->faction].press;
  return k;
}

static void toward(float *x, float *z, float tx, float tz, float sp) {
  float dx = tx - *x, dz = tz - *z, d = sqrtf(dx * dx + dz * dz);
  if (d <= sp) *x = tx, *z = tz;
  else *x += dx / d * sp, *z += dz / d * sp;
}

void gsi_battle_begin(gs_world *g) {
  memset(g->host, 0, sizeof g->host);
  g->clash_all = g->pop[0] + g->pop[1];
  for (int f = 0; f < GS_FACTIONS; f++) {
    gs_host *h = &g->host[f];
    float ax = (float)(g->start_x[f] - GS_MID), az = (float)(g->start_z[f] - GS_MID), l = sqrtf(ax * ax + az * az) + 1e-3f;
    h->dx = -ax / l, h->dz = -az / l;
    h->x = GS_MID - h->dx * 4.5f, h->z = GS_MID - h->dz * 4.5f;
  }
  for (int f = 0; f < GS_FACTIONS; f++) g->host[f].room = MOST_WIDE, g->host[f].press = 1;
  for (int f = 0; f < GS_FACTIONS; f++) { /* (a flag planted on the hill as it rose still stands; else they mean to fight) */
    g->order[f] = GS_MODE_SETTLE;
    if (!(g->mode[f] == GS_MODE_FLAG && g->flag_set[f] && g->flag_t[f] >= g->rising_t)) g->mode[f] = GS_MODE_FIGHT;
  }
  for (int i = 0; i < g->nwk; i++) g->wk[i].rank = -1, g->wk[i].foe = g->wk[i].state == GS_W_SIEGE ? -1 : g->wk[i].foe;
}

/* how long till the hosts go for each other (seconds), 0 when they have */
int gs_muster_left(const gs_world *g) {
  int32_t age = (int32_t)g->tick - g->phase_t;
  if (g->phase != GS_CLASH || g->met_t || g->host[0].charge || g->host[1].charge) return 0;
  return (int)((MUSTER_T - age) / GS_TPS) + 1 > 0 ? (int)((MUSTER_T - age) / GS_TPS) + 1 : 0;
}

/* who stands where: a place in the ranks for each band that has come */
typedef struct { float d; int i; } near_t;
static int by_d(const void *a, const void *b) {
  const near_t *p = a, *q = b;
  return p->d < q->d ? -1 : p->d > q->d ? 1 : p->i - q->i;
}
static void ranks(gs_world *g, int f) {
  gs_host *h = &g->host[f];
  static near_t in[GS_MAX_WALKERS];
  static struct { float x, z; int rank; bool took; } at[GS_MAX_WALKERS];
  int n = 0, m = 0, str = 0, con = 0;
  for (int i = 0; i < g->nwk; i++) {
    gs_walker *w = &g->wk[i];
    if (!w->alive || w->faction != f) continue;
    float d = dist(w->x, w->z, h->x, h->z);
    if (d > NEAR_HOST + (w->rank >= 0 ? 9 : 0)) { w->rank = -1; continue; }
    in[n++] = (near_t){ d, i };
    con += w->state == GS_W_BATTLE;
    str += w->str;
  }
  h->n = n, h->str = str, h->contact = con;
  if (!n) return;
  int wide = clampi((n + 2) / 3, 3, MOST_WIDE) | 1;
  /* the places: rank by rank, from the middle out; dry ground first, then whatever there is */
  for (int pass = 0; pass < (con ? 1 : 2) && m < n; pass++)
    for (int r = 0; r < 26 && m < n; r++)
      for (int c = 0; c < wide && m < n; c++) {
        float s = (float)((c + 1) / 2) * (c & 1 ? 1.0f : -1.0f) * ACROSS, b = (float)r * DEEP;
        float x = h->x - h->dx * b - h->dz * s, z = h->z - h->dz * b + h->dx * s;
        if (!free_tile(g, x, z) || (water(g, x, z) >= GS_WET) != (pass == 1)) continue;
        at[m].x = x, at[m].z = z, at[m].rank = r, at[m].took = false, m++;
      }
  /* those in the fight keep the place they fight in; the rest take the nearest, the front rank filled first */
  bool *done = calloc((size_t)g->nwk + 1, 1);
  for (int k = 0; k < n; k++) {
    gs_walker *w = &g->wk[in[k].i];
    if (w->state != GS_W_BATTLE) continue;
    done[in[k].i] = true, w->rank = 0, w->sx = w->x, w->sz = w->z;
    int best = -1;
    float bd = 1.7f * 1.7f;
    for (int q = 0; q < m; q++) {
      float d = (at[q].x - w->x) * (at[q].x - w->x) + (at[q].z - w->z) * (at[q].z - w->z);
      if (!at[q].took && d < bd) bd = d, best = q;
    }
    if (best >= 0) at[best].took = true;
  }
  for (int q = 0; q < m; q++) {
    if (at[q].took) continue;
    int best = -1;
    float bd = 1e9f;
    for (int k = 0; k < n; k++) {
      const gs_walker *w = &g->wk[in[k].i];
      if (done[in[k].i]) continue;
      float d = (at[q].x - w->x) * (at[q].x - w->x) + (at[q].z - w->z) * (at[q].z - w->z);
      if (d < bd) bd = d, best = in[k].i;
    }
    if (best < 0) break;
    done[best] = true;
    g->wk[best].rank = (int16_t)at[q].rank, g->wk[best].sx = at[q].x, g->wk[best].sz = at[q].z;
  }
  for (int k = 0; k < n; k++)
    if (!done[in[k].i]) g->wk[in[k].i].rank = 26, g->wk[in[k].i].sx = h->x - h->dx * 8, g->wk[in[k].i].sz = h->z - h->dz * 8;
  free(done);
  /* bands of a size, so that a host is as strong as its people and no more: little ones join up, the hindmost first, and
   * big ones part */
  float size = fmaxf(2, (float)g->clash_all / BANDS);
  int want = (int)((float)str / size) + 1, left = n;
  if (g->met_t) return;
  if (n > want) {
    qsort(in, (size_t)n, sizeof in[0], by_d);
    for (int k = n - 1; k > 0 && left > want; k--) {
      gs_walker *a = &g->wk[in[k].i];
      if (!a->alive || a->state == GS_W_BATTLE || a->hero || (float)a->str > size * 1.5f) continue;
      int best = -1;
      float bd = 1.8f * 1.8f;
      for (int q = 0; q < k; q++) {
        const gs_walker *c = &g->wk[in[q].i];
        float d = (a->x - c->x) * (a->x - c->x) + (a->z - c->z) * (a->z - c->z);
        if (c->alive && !c->hero && (float)c->str < size * 1.5f && d < bd) bd = d, best = in[q].i;
      }
      if (best < 0) continue;
      g->wk[best].str = (int16_t)(g->wk[best].str + a->str);
      gsi_kill_walker(g, in[k].i), left--;
    }
  }
  for (int k = 0; k < n && left < want; k++) {
    gs_walker *a = &g->wk[in[k].i];
    if (!a->alive || a->hero || (float)a->str < size * 1.7f) continue;
    int half = a->str / 2, q = gs_spawn_walker(g, f, a->x + 0.1f, a->z + 0.1f, half);
    if (q < 0) break;
    g->wk[q].rank = 26, g->wk[q].sx = a->sx, g->wk[q].sz = a->sz, g->wk[q].face = a->face;
    a->str = (int16_t)(a->str - half), left++;
  }
}

/* the hosts' places, once a tick (and their ranks, three times a second) */
void gsi_battle_tick(gs_world *g) {
  int32_t age = (int32_t)g->tick - g->phase_t;
  for (int f = 0; f < GS_FACTIONS; f++)
    if ((g->tick + (uint32_t)f * 10) % 20 == 0) ranks(g, f);
  gs_host *a = &g->host[0], *b = &g->host[1];
  if (!g->met_t && a->contact > 2 && b->contact > 2 && age > 20 * GS_TPS) g->met_t = (int32_t)g->tick;
  bool ready = age > MUSTER_T || (age > 40 * GS_TPS && a->str * 10 > g->pop[0] * 8 && b->str * 10 > g->pop[1] * 8);
  for (int f = 0; f < GS_FACTIONS; f++) {
    gs_host *h = &g->host[f], *e = &g->host[1 - f];
    float ox = e->x, oz = e->z, sp = GS_SPEED * 0.75f;
    int near = -1;
    bool few = e->n < 4 || (g->met_t && !h->contact && !e->contact && (int32_t)g->tick - g->met_t > 4 * GS_TPS); /* (no host of theirs left to meet) */
    if (few) { /* what is left of them, wherever it is */
      float bd = 1e9f;
      for (int i = 0; i < g->nwk; i++)
        if (g->wk[i].alive && g->wk[i].faction != f && dist(g->wk[i].x, g->wk[i].z, h->x, h->z) < bd) bd = dist(g->wk[i].x, g->wk[i].z, h->x, h->z), near = i;
      if (near >= 0) ox = g->wk[near].x, oz = g->wk[near].z;
    }
    /* (both at their flags, apart, the muster over: neither will come to the other, so both go; the battle has no clock) */
    bool apart = gs_holds(g, 1 - f) && age > MUSTER_T && h->contact < 2 && e->contact < 2;
    if (gs_holds(g, f) && !apart) {
      float fx = (float)g->flag_x[f] + 0.5f, fz = (float)g->flag_z[f] + 0.5f;
      if (dist(h->x, h->z, fx, fz) > 14) h->x = fx, h->z = fz;
      else if (h->contact < 3) toward(&h->x, &h->z, fx, fz, sp);
      h->charge = false;
    } else if (ready || g->met_t || g->order[f] == GS_MODE_FIGHT) {
      h->charge = true;
      float d = dist(h->x, h->z, ox, oz);
      if (d > 20) { /* a long way: by dry land, as the ways lie */
        int x = clampi((int)h->x, 1, GS_W - 2), z = clampi((int)h->z, 1, GS_W - 2), bx = x, bz = z, lo = g->flow[f][GS_FLOW_FOE][z][x];
        for (int k = 0; k < 9; k++) {
          int v = g->flow[f][GS_FLOW_FOE][z - 1 + k / 3][x - 1 + k % 3];
          if (v < lo) lo = v, bx = x - 1 + k % 3, bz = z - 1 + k / 3;
        }
        ox = (float)bx + 0.5f, oz = (float)bz + 0.5f;
        if (bx == x && bz == z) ox = e->x, oz = e->z;
        toward(&h->x, &h->z, ox, oz, sp);
      } else if (d > 1.1f && h->contact < 2) toward(&h->x, &h->z, ox, oz, sp);
      else if (d > 1.1f && h->contact < 5) toward(&h->x, &h->z, ox, oz, sp * 0.25f);
    }
    /* which way it faces: where they are */
    float dx = ox - h->x, dz = oz - h->z, l = sqrtf(dx * dx + dz * dz);
    if (l > 1.5f) {
      h->dx += (dx / l - h->dx) * 0.03f, h->dz += (dz / l - h->dz) * 0.03f;
      l = sqrtf(h->dx * h->dx + h->dz * h->dz);
      if (l > 1e-3f) h->dx /= l, h->dz /= l;
    }
  }
  /* how broad the dry ground is where they stand, the narrower of the two hosts' places: the bigger host, with no
   * room there for the rest of it to come round, strikes the softer, till it is no more than the other's match */
  if (g->tick % 15 == 0) {
    for (int f = 0; f < GS_FACTIONS; f++) {
      gs_host *h = &g->host[f];
      float dry = 0;
      for (int r = -1; r < 3; r++)
        for (int c = -MOST_WIDE / 2; c <= MOST_WIDE / 2; c++) {
          float x = h->x - h->dx * (float)r * DEEP - h->dz * (float)c * ACROSS, z = h->z - h->dz * (float)r * DEEP + h->dx * (float)c * ACROSS;
          dry += water(g, x, z) <= 0.2f && x > 2 && z > 2 && x < GS_W - 2 && z < GS_W - 2;
        }
      h->room += (fmaxf(1, dry * 0.25f) - h->room) * 0.2f;
    }
    float room = fminf(a->room, b->room), shut = clampf((ROOMY - room) / (ROOMY - NARROW), 0, 1) * CRUSH;
    for (int f = 0; f < GS_FACTIONS; f++) {
      float n = (float)g->host[f].n, o = (float)g->host[1 - f].n;
      g->host[f].press = n > o && n > room * 1.5f ? powf(fmaxf(o, 1) / n, shut) : 1;
    }
  }
  /* who has the better ground, for all to see */
  if (g->tick % 15 == 0) {
    float s = 0;
    int n = 0;
    for (int i = 0; i < g->nwk; i++) {
      const gs_walker *w = &g->wk[i];
      if (!w->alive || w->state != GS_W_BATTLE || w->faction || w->foe < 0) continue;
      s += ground(g, w->x, w->z) - ground(g, g->wk[w->foe].x, g->wk[w->foe].z), n++;
    }
    if (n) g->high += (s / (float)n - g->high) * 0.25f;
    else if (!g->met_t && a->n && b->n) g->high += (ground(g, a->x, a->z) - ground(g, b->x, b->z) - g->high) * 0.25f;
  }
  /* it ends when there is hardly anybody to stand against the rest (there is no clock on it) */
  for (int f = 0; f < GS_FACTIONS; f++) {
    int me = g->pop[f], o = g->pop[1 - f];
    if (o > 0 && (g->met_t || age > MUSTER_T) && me * 10 < o) {
      g->winner = 1 - f;
      gsi_phase(g, GS_OVER);
      return;
    }
  }
}

static void lose(gs_world *g, int i, int n) {
  gs_walker *w = &g->wk[i];
  if (n <= 0) return;
  if (n > w->str) n = w->str;
  w->str = (int16_t)(w->str - n);
  g->fallen_total += n;
  gsi_event(g, GS_EV_DIE, (int)w->x, (int)w->z, w->faction, i, n);
  if (w->str <= 0) {
    gsi_event(g, GS_EV_FALL, (int)w->x, (int)w->z, w->faction, w->hero, 0);
    gsi_kill_walker(g, i);
  }
}
/* a landbreak opens under them */
void gsi_battle_torn(gs_world *g, const gs_act *a) {
  for (int i = 0; i < g->nwk; i++) {
    gs_walker *w = &g->wk[i];
    float u, v;
    if (!w->alive || dist(w->x, w->z, (float)a->x, (float)a->z) > GS_POWER_R[GS_P_QUAKE]) continue;
    gs_tear(a, w->x, w->z, &u, &v);
    if (fabsf(v) < 1.7f) g->struck[a->f][GS_P_QUAKE] += w->faction != a->f, lose(g, i, 1 + w->str * 2 / 5);
  }
}

/* (dry: nobody wades to get at them, or to a place in the ranks: a way with water beside it is only so wide) */
static void step(gs_world *g, gs_walker *w, float tx, float tz, float sp, bool dry) {
  float dx = tx - w->x, dz = tz - w->z, d = sqrtf(dx * dx + dz * dz);
  if (d < 0.02f) return;
  if (sp > d) sp = d;
  float a = atan2f(dx, dz);
  static const float OFF[5] = { 0, 0.8f, -0.8f, 1.6f, -1.6f };
  dry = dry && water(g, w->x, w->z) <= 0.2f;
  for (int k = 0; k < 5; k++) {
    float x = w->x + sinf(a + OFF[k]) * sp, z = w->z + cosf(a + OFF[k]) * sp;
    if (dry && water(g, x, z) > 0.2f) continue;
    if (k < 4 && !free_tile(g, x, z) && free_tile(g, w->x, w->z)) continue;
    w->x = clampf(x, 1.5f, GS_W - 1.5f), w->z = clampf(z, 1.5f, GS_W - 1.5f);
    break;
  }
}
static void face(gs_walker *w, float want, float k) {
  float diff = want - w->face;
  while (diff > 3.14159265f) diff -= 6.2831853f;
  while (diff < -3.14159265f) diff += 6.2831853f;
  w->face += diff * k;
}

/* a band's tick in the last battle */
void gsi_battle_walker(gs_world *g, int i) {
  gs_walker *w = &g->wk[i];
  gs_host *h = &g->host[w->faction];
  int tx = clampi((int)w->x, 0, GS_W - 1), tz = clampi((int)w->z, 0, GS_W - 1);
  bool wet = g->w[tz][tx] > 0.2f, bog = g->mire[tz][tx] > 0;
  w->wet_t = 0;
  if (g->wood[tz][tx] && w->rank >= 0 && w->rank < 8) g->wood[tz][tx] = 0, g->land_dirty[tz / GS_CHUNK][tx / GS_CHUNK] = 1, g->land_ver++; /* (what grows where a host stands is trodden down) */
  /* a bog has them, or the fire of the mountain */
  if (bog) {
    if (++w->sink >= 90) { w->sink = 1, g->swallowed_total++; lose(g, i, 1 + w->str / 25); if (!w->alive) return; }
  } else w->sink = 0;
  if (g->lava[tz][tx] > 0.04f && g->heat[tz][tx] > 0.25f && (g->tick + (uint32_t)i) % 30 == 0) {
    int n = 1 + w->str / 8;
    g->scorched_total += n;
    lose(g, i, n);
    if (!w->alive) return;
  }
  float sp = GS_SPEED * (wet ? 0.5f : 1) * (bog ? 0.3f : 1) * (w->hero ? 1.3f : 1);
  int e = gsi_nearest_enemy(g, i, w->hero ? 1.7f : REACH);
  if (e >= 0) {
    gs_walker *v = &g->wk[e];
    if (w->state != GS_W_BATTLE) {
      w->state = GS_W_BATTLE, w->path_n = 0, w->timer = (int)(gsi_rnd(g) % STRIKE_T), g->battles++;
      if (gsi_rnd(g) % 4 == 0) gsi_event(g, GS_EV_BATTLE, (int)((w->x + v->x) * 0.5f), (int)((w->z + v->z) * 0.5f), 0, 0, 0);
    }
    w->foe = (int16_t)e;
    face(w, atan2f(v->x - w->x, v->z - w->z), 0.2f);
    float d = dist(w->x, w->z, v->x, v->z);
    if (d > 1.05f) step(g, w, v->x, v->z, sp * 0.5f, true);
    else if (d < 0.8f) step(g, w, w->x * 2 - v->x, w->z * 2 - v->z, sp * 0.3f, true);
    if (++w->timer < STRIKE_T) return;
    w->timer = 0;
    float hit = (float)g->clash_all / BLOWS * (0.6f + 0.4f * fminf(1, (float)w->str / 9.0f)) * gs_blow(g, w, v) * (w->hero ? 4.0f : 1.0f);
    int n = (int)(hit + gsi_frnd(g));
    if (v->hero) n = n > 1 ? n / 2 : n; /* (a champion is hard to bring down) */
    lose(g, e, n);
    return;
  }
  if (w->state == GS_W_BATTLE) w->state = GS_W_IDLE, w->foe = -1;
  w->foe = -1;
  /* nobody to strike: to the fight, if it is theirs to join; else to their place */
  bool few = h->charge && g->met_t && (g->host[1 - w->faction].n < 4 || (!h->contact && !g->host[1 - w->faction].contact)), fight = h->contact > 0 || w->hero || few;
  if (fight && w->rank >= 0 && (w->rank <= (h->str > 2 * g->host[1 - w->faction].str ? 4 : 1) || w->hero || few)) {
    int q = gsi_nearest_enemy(g, i, w->hero ? 30 : few ? 16 : 4.0f);
    if (q >= 0 && (w->hero || few || dist(g->wk[q].x, g->wk[q].z, w->sx, w->sz) < 6)) {
      w->state = GS_W_HUNT;
      face(w, atan2f(g->wk[q].x - w->x, g->wk[q].z - w->z), 0.15f);
      if (few && w->path_i < w->path_n) { gsi_move_along(g, i); return; } /* (going round what was in the way) */
      float d0 = dist(w->x, w->z, g->wk[q].x, g->wk[q].z);
      w->path_n = 0;
      step(g, w, g->wk[q].x, g->wk[q].z, sp, !few && !w->hero);
      /* stuck against a home or a bank: the way round, by the ground, so that no battle stands still for ever */
      if (few && d0 - dist(w->x, w->z, g->wk[q].x, g->wk[q].z) < sp * 0.3f && gsi_flow_path(g, i, GS_FLOW_FOE, 12)) gsi_move_along(g, i);
      return;
    }
  }
  if (w->rank >= 0) {
    float d = dist(w->x, w->z, w->sx, w->sz);
    w->path_n = 0;
    if (d > 0.12f) {
      w->state = GS_W_FLAG;
      face(w, d > 0.7f ? atan2f(w->sx - w->x, w->sz - w->z) : atan2f(h->dx, h->dz), 0.15f);
      step(g, w, w->sx, w->sz, sp * (d > 1.5f ? 1.25f : d > 0.4f ? 1.0f : 0.5f), h->contact > 0);
    } else w->state = GS_W_IDLE, face(w, atan2f(h->dx, h->dz), 0.12f);
    return;
  }
  /* on the way there */
  w->state = GS_W_FLAG;
  if (w->path_i >= w->path_n && !gsi_flow_path(g, i, GS_FLOW_FLAG, 10)) {
    face(w, atan2f(h->x - w->x, h->z - w->z), 0.15f);
    step(g, w, h->x, h->z, sp, false);
    return;
  }
  gsi_move_along(g, i);
}
