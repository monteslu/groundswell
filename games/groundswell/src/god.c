/* The rival god and the bots (god.h). */
#include "god.h"
#include "battle.h"
#include "powers.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const GS_LEVEL_NAME[GS_LEVELS] = { "Gentle", "Fair", "Fierce" };
const char *const GS_LEVEL_SAYS[GS_LEVELS] = { "slow, and slow to anger", "your equal", "quick, and after your land" };
const char *const GS_INTENT_SAYS[GS_INTENTS] = { "resting", "making fields", "making room", "bridging the sea", "gathering its mana", "calling its people together", "at war", "defending its homes", "watching", "gathering a power" };

/* a level's hand: tiles a second, ticks between two presses, ticks it rests after a project, how many places it looks
 * at before it picks one; then the seconds at which it thinks of the sea and of war, how much stronger it wants to be,
 * and how long it fights and keeps the peace (seconds) */
static const struct { float speed; int press, rest, look, bridge, war; float odds; int fight, peace; bool rallies; } GOD[GS_HANDS] = {
  [GS_GENTLE] = { 8, 25, 300, 2, 460, 560, 1.25f, 58, 140, false },
  [GS_FAIR] = { 8, 19, 120, 5, 365, 510, 1.2f, 65, 120, true },
  [GS_FIERCE] = { 26, 5, 4, 20, 395, 530, 1.3f, 85, 55, true },
  [GS_NEWCOMER] = { 8, 12, 60, 3, 0, 0, 1, 60, 60, false },
  [GS_SKILLED] = { 12, 10, 60, 6, 340, 460, 1.2f, 75, 80, true },
};

/* a level's last battle */
static const gs_fight FIGHT[GS_HANDS] = {
  [GS_GENTLE] = { 480, 0.4f, 1, false, false },
  [GS_FAIR] = { 400, 0.65f, 1, false, true },
  [GS_FIERCE] = { 50, 1.4f, 3, true, true },
  [GS_NEWCOMER] = { 240, 1.0f, 2, true, false },
  [GS_SKILLED] = { 62, 1.3f, 3, true, true },
};

/* a level's powers: which, from when (seconds), how long between, how long its hand gathers one over the place (ticks:
 * the player's warning), and how much of what its people give it puts by for one it wants (a share of a hundred) */
static const struct { uint8_t has; int from, gap, gather, thrift; } ARTS[GS_HANDS] = {
  [GS_GENTLE] = { 1 << GS_P_QUAKE | 1 << GS_P_MIRE, 510, 110, 7 * GS_TPS, 0 },
  [GS_FAIR] = { 1 << GS_P_QUAKE | 1 << GS_P_MIRE | 1 << GS_P_HERO | 1 << GS_P_MOUNT, 430, 85, 5 * GS_TPS, 40 }, /* (sooner again than the gentle one: a player who plays well is answered) */
  [GS_FIERCE] = { 0x3f, 350, 25, 4 * GS_TPS, 60 },
  [GS_NEWCOMER] = { 0x3f, 0, 30, 1 * GS_TPS, 60 },
  [GS_SKILLED] = { 0x3f, 330, 90, 1 * GS_TPS, 60 },
};
/* a level's Call: from when (seconds) it calls the last battle if it is the stronger, how much stronger it wants to be,
 * and when it calls it whatever the odds, so that a match ends (0: the hints decide, the newcomer's) */
static const struct { int from; float odds; int patience; } CALLS[GS_HANDS] = {
  [GS_GENTLE] = { 960, 2.0f, 1140 },
  [GS_FAIR] = { 540, 1.3f, 1020 },
  [GS_FIERCE] = { 420, 1.2f, 900 },
  [GS_NEWCOMER] = { 0, 0, 0 },
  [GS_SKILLED] = { 720, 1.7f, 1200 },
};
float gs_god_gathers(const gs_god *d) { return d->pw < 0 || d->pw_t <= 0 ? 0 : fminf(1, (float)d->pw_t / (float)d->m.gather); }

static uint32_t rnd(gs_god *d) {
  uint32_t x = d->rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return d->rng = x;
}
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

void gs_god_init(gs_god *d, const gs_world *g, int faction, gs_level level) {
  memset(d, 0, sizeof *d);
  d->m = (gs_manner){ .speed = GOD[level].speed, .press = GOD[level].press, .rest = GOD[level].rest, .look = GOD[level].look, .bridge = GOD[level].bridge, .war = GOD[level].war, .odds = GOD[level].odds,
                      .fight = GOD[level].fight, .peace = GOD[level].peace, .rallies = GOD[level].rallies, .has = ARTS[level].has, .from = ARTS[level].from, .gap = ARTS[level].gap, .gather = ARTS[level].gather,
                      .thrift = ARTS[level].thrift, .call_from = CALLS[level].from, .call_odds = CALLS[level].odds, .patience = CALLS[level].patience, .grace = 180 };
  d->f = faction, d->level = level, d->rng = g->seed * 747796405u + 2891336453u * (uint32_t)(faction + 1);
  if (!d->rng) d->rng = 7;
  d->x = d->px = (float)g->start_x[faction] + 3, d->z = d->pz = (float)g->start_z[faction] + 1;
  d->pw = d->pw_want = -1;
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
  for (int k = 0; k < d->m.look; k++) {
    int i = mine[rnd(d) % (uint32_t)n];
    const gs_settle *s = &g->st[i];
    int px, pz, dir, off = 0;
    if (!gs_level_next(g, d->f, s->tx, s->tz, 2, s->h, false, d->x, d->z, &px, &pz, &dir, NULL)) { d->tried[i] = (int32_t)g->tick; continue; }
    for (int z = s->tz - 2; z <= s->tz + 3; z++)
      for (int x = s->tx - 2; x <= s->tx + 3; x++)
        if (x >= 0 && z >= 0 && x < GS_W && z < GS_W) off += abs(g->h[z][x] - s->h) + (g->wood[z][x] || g->rock[z][x]) + (g->mire[z][x] ? -8 : 0); /* (a bog first) */
    float far = fabsf((float)s->tx - d->x) + fabsf((float)s->tz - d->z);
    float sc = -(float)off - far * (d->level == GS_FIERCE ? 0.15f : d->level == GS_SKILLED ? 0.3f : d->level == GS_FAIR ? 0.44f : 0.5f); /* (a quick hand thinks little of the way there) */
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
  for (int k = 0; k < d->m.look * 4; k++) {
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
    if (h < 2 && (d->level == GS_FIERCE || d->level == GS_SKILLED) && g->allow[1 - d->f] & 1 << GS_P_TIDE && g->tick > 240 * GS_TPS) h = 2; /* (a step up from the shore: no tide reaches it) */
    for (int z = tz - 2; z <= tz + 3; z++)
      for (int x = tx - 2; x <= tx + 3; x++) off += abs(g->h[z][x] - h) * (g->h[z][x] < 1 ? 3 : 1) + (g->wood[z][x] || g->rock[z][x] || g->mire[z][x]);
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

/* what a power would do the other people, cast now, as somebody looking at the map would guess it: people of theirs,
 * their own taken off. (*x, *z): the best place for it, of those looked at */
static float worth(gs_god *d, const gs_world *g, int power, float *x, float *z) {
  int f = d->f, o = 1 - f, h, p, own;
  *x = d->x, *z = d->z;
  if (power == GS_P_CALL) return g->pop[f] > 60 && (float)g->pop[f] > (float)g->pop[o] * 1.25f ? 400.0f * (float)g->pop[f] / (float)(g->pop[o] + 1) : 0;
  if (power == GS_P_HERO) return g->settles[o] ? 6.0f * (float)g->pop[o] / (float)g->settles[o] : 0;
  if (power == GS_P_TIDE) {
    float n = 0;
    for (int i = 0; i < g->nst; i++)
      if (g->st[i].alive && g->st[i].h <= 1) n += (float)g->st[i].pop * (g->st[i].faction == f ? -1.0f : 1.0f);
    return n * 1.8f;
  }
  int theirs[GS_MAX_SETTLE], n = 0;
  float best = 0;
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].faction != f) theirs[n++] = i;
  for (int k = 0; k < imax(6, d->m.look * 2) && n; k++) {
    const gs_settle *s = &g->st[theirs[rnd(d) % (uint32_t)n]];
    float sx = (float)s->tx + 0.5f, sz = (float)s->tz + 0.5f;
    if (sx < 19 || sz < 19 || sx > GS_W - 19 || sz > GS_W - 19) continue;
    gs_power_hits(g, f, power, sx, sz, &h, &p, &own);
    float sc = (float)p * (power == GS_P_QUAKE ? 0.4f : 0.9f) + (float)h * 2 - (float)own * 60;
    if (power == GS_P_MOUNT) sc += 60; /* (its lava runs on past it) */
    if (sc > best) best = sc, *x = sx, *z = sz;
  }
  return best;
}
static float put_by(const gs_god *d, const gs_world *g);
/* The Call: 2 now, 1 soon (it puts mana by for it), 0 not yet. Now when it is the stronger by its margin, or when the
 * match has gone on so long that it will wait no more */
static int call_due(const gs_god *d, const gs_world *g) {
  const gs_manner *m = &d->m;
  int sec = (int)(g->tick / GS_TPS), f = d->f, o = 1 - f;
  if (!m->call_from || !(g->allow[f] >> GS_P_CALL & 1) || g->phase != GS_PLAYING || g->rise_s) return 0;
  bool ahead = g->pop[f] > 60 && (float)g->pop[f] >= (float)g->pop[o] * m->call_odds, behind = (float)g->pop[f] < (float)g->pop[o] * 0.8f;
  /* (well behind when its patience is out, it gives itself a while more to catch up: grace) */
  if ((m->patience && sec >= m->patience + (behind ? m->grace : 0)) || (ahead && sec >= m->call_from)) return m->call_held ? 1 : 2;
  if ((m->patience && sec >= m->patience + (behind ? m->grace - 60 : -120)) || (ahead && sec >= m->call_from - 150)) return 1; /* (behind, it fights on with its powers a while longer) */
  return 0;
}
/* its powers, once a second: the one that would do most for its price. It casts what it can pay for, or puts by for a
 * dearer one that would be a good deal better */
static void arts(gs_god *d, const gs_world *g) {
  int sec = (int)(g->tick / GS_TPS), best = -1, can = -1;
  uint8_t has = d->m.has & g->allow[d->f];
  float bv = 0, cv = 0, x, z, cx = 0, cz = 0;
  if (d->pw >= 0 || g->phase >= GS_RISING) { d->pw_want = -1; return; }
  if (d->level == GS_NEWCOMER) { /* the power the hint speaks of */
    if (d->hint == GS_HINT_CALL && gs_power_test(g, d->f, GS_P_CALL, GS_MID, GS_MID) > 0) { d->pw = GS_P_CALL, d->pw_t = 0, d->pw_x = d->x, d->pw_z = d->z, d->pw_want = -1; return; }
    int k = d->hint_power;
    if (d->hint == GS_HINT_SAVE && d->pw_want != k) d->pw_want = k, d->want_t = (int32_t)g->tick, d->want_m = g->mana[d->f] * 0.5f;
    if (d->hint != GS_HINT_POWER || k < 0 || !(has >> k & 1) || gs_power_test(g, d->f, k, GS_MID, GS_MID) <= 0 || worth(d, g, k, &x, &z) < GS_POWER_PRICE[k] * 0.25f) return;
    d->pw = k, d->pw_t = 0, d->pw_x = x, d->pw_z = z, d->pw_want = -1;
    return;
  }
  int due = call_due(d, g);
  bool saving = false; /* (for the Call: its other powers only from what is over) */
  if (due) { /* the last battle: called over the sea where the hill will rise, or the mana put by for it */
    int r = gs_power_test(g, d->f, GS_P_CALL, GS_MID, GS_MID);
    if (r > 0 && due == 2) { d->pw = GS_P_CALL, d->pw_t = 0, d->pw_x = GS_MID, d->pw_z = GS_MID, d->pw_want = -1; return; }
    if (r > 0 || r == GS_NO_MANA) {
      if (d->pw_want != GS_P_CALL) d->pw_want = GS_P_CALL, d->want_t = (int32_t)g->tick, d->want_m = g->mana[d->f] * 0.5f;
      saving = true;
    }
  }
  if (!has || sec < d->m.from || sec < d->pw_at) { if (!saving) d->pw_want = -1; return; }
  for (int k = 0; k < GS_POWERS; k++) {
    if (!(has >> k & 1) || k == GS_P_CALL) continue; /* (the Call is not cast for what it does to them: above) */
    int r = gs_power_test(g, d->f, k, GS_MID, GS_MID);
    if (r <= 0 && r != GS_NO_MANA) continue;
    /* (mana is only worth the land it would have shaped: the dearer ones cost less than they seem. And the same again is
     * looked for) */
    float w = worth(d, g, k, &x, &z), since = g->casts[d->f][k] ? (float)(g->tick - (uint32_t)g->cast_t[d->f][k]) / GS_TPS : 1000, v = w / (GS_POWER_PRICE[k] + 150) * fminf(1, 0.35f + since / 300.0f) * (d->level <= GS_FAIR ? 0.5f + 0.5f * (float)(rnd(d) % 100) * 0.01f : 1.0f);
    if (w < 25) continue;
    if (v > bv) bv = v, best = k;
    if (r > 0 && v > cv && (!saving || g->mana[d->f] - GS_POWER_PRICE[k] >= put_by(d, g))) cv = v, can = k, cx = x, cz = z;
  }
  if (saving) { if (can >= 0) d->pw = can, d->pw_t = 0, d->pw_x = cx, d->pw_z = cz; return; }
  if (can >= 0 && cv > bv * 0.7f) { d->pw = can, d->pw_t = 0, d->pw_x = cx, d->pw_z = cz, d->pw_want = -1; return; }
  if (d->pw_want < 0 && best >= 0) d->want_t = (int32_t)g->tick, d->want_m = g->mana[d->f] * 0.5f;
  d->pw_want = best;
}
/* the mana it will not spend on the land, while it puts by for a power */
static float put_by(const gs_god *d, const gs_world *g) {
  if (d->pw_want < 0) return 0;
  if (d->pw_want == GS_P_CALL && d->m.patience && (int)(g->tick / GS_TPS) >= d->m.patience) return GS_POWER_PRICE[GS_P_CALL]; /* (its patience out: every bit of it, so that the match ends) */
  int thrift = d->pw_want == GS_P_CALL && d->m.thrift < 60 ? 60 : d->m.thrift; /* (the Call is worth saving for) */
  return fminf(GS_POWER_PRICE[d->pw_want], d->want_m + gs_mana_rate(g->pop[d->f]) * (float)thrift * 0.01f * (float)((int32_t)g->tick - d->want_t) / GS_TPS);
}

/* the other people have done it harm: cast on it, or taken a home of its own */
static bool wronged(const gs_god *d, const gs_world *g) {
  int n = g->taken_by[1 - d->f];
  for (int k = 0; k < GS_POWERS; k++) n += k != GS_P_CALL ? g->casts[1 - d->f][k] : 0;
  return n > 0;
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
    } else if (met && (!d->m.grudge || wronged(d, g)) && sec >= d->m.war && sec > d->war_t + d->m.peace && (float)g->pop[f] >= (float)g->pop[o] * d->m.odds) {
      d->war_t = sec;
      if (d->m.rallies) {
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
    bool over = sec > d->war_t + (d->war == 3 ? 25 : d->m.fight) || (float)g->pop[f] < (float)g->pop[o] * 0.6f;
    /* winning: no reason to stop */
    if (d->war == 2 && (float)g->pop[f] > (float)g->pop[o] * 1.3f) over = false;
    if (over) d->war = 0, d->war_t = sec, d->want_mode = GS_MODE_SETTLE;
  }
}

/* the last battle: its people on the higher ground, its flag on the hill, and its powers on theirs */
static bool fight_plan(gs_god *d, const gs_world *g, gs_order *o) {
  const gs_fight *F = &FIGHT[d->level];
  const gs_host *me = &g->host[d->f], *it = &g->host[1 - d->f];
  int32_t t = (int32_t)g->tick;
  d->intent = GS_INTENT_WAR;
  if (!F->rest) return false;
  if (F->flag && !d->bflag && g->tools & GS_TOOL_FLAG && t - g->phase_t > 5 * GS_TPS) {
    d->bflag = true;
    o->kind = GS_DO_FLAG, o->fx = GS_MID, o->fz = GS_MID;
    return true;
  }
  if (d->pw >= 0) {
    if (gs_power_test(g, d->f, d->pw, d->pw_x, d->pw_z) <= 0) d->pw = -1;
    else { d->intent = GS_INTENT_POWER, o->kind = GS_DO_POWER, o->power = d->pw, o->px = (int)d->pw_x, o->pz = (int)d->pw_z; return true; }
  }
  if (F->casts && t >= d->think_t && it->n > 3) {
    d->think_t = t + 2 * GS_TPS;
    float best = 0;
    for (int k = 0; k < GS_P_TIDE; k++) {
      if (!(d->m.has >> k & 1) || (int)(t / GS_TPS) < d->pw_at) continue;
      float x = it->x - it->dx * 5.0f, z = it->z - it->dz * 5.0f, v;
      int h, p, own;
      if (gs_power_test(g, d->f, k, x, z) <= 0) continue;
      gs_power_hits(g, d->f, k, x, z, &h, &p, &own);
      v = k == GS_P_HERO ? 14 : own * 3 > me->n ? 0 : (float)p * 100.0f / (float)(g->clash_all + 1) * (k == GS_P_QUAKE ? 0.15f : k == GS_P_MIRE ? 0.4f : 0.5f);
      v /= GS_POWER_PRICE[k] + 100;
      if (v > best) best = v, d->pw = k, d->pw_t = 0, d->pw_x = x, d->pw_z = z;
    }
    if (d->pw >= 0) return false;
  }
  if (d->bdir) { /* the point it is at, till it has moved */
    float cost;
    if (g->h[d->bz][d->bx] != d->bh && t < d->bt + 8 * GS_TPS && gs_shape_test(g, d->f, d->bx, d->bz, d->bdir, &cost) > 0) { o->kind = GS_DO_SHAPE, o->px = d->bx, o->pz = d->bz, o->dir = d->bdir; return true; }
    d->bdir = 0, d->bt = t + F->rest;
  }
  if (t < d->bt || me->n < 3) return false;
  /* the land: under one of its own in the fight, behind where it stands */
  int px = -1, pz = -1, n = 0;
  for (int i = 0; i < g->nwk; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive || w->faction != d->f || w->state != GS_W_BATTLE || w->foe < 0) continue;
    if (rnd(d) % (uint32_t)++n) continue;
    const gs_walker *v = &g->wk[w->foe];
    float dx = v->x - w->x, dz = v->z - w->z, l = sqrtf(dx * dx + dz * dz) + 1e-3f;
    px = (int)lroundf(w->x - dx / l * 0.8f), pz = (int)lroundf(w->z - dz / l * 0.8f);
  }
  if (!n) { /* (they have not met: where they will, its own side of it) */
    float s = (float)(rnd(d) % 9) - 4;
    px = (int)lroundf((me->x + it->x) * 0.5f - me->dx * 1.3f - me->dz * s), pz = (int)lroundf((me->z + it->z) * 0.5f - me->dz * 1.3f + me->dx * s);
    if (g->h[pz][px] > 6) return false;
  }
  float up = g->high * (d->f ? -1.0f : 1.0f), cost;
  d->bt = t;
  if ((n && up > F->high) || gs_shape_test(g, d->f, px, pz, 1, &cost) <= 0 || cost > (d->level == GS_FAIR ? 60 : 36)) { d->bt = t + GS_TPS / 2; return false; }
  d->bx = px, d->bz = pz, d->bdir = 1, d->bh = g->h[pz][px] + F->levels;
  o->kind = GS_DO_SHAPE, o->px = px, o->pz = pz, o->dir = 1;
  return true;
}

bool gs_god_plan(gs_god *d, const gs_world *g, float hx, float hz, gs_order *o) {
  memset(o, 0, sizeof *o);
  if (g->phase == GS_CLASH && g->pop[d->f]) return fight_plan(d, g, o);
  if (g->phase >= GS_CLASH || !g->pop[d->f]) { d->intent = GS_INTENT_WATCH, d->proj = 0; return false; }
  int32_t t = (int32_t)g->tick;
  if (t >= d->think_t) d->think_t = t + GS_TPS, think(d, g), arts(d, g);
  if (d->want_flag) { o->kind = GS_DO_FLAG, o->fx = d->fx, o->fz = d->fz; return true; }
  if (d->want_mode >= 0 && (int)g->mode[d->f] != d->want_mode) { o->kind = GS_DO_MODE, o->mode = (gs_mode)d->want_mode; return true; }
  d->want_mode = -1;
  if (d->pw >= 0) {
    int r = gs_power_test(g, d->f, d->pw, d->pw_x, d->pw_z);
    if (r <= 0) d->pw = -1;
    else {
      d->intent = GS_INTENT_POWER;
      o->kind = GS_DO_POWER, o->power = d->pw, o->px = (int)d->pw_x, o->pz = (int)d->pw_z;
      return true;
    }
  }
  gs_intent calm = d->war == 1 ? GS_INTENT_RALLY : d->war == 2 ? GS_INTENT_WAR : d->war == 3 ? GS_INTENT_DEFEND : GS_INTENT_REST;
  if (t < d->rest_until) { d->intent = calm; return false; }
  if (!d->proj) {
    bool sea = d->level == GS_NEWCOMER ? d->hint == GS_HINT_BRIDGE || (d->bridged && g->foe_steps[d->f] >= GS_FAR) : t > d->m.bridge * GS_TPS && g->foe_steps[d->f] >= GS_FAR;
    bool room = g->full[d->f] * 3 >= g->settles[d->f];
    if (d->level == GS_NEWCOMER) room = d->hint == GS_HINT_ROOM || d->hint == GS_HINT_FEW || (room && d->hint >= GS_HINT_BRIDGE);
    bool got = false;
    if (d->level != GS_GENTLE)
      for (int i = 0; i < g->nst && !got; i++) /* a home of its own going under */
        if (g->st[i].alive && g->st[i].faction == d->f && g->st[i].sink > 20) d->proj = 1, d->tx = g->st[i].tx, d->tz = g->st[i].tz, d->r = 2, d->h = g->st[i].h, got = true;
    if (!got && sea && d->done % 3 != 2) got = pick_bridge(d, g);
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
    d->proj = 0, d->done++, d->rest_until = t + (d->bridged && g->foe_steps[d->f] >= GS_FAR ? d->m.rest / 3 : d->m.rest);
    return false;
  }
  float cost;
  gs_shape_test(g, d->f, o->px, o->pz, dir, &cost);
  if (g->mana[d->f] < cost + 2 + put_by(d, g)) { d->intent = GS_INTENT_SAVE, d->rest_until = t + 100; return false; } /* (while it fills again) */
  d->intent = d->war ? calm : d->proj == 1 ? GS_INTENT_LEVEL : d->proj == 2 ? GS_INTENT_ROOM : GS_INTENT_BRIDGE;
  o->kind = GS_DO_SHAPE, o->dir = dir;
  return true;
}

void gs_god_tick(gs_god *d, gs_world *g) {
  d->px = d->x, d->pz = d->z;
  if (d->shaping_t > 0 && --d->shaping_t == 0) d->shaping = 0;
  static const gs_order none;
  gs_order o = none;
  if (d->pw < 0 && d->rest_until > (int32_t)g->tick && (g->tick % 10)) return; /* (a resting hand thinks now and then) */
  if (!gs_god_plan(d, g, d->x, d->z, &o)) return;
  if (o.kind == GS_DO_MODE) { gs_set_mode(g, d->f, o.mode); d->want_mode = -1; return; }
  if (o.kind == GS_DO_FLAG) {
    gs_set_flag(g, d->f, o.fx, o.fz), gs_set_mode(g, d->f, GS_MODE_FLAG);
    d->want_flag = 0;
    return;
  }
  float dx = (float)o.px - d->x, dz = (float)o.pz - d->z, l = sqrtf(dx * dx + dz * dz), sp = d->m.speed / GS_TPS;
  if (l > 0.3f) {
    if (sp > l) sp = l;
    if (o.kind == GS_DO_POWER) sp *= 2.5f; /* (it has its mind made up) */
    if (sp > l) sp = l;
    d->x += dx / l * sp, d->z += dz / l * sp;
    if (o.kind == GS_DO_POWER) d->pw_t = 0;
    return;
  }
  if (o.kind == GS_DO_POWER) {
    if (++d->pw_t < d->m.gather) return;
    gs_cast(g, d->f, o.power, d->pw_x, d->pw_z);
    d->pw = -1, d->pw_at = (int)(g->tick / GS_TPS) + d->m.gap;
    return;
  }
  if (d->press > 0) { d->press--; return; }
  if (gs_shape(g, d->f, o.px, o.pz, o.dir, false) > 0) d->shaping = o.dir ? o.dir : 1, d->shaping_t = 24;
  d->press = d->m.press;
}

/* ── the hints ───────────────────────────────────────────────────────── */
static int sec_of(const gs_world *g) { return (int)(g->tick / GS_TPS); }
gs_hint gs_hints_next(gs_hints *h, const gs_world *g) {
  int32_t t = (int32_t)g->tick;
  int sec = (t - h->t) / GS_TPS;
#define NEXT(n) do { h->stage = (n), h->t = t; } while (0)
  if (g->phase == GS_OVER) return GS_HINT_NONE;
  if (g->phase == GS_CLASH) return GS_HINT_CLASH;
  if (g->phase == GS_RISING) return GS_HINT_OMEN;
  if (g->phase == GS_OMEN && t - g->phase_t < 20 * GS_TPS) return GS_HINT_OMEN;
  /* the power this world is about: cast it, and then save for it again */
  /* The Call: when the player's people are the stronger, the way to end it (the last battle comes no other way) */
  if ((g->allow[0] >> GS_P_CALL & 1) && g->phase == GS_PLAYING && !g->rise_s) {
    int ok = gs_power_test(g, 0, GS_P_CALL, GS_MID, GS_MID), since = g->casts[0][GS_P_CALL] ? 0 : 1000;
    bool ahead = g->pop[0] > 60 && (float)g->pop[0] > (float)g->pop[1] * 1.25f;
    if (ok > 0 && ahead && since && sec_of(g) % 60 < 40) { h->power = GS_P_CALL; return GS_HINT_CALL; }
    bool keen = g->brings == GS_P_CALL + 1; /* (the world that brings it: saved for from the start, as each world's own power is) */
    if (ok == GS_NO_MANA && ahead && (g->mana[0] >= 500 || (keen && sec_of(g) > 180)) && sec_of(g) % 60 < 15) { h->power = GS_P_CALL; return GS_HINT_SAVE; } /* (elsewhere the last of it: saved sooner, the land goes undone) */
  }
  int b = (int)g->brings - 1;
  if (b >= 0 && b != GS_P_CALL && (g->allow[0] >> b & 1) && g->phase < GS_RISING && sec_of(g) > 20) {
    int ok = gs_power_test(g, 0, b, GS_MID, GS_MID), since = g->casts[0][b] ? (t - g->cast_t[0][b]) / GS_TPS : 1000;
    if (ok > 0 && since > 45 && sec_of(g) % 60 < 40) { h->power = b; return GS_HINT_POWER; }
    if (ok == GS_NO_MANA && since > 45 && sec_of(g) > 180 && sec_of(g) % 60 < 15) { h->power = b; return GS_HINT_SAVE; }
    h->taught |= (uint8_t)(1 << b);
  }
  /* a power the player can pay for at last: shown once each, for a while */
  for (int k = 0; k < GS_POWERS && g->phase < GS_RISING && (b < 0 || g->casts[0][b] || g->tick > 600 * GS_TPS); k++) { /* (the others once that has been cast) */
    if (g->casts[0][k] || k == GS_P_CALL) h->taught |= (uint8_t)(1 << k); /* (the Call: when it is worth casting, above) */
    if ((h->taught >> k & 1) || h->stage < 4 || (h->power_t && h->teach != k)) continue;
    if (!h->power_t) {
      if (gs_power_test(g, 0, k, GS_MID, GS_MID) <= 0) continue;
      h->teach = k, h->power_t = t ? t : 1;
    }
    if (t - h->power_t > 25 * GS_TPS) { h->taught |= (uint8_t)(1 << k); continue; }
    h->power = k;
    return GS_HINT_POWER;
  }
  h->power_t = 0;
  bool modes = g->tools & GS_TOOL_MODES, met = g->foe_steps[0] < GS_FAR, room = g->settles[0] > 2 && g->full[0] * 2 >= g->settles[0];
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
    if (!(g->tools & GS_TOOL_FLAG)) { NEXT(4); return GS_HINT_NONE; }
    if (g->flag_set[0]) NEXT(3);
    else if (sec > 45) NEXT(4);
    return GS_HINT_FLAG;
  case 3:
    if (g->mode[0] != GS_MODE_FLAG) NEXT(4); /* (whatever they chose, it is what they chose) */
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
  /* a home of the player's in a bog */
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].faction == 0 && g->st[i].sink > 20) { h->drain = i; return GS_HINT_DRAIN; }
  if (g->mode[0] == GS_MODE_FIGHT && !met) return GS_MATCH && !room ? GS_HINT_BRIDGE : GS_HINT_ROOM; /* (they want war: the way to it) */
  if (g->mode[0] == GS_MODE_FLAG && !met && t > 300 * GS_TPS) return GS_HINT_SETTLE;
  if (GS_MATCH && modes && met && g->pop[0] > 60 && (float)g->pop[0] > (float)g->pop[1] * 1.25f) return GS_HINT_FIGHT;
  if (room) return GS_HINT_ROOM;
  if (!GS_MATCH) return GS_HINT_NONE;
  if (modes && !met && t > 260 * GS_TPS) return GS_HINT_BRIDGE;
  if ((float)g->pop[0] < (float)g->pop[1] * 0.85f) return GS_HINT_FEW;
  return GS_HINT_NONE;
}
