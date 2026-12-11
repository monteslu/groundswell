/* The rival god and the bots (god.h). */
#include "god.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const GS_LEVEL_NAME[GS_LEVELS] = { "Gentle", "Fair", "Fierce" };
const char *const GS_LEVEL_SAYS[GS_LEVELS] = { "slow, and slow to anger", "your equal", "quick, and after your land" };
const char *const GS_INTENT_SAYS[GS_INTENTS] = { "resting", "making fields", "making room", "bridging the sea", "gathering its mana", "calling its people together", "at war", "defending its homes", "watching" };

/* a level's hand: tiles a second, ticks between two presses, ticks it rests after a project, how many places it looks
 * at before it picks one; then the seconds at which it thinks of the sea and of war, how much stronger it wants to be,
 * and how long it fights and keeps the peace (seconds) */
static const struct { float speed; int press, rest, look, bridge, war; float odds; int fight, peace; bool rallies; } GOD[GS_LEVELS + 1] = {
  [GS_GENTLE] = { 8, 26, 320, 2, 480, 660, 1.4f, 45, 160, false },
  [GS_FAIR] = { 8, 21, 180, 4, 365, 510, 1.2f, 65, 120, true },
  [GS_FIERCE] = { 20, 6, 10, 14, 330, 420, 1.15f, 90, 60, true },
  [GS_NEWCOMER] = { 8, 12, 60, 3, 0, 0, 1, 60, 60, false },
};

static uint32_t rnd(gs_god *d) {
  uint32_t x = d->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return d->rng = x;
}
static int imin(int a, int b) { return a < b ? a : b; }

void gs_god_init(gs_god *d, const gs_world *g, int faction, gs_level level) {
  memset(d, 0, sizeof *d);
  d->f = faction, d->level = level, d->rng = g->seed * 747796405u + 2891336453u * (uint32_t)(faction + 1);
  if (!d->rng) d->rng = 7;
  d->x = d->px = (float)g->start_x[faction] + 3, d->z = d->pz = (float)g->start_z[faction] + 1;
  d->want_mode = -1, d->rest_until = GOD[level].rest;
  for (int i = 0; i < GS_MAX_SETTLE; i++) d->tried[i] = -100000;
}

/* a home of its own with ground still to level: the one that gains most for its price, of those looked at */
static bool pick_home(gs_god *d, const gs_world *g) {
  int mine[GS_MAX_SETTLE], n = 0;
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].faction == d->f && g->st[i].fields < 24 && (int32_t)g->tick - d->tried[i] > 40 * GS_TPS) mine[n++] = i;
  if (!n) return false;
  int best = -1;
  float bs = -1e9f;
  for (int k = 0; k < GOD[d->level].look; k++) {
    int i = mine[rnd(d) % (uint32_t)n];
    const gs_settle *s = &g->st[i];
    int px, pz, dir, off = 0;
    if (!gs_level_next(g, d->f, s->tx, s->tz, 2, s->h, false, d->x, d->z, &px, &pz, &dir, NULL)) { d->tried[i] = (int32_t)g->tick; continue; }
    for (int z = s->tz - 2; z <= s->tz + 3; z++)
      for (int x = s->tx - 2; x <= s->tx + 3; x++)
        if (x >= 0 && z >= 0 && x < GS_W && z < GS_W) off += abs(g->h[z][x] - s->h) + g->wood[z][x];
    float far = fabsf((float)s->tx - d->x) + fabsf((float)s->tz - d->z);
    float sc = -(float)off - far * 0.5f;
    if (sc > bs) bs = sc, best = i;
  }
  if (best < 0) return false;
  d->proj = 1, d->tx = g->st[best].tx, d->tz = g->st[best].tz, d->r = 2, d->h = g->st[best].h;
  d->tried[best] = (int32_t)g->tick;
  return true;
}
/* new ground near its homes for its people to settle: somewhere nearly level, in reach, five tiles square */
static bool pick_room(gs_god *d, const gs_world *g) {
  int mine[GS_MAX_SETTLE], n = 0;
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].faction == d->f) mine[n++] = i;
  if (!n) return false;
  float bs = 1e9f;
  bool got = false;
  for (int k = 0; k < GOD[d->level].look * 4; k++) {
    const gs_settle *s = &g->st[mine[rnd(d) % (uint32_t)n]];
    float a = (float)(rnd(d) % 628) * 0.01f, r = 4.5f + (float)(rnd(d) % 60) * 0.1f;
    int tx = s->tx + (int)lroundf(cosf(a) * r), tz = s->tz + (int)lroundf(sinf(a) * r);
    if (tx < 6 || tz < 6 || tx > GS_W - 7 || tz > GS_W - 7 || !gs_reach(g, d->f, tx, tz)) continue;
    bool taken = false;
    for (int z = tz - 3; z <= tz + 3 && !taken; z++)
      for (int x = tx - 3; x <= tx + 3; x++)
        if (g->occ[z][x] || (g->claim[z][x] && abs(x - tx) <= 2 && abs(z - tz) <= 2)) { taken = true; break; }
    if (taken) continue;
    int sum = 0;
    for (int z = tz - 2; z <= tz + 3; z++)
      for (int x = tx - 2; x <= tx + 3; x++) sum += g->h[z][x];
    int h = (int)lroundf((float)sum / 36.0f), off = 0;
    if (h < 1) h = 1;
    for (int z = tz - 2; z <= tz + 3; z++)
      for (int x = tx - 2; x <= tx + 3; x++) off += abs(g->h[z][x] - h) * (g->h[z][x] < 1 ? 3 : 1) + g->wood[z][x];
    if (!off) continue; /* level already: its people will find it */
    float far = fabsf((float)tx - d->x) + fabsf((float)tz - d->z), sc = (float)off + far * 0.4f;
    if (off < 46 && sc < bs) bs = sc, got = true, d->tx = tx, d->tz = tz, d->h = h;
  }
  if (got) d->proj = 2, d->r = 2;
  return got;
}
/* the next step of a bridge toward the other people: the first ground under the sea on the line between the two
 * peoples' nearest homes, if it is in reach */
static bool pick_bridge(gs_god *d, const gs_world *g) {
  int a = -1, b = -1, bd = 1 << 30;
  for (int i = 0; i < g->nst; i++) {
    if (!g->st[i].alive || g->st[i].faction != d->f) continue;
    for (int j = 0; j < g->nst; j++) {
      if (!g->st[j].alive || g->st[j].faction == d->f) continue;
      int dx = g->st[i].tx - g->st[j].tx, dz = g->st[i].tz - g->st[j].tz, dd = dx * dx + dz * dz;
      if (dd < bd) bd = dd, a = i, b = j;
    }
  }
  if (a < 0) return false;
  float ax = (float)g->st[a].tx, az = (float)g->st[a].tz, dx = (float)g->st[b].tx - ax, dz = (float)g->st[b].tz - az, l = sqrtf(dx * dx + dz * dz);
  if (l < 1) return false;
  for (float t = 1; t < l; t += 0.5f) {
    int x = (int)(ax + dx / l * t), z = (int)(az + dz / l * t);
    if (x < 3 || z < 3 || x > GS_W - 4 || z > GS_W - 4) return false;
    if (gs_dry(g, x, z) && g->h[z][x] >= 1) continue;
    x = (int)(ax + dx / l * (t + 1)), z = (int)(az + dz / l * (t + 1));
    if (!gs_reach(g, d->f, x, z)) return false;
    d->proj = 3, d->tx = x, d->tz = z, d->r = 1, d->h = 1;
    return true;
  }
  return false;
}

/* the follower mode and the flag, once a second */
static void think(gs_god *d, const gs_world *g) {
  int sec = (int)(g->tick / GS_TPS), f = d->f, o = 1 - f;
  if (d->level == GS_NEWCOMER) {
    /* the hints, and nothing else */
    if (d->hint == GS_HINT_FLAG && !g->flag_set[f]) d->want_flag = 1, d->fx = (int)d->x, d->fz = (int)d->z;
    if ((d->hint == GS_HINT_SETTLE) && g->mode[f] != GS_MODE_SETTLE) d->want_mode = GS_MODE_SETTLE;
    if (d->hint == GS_HINT_FIGHT && g->mode[f] != GS_MODE_FIGHT) d->want_mode = GS_MODE_FIGHT;
    return;
  }
  /* the enemy at its doors */
  int near = 0;
  for (int i = 0; i < g->nwk; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive || w->faction != o) continue;
    int x = imin(GS_W - 1, (int)w->x), z = imin(GS_W - 1, (int)w->z);
    if (g->reach[f][z][x] >= 190) near += w->str;
  }
  bool met = g->foe_steps[f] < GS_FAR;
  if (d->war == 0) {
    if (met && near >= 6 && d->level >= GS_FAIR && sec > d->war_t + 15) { /* defend */
      d->war = 3, d->war_t = sec, d->want_mode = GS_MODE_FIGHT;
    } else if (met && sec >= GOD[d->level].war && sec > d->war_t + GOD[d->level].peace && (float)g->pop[f] >= (float)g->pop[o] * GOD[d->level].odds) {
      d->war_t = sec;
      if (GOD[d->level].rallies) {
        /* its people meet at the home of theirs nearest the enemy, then strike together */
        int best = -1, bd = GS_FAR;
        for (int i = 0; i < g->nst; i++)
          if (g->st[i].alive && g->st[i].faction == f && g->flow[f][GS_FLOW_FOE][g->st[i].tz][g->st[i].tx] < bd) bd = g->flow[f][GS_FLOW_FOE][g->st[i].tz][g->st[i].tx], best = i;
        if (best >= 0) d->want_flag = 1, d->fx = g->st[best].tx, d->fz = g->st[best].tz + 1, d->war = 1;
      }
      if (d->war == 0) d->war = 2, d->want_mode = GS_MODE_FIGHT;
    }
  } else if (d->war == 1) {
    if (sec > d->war_t + 35) d->war = 2, d->war_t = sec, d->want_mode = GS_MODE_FIGHT;
  } else {
    bool over = sec > d->war_t + (d->war == 3 ? 25 : GOD[d->level].fight) || (float)g->pop[f] < (float)g->pop[o] * 0.6f;
    /* winning: no reason to stop */
    if (d->war == 2 && (float)g->pop[f] > (float)g->pop[o] * 1.3f) over = false;
    if (over) d->war = 0, d->war_t = sec, d->want_mode = GS_MODE_SETTLE;
  }
}

bool gs_god_plan(gs_god *d, const gs_world *g, float hx, float hz, gs_order *o) {
  memset(o, 0, sizeof *o);
  if (g->phase >= GS_CLASH || !g->pop[d->f]) { d->intent = GS_INTENT_WATCH, d->proj = 0; return false; }
  int32_t t = (int32_t)g->tick;
  if (t >= d->think_t) d->think_t = t + GS_TPS, think(d, g);
  if (d->want_flag) { o->kind = GS_DO_FLAG, o->fx = d->fx, o->fz = d->fz; return true; }
  if (d->want_mode >= 0 && (int)g->mode[d->f] != d->want_mode) { o->kind = GS_DO_MODE, o->mode = (gs_mode)d->want_mode; return true; }
  d->want_mode = -1;
  gs_intent calm = d->war == 1 ? GS_INTENT_RALLY : d->war == 2 ? GS_INTENT_WAR : d->war == 3 ? GS_INTENT_DEFEND : GS_INTENT_REST;
  if (t < d->rest_until) { d->intent = calm; return false; }
  if (!d->proj) {
    bool sea = d->level == GS_NEWCOMER ? d->hint == GS_HINT_BRIDGE || (d->bridged && g->foe_steps[d->f] >= GS_FAR) : t > GOD[d->level].bridge * GS_TPS && g->foe_steps[d->f] >= GS_FAR;
    bool room = g->full[d->f] * 3 >= g->settles[d->f];
    if (d->level == GS_NEWCOMER) room = d->hint == GS_HINT_ROOM || d->hint == GS_HINT_FEW || (room && d->hint >= GS_HINT_BRIDGE);
    bool got = false;
    if (sea && d->done % 3 != 2) got = pick_bridge(d, g);
    if (!got && room && d->done % 2 == 0) got = pick_room(d, g);
    if (!got) got = pick_home(d, g);
    if (!got && (d->level != GS_NEWCOMER || d->hint >= GS_HINT_ROOM || d->hint == GS_HINT_NONE)) got = pick_room(d, g);
    if (!got) { d->done++, d->rest_until = t + 90, d->intent = calm; return false; }
    d->proj_t = t;
  }
  int dir = 0;
  if (t - d->proj_t > 45 * GS_TPS || !gs_level_next(g, d->f, d->tx, d->tz, d->r, d->h, d->proj == 3, hx, hz, &o->px, &o->pz, &dir, NULL)) {
    /* done, or as done as it can be */
    if (d->proj == 3) d->bridged++;
    d->proj = 0, d->done++, d->rest_until = t + (d->bridged && g->foe_steps[d->f] >= GS_FAR ? GOD[d->level].rest / 3 : GOD[d->level].rest);
    return false;
  }
  float cost;
  gs_shape_test(g, d->f, o->px, o->pz, dir, &cost);
  if (g->mana[d->f] < cost + 2) { d->intent = GS_INTENT_SAVE, d->rest_until = t + 100; return false; } /* (while it fills again) */
  d->intent = d->war ? calm : d->proj == 1 ? GS_INTENT_LEVEL : d->proj == 2 ? GS_INTENT_ROOM : GS_INTENT_BRIDGE;
  o->kind = GS_DO_SHAPE, o->dir = dir;
  return true;
}

void gs_god_tick(gs_god *d, gs_world *g) {
  d->px = d->x, d->pz = d->z;
  if (d->shaping_t > 0 && --d->shaping_t == 0) d->shaping = 0;
  static const gs_order none;
  gs_order o = none;
  if (d->rest_until > (int32_t)g->tick && (g->tick % 10)) return; /* (a resting hand thinks now and then) */
  if (!gs_god_plan(d, g, d->x, d->z, &o)) return;
  if (o.kind == GS_DO_MODE) { gs_set_mode(g, d->f, o.mode); d->want_mode = -1; return; }
  if (o.kind == GS_DO_FLAG) {
    gs_set_flag(g, d->f, o.fx, o.fz), gs_set_mode(g, d->f, GS_MODE_FLAG);
    d->want_flag = 0;
    return;
  }
  float dx = (float)o.px - d->x, dz = (float)o.pz - d->z, l = sqrtf(dx * dx + dz * dz), sp = GOD[d->level].speed / GS_TPS;
  if (l > 0.3f) {
    if (sp > l) sp = l;
    d->x += dx / l * sp, d->z += dz / l * sp;
    return;
  }
  if (d->press > 0) { d->press--; return; }
  if (gs_shape(g, d->f, o.px, o.pz, o.dir, false) > 0) d->shaping = o.dir ? o.dir : 1, d->shaping_t = 24;
  d->press = GOD[d->level].press;
}

/* ── the hints ───────────────────────────────────────────────────────── */
gs_hint gs_hints_next(gs_hints *h, const gs_world *g) {
  int32_t t = (int32_t)g->tick;
  int sec = (t - h->t) / GS_TPS;
#define NEXT(n) do { h->stage = (n), h->t = t; } while (0)
  if (g->phase == GS_OVER) return GS_HINT_NONE;
  if (g->phase == GS_CLASH) return GS_HINT_CLASH;
  if (g->phase == GS_RISING) return GS_HINT_OMEN;
  if (g->phase == GS_OMEN && t - g->phase_t < 20 * GS_TPS) return GS_HINT_OMEN;
  bool met = g->foe_steps[0] < GS_FAR, room = g->settles[0] > 2 && g->full[0] * 2 >= g->settles[0];
  switch (h->stage) {
  case 0: /* the first thing: the land moves */
    if (g->shaped_by[0] >= 3) NEXT(1);
    return GS_HINT_SHAPE;
  case 1: { /* fields make homes */
    int big = 0;
    for (int tier = 3; tier <= GS_TIERS; tier++) big += g->tiers[0][tier];
    if ((big >= 2 && sec > 25) || sec > 110) NEXT(2);
    return GS_HINT_FLATTEN;
  }
  case 2: /* the flag */
    if (g->flag_set[0]) NEXT(3);
    else if (sec > 45) NEXT(4);
    return GS_HINT_FLAG;
  case 3:
    if (g->mode[0] == GS_MODE_SETTLE) NEXT(4);
    if (sec < 14) return GS_HINT_NONE; /* (they walk to it) */
    return GS_HINT_SETTLE;
  default: break;
  }
  /* from here on: what is wrong, or what is next */
  if (met && g->mode[0] == GS_MODE_FIGHT) {
    if (!h->fight_t) h->fight_t = t;
    /* a war that is going badly, or that has gone on too long */
    if ((float)g->pop[0] < (float)g->pop[1] * 0.7f) return GS_HINT_SETTLE;
    return GS_HINT_NONE;
  }
  h->fight_t = 0;
  if (g->mode[0] != GS_MODE_SETTLE && g->mode[0] != GS_MODE_GATHER && !met && t > 300 * GS_TPS) return GS_HINT_SETTLE;
  if (GS_MATCH && met && g->pop[0] > 60 && (float)g->pop[0] > (float)g->pop[1] * 1.25f) return GS_HINT_FIGHT;
  if (room) return GS_HINT_ROOM;
  if (!GS_MATCH) return GS_HINT_NONE;
  if (!met && t > 260 * GS_TPS) return GS_HINT_BRIDGE;
  if ((float)g->pop[0] < (float)g->pop[1] * 0.85f) return GS_HINT_FEW;
  return GS_HINT_NONE;
}
