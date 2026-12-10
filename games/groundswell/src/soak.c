/* groundswell_soak: the rules with no window and no GPU. Plays a world for a while and prints what happened, as JSON
 * lines (tests/groundswell-rules.mjs reads them).
 *
 *   groundswell_soak [--seed n] [--seconds s] [--bot on|idle] [--scenario settle|channel|flag]
 *     settle   the newcomer bot levels land round its settlements (idle: nobody shapes; the control)
 *     channel  a channel is dug from the shore inland, a point at a time: how far the sea runs up it
 *     flag     the flag set on the island and the mode go-to-flag: how many walkers reach it */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bot.h"
#include "sim.h"

static gs_world W;

int main(int argc, char **argv) {
  uint32_t seed = 1;
  int seconds = 300;
  const char *bot = "on", *scen = "settle";
  for (int i = 1; i + 1 < argc; i += 2) {
    if (!strcmp(argv[i], "--seed")) seed = (uint32_t)strtoul(argv[i + 1], NULL, 10);
    else if (!strcmp(argv[i], "--seconds")) seconds = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--bot")) bot = argv[i + 1];
    else if (!strcmp(argv[i], "--scenario")) scen = argv[i + 1];
  }
  gs_world *g = &W;
  gs_new(g, seed);
  gs_bot b;
  gs_bot_init(&b);
  int cpx = 34, cpz = 66;
  int max_tier = 0, first_tier[GS_TIERS + 1] = { 0 };
  int channel_x = -1, channel_z = 66, reached = 0;
  if (!strcmp(scen, "channel")) {
    /* the shore west of the start, on its row: the first dry point from the sea going east */
    for (int x = 2; x < 60; x++)
      if (g->h[channel_z][x] >= 1) { channel_x = x; break; }
    g->mana[0] = 1000;
  }
  if (!strcmp(scen, "flag")) {
    gs_set_flag(g, 0, 40, 60);
    gs_set_mode(g, 0, GS_MODE_FLAG);
  }
  int dug = 0;
  for (int t = 0; t < seconds * GS_TPS; t++) {
    if (!strcmp(scen, "settle") && !strcmp(bot, "on") && t % 8 == 0) {
      int px, pz, dir;
      if (gs_bot_next(&b, g, cpx, cpz, &px, &pz, &dir)) gs_shape(g, 0, px, pz, dir), cpx = px, cpz = pz;
    }
    if (!strcmp(scen, "channel") && !strcmp(bot, "on") && channel_x > 0 && t % 20 == 0 && dug < 14) {
      /* lower the channel's points to level 0, shore first, two rows wide */
      int x = channel_x + dug;
      for (int z = channel_z; z <= channel_z + 1; z++)
        while (g->h[z][x] > 0 && gs_shape(g, 0, x, z, -1) > 0) {}
      dug++;
    }
    gs_tick(g);
    for (int i = 0; i < g->nst; i++)
      if (g->st[i].alive && g->st[i].faction == 0 && g->st[i].tier > max_tier) max_tier = g->st[i].tier, first_tier[max_tier] = t / GS_TPS;
    if ((t + 1) % (GS_TPS * 30) == 0) {
      int wet = 0;
      if (channel_x > 0)
        for (int k = 0; k < 14; k++) wet += g->w[channel_z][channel_x + k] >= GS_WET;
      int atflag = 0;
      if (g->flag_set[0])
        for (int i = 0; i < g->nwk; i++) {
          const gs_walker *w = &g->wk[i];
          if (w->alive && w->faction == 0 && abs((int)w->x - g->flag_x[0]) <= 1 && abs((int)w->z - g->flag_z[0]) <= 1) atflag += w->str;
        }
      reached = atflag;
      printf("{\"t\":%d,\"pop\":%d,\"rival\":%d,\"walkers\":%d,\"settles\":%d,\"tiers\":[%d,%d,%d,%d,%d],\"mana\":%.0f,\"shaped\":%d,"
             "\"max_tier\":%d,\"channel_wet\":%d,\"at_flag\":%d,\"leader\":%d,\"drowned\":%d,\"battles\":%d,\"bot_done\":%d}\n",
             (t + 1) / GS_TPS, g->pop[0], g->pop[1], g->walkers[0], g->settles[0], g->tiers[0][1], g->tiers[0][2], g->tiers[0][3],
             g->tiers[0][4], g->tiers[0][5], g->mana[0], g->shaped_points, max_tier, wet, atflag, g->leader[0] >= 0, g->drowned_total,
             g->battles, b.done);
    }
  }
  printf("{\"end\":1,\"max_tier\":%d,\"first_tier\":[%d,%d,%d,%d,%d],\"hash\":%u,\"reached\":%d}\n", max_tier, first_tier[1],
         first_tier[2], first_tier[3], first_tier[4], first_tier[5], gs_hash(g), reached);
  return 0;
}
