/* The newcomer bot (bot.h). */
#include "bot.h"

#include <stdlib.h>

void gs_bot_init(gs_bot *b) { b->proj = -1, b->px = b->pz = -1, b->dir = 0, b->done = 0; }

/* a point is a corner of another settlement's tile (shaping it would ruin that one) */
static bool guarded(const gs_world *g, int px, int pz, int self) {
  for (int dz = -1; dz <= 0; dz++)
    for (int dx = -1; dx <= 0; dx++) {
      int tx = px + dx, tz = pz + dz;
      if (tx < 0 || tz < 0 || tx >= GS_W || tz >= GS_W) continue;
      int o = g->occ[tz][tx];
      if (o && o - 1 != self) return true;
    }
  return false;
}

/* the point of the settlement's square (its 5 x 5 tiles: 6 x 6 points) still off its height, nearest the cursor */
static bool pick(const gs_world *g, int s, int cx, int cz, int *px, int *pz, int *dir) {
  const gs_settle *st = &g->st[s];
  int best = -1, bd = 1 << 30;
  for (int z = st->tz - 2; z <= st->tz + 3; z++)
    for (int x = st->tx - 2; x <= st->tx + 3; x++) {
      if (x < 2 || z < 2 || x > GS_P - 3 || z > GS_P - 3) continue;
      if (g->h[z][x] == st->h || guarded(g, x, z, s)) continue;
      int d = abs(x - cx) + abs(z - cz);
      if (d < bd) bd = d, best = z * GS_P + x;
    }
  if (best < 0) return false;
  *px = best % GS_P, *pz = best / GS_P;
  *dir = g->h[*pz][*px] < st->h ? 1 : -1;
  return true;
}

bool gs_bot_next(gs_bot *b, const gs_world *g, int cur_px, int cur_pz, int *px, int *pz, int *dir) {
  if (b->proj >= 0 && (b->proj >= g->nst || !g->st[b->proj].alive || g->st[b->proj].faction != 0)) b->proj = -1;
  int x, z, d;
  if (b->proj >= 0 && !pick(g, b->proj, cur_px, cur_pz, &x, &z, &d)) b->proj = -1, b->done++;
  if (b->proj < 0) {
    /* the next: the settlement nearest the cursor with ground left to level */
    int best = -1, bd = 1 << 30;
    for (int i = 0; i < g->nst; i++) {
      const gs_settle *s = &g->st[i];
      if (!s->alive || s->faction != 0 || s->tier >= GS_TIERS) continue;
      if (!pick(g, i, cur_px, cur_pz, &x, &z, &d)) continue;
      int dd = abs(s->tx - cur_px) + abs(s->tz - cur_pz) - s->tier * 6;
      if (dd < bd) bd = dd, best = i;
    }
    b->proj = best;
    if (best < 0) return false;
  }
  if (!pick(g, b->proj, cur_px, cur_pz, &x, &z, &d)) return false;
  int cost = gs_shape_cost(g, x, z, d);
  if (cost <= 0 || g->mana[0] < (float)cost * GS_COST_LEVEL) return false;
  b->px = *px = x, b->pz = *pz = z, b->dir = *dir = d;
  return true;
}
