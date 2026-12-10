/* groundswell_soak: the rules with no window and no GPU. Plays a world for a while and prints what happened, as JSON
 * lines (tests/groundswell-rules.mjs and tests/groundswell-matches.mjs read them).
 *
 *   groundswell_soak [--seed n] [--seconds s] [--player newcomer|gentle|fair|fierce|idle] [--rival none|gentle|fair|fierce]
 *                    [--scenario match|channel|flag] [--every seconds] [--profile 1]
 *     match    the player's god (newcomer: the hints on the screen, at a person's pace; idle: nobody shapes) against the
 *              rival's, to the end (or --seconds)
 *     channel  a channel is dug from the shore inland, a point at a time: how far the sea runs up it
 *     flag     the flag set on the island and the mode rally: how many walkers reach it
 * --profile: the slowest tick and the mean, in milliseconds */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "god.h"

static gs_world W;
static gs_god P, R;

static double ms(void) {
  struct timespec t;
  timespec_get(&t, TIME_UTC);
  return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}
static int level_of(const char *s) {
  static const char *const N[] = { "gentle", "fair", "fierce", "newcomer" };
  for (int i = 0; i < 4; i++)
    if (!strcmp(s, N[i])) return i;
  return -1;
}

int main(int argc, char **argv) {
  uint32_t seed = 1;
  int seconds = 1800, every = 30, profile = 0;
  const char *player = "newcomer", *rival = "none", *scen = "match";
  for (int i = 1; i + 1 < argc; i += 2) {
    if (!strcmp(argv[i], "--seed")) seed = (uint32_t)strtoul(argv[i + 1], NULL, 10);
    else if (!strcmp(argv[i], "--seconds")) seconds = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--player")) player = argv[i + 1];
    else if (!strcmp(argv[i], "--rival")) rival = argv[i + 1];
    else if (!strcmp(argv[i], "--scenario")) scen = argv[i + 1];
    else if (!strcmp(argv[i], "--every")) every = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--profile")) profile = atoi(argv[i + 1]);
  }
  gs_world *g = &W;
  gs_new(g, seed);
  int pl = level_of(player), rl = level_of(rival);
  if (pl >= 0) gs_god_init(&P, g, 0, (gs_level)pl);
  if (rl >= 0) gs_god_init(&R, g, 1, (gs_level)rl);
  gs_hints hints = { 0 };
  int max_tier = 0, first_tier[GS_TIERS + 1] = { 0 }, full_mana = 0, met = -1, live = 0, hint_s[16] = { 0 };
  int channel_x = -1, channel_z = g->start_z[0];
  if (!strcmp(scen, "channel")) {
    /* the shore west of the start, on its row: the first dry point from the sea going east. (Nobody shapes far from
     * their people: the digger's reach is the whole world here.) */
    for (int x = 2; x < GS_P - 20; x++)
      if (g->h[channel_z][x] >= 1) { channel_x = x; break; }
    pl = -1;
  }
  if (!strcmp(scen, "flag")) gs_set_flag(g, 0, g->start_x[0] + 4, g->start_z[0] - 4), gs_set_mode(g, 0, GS_MODE_FLAG), pl = -1;
  int dug = 0, t;
  double worst = 0, sum = 0;
  for (t = 0; t < seconds * GS_TPS && g->phase != GS_OVER; t++) {
    double t0 = profile ? ms() : 0;
    if (!strcmp(scen, "channel") && strcmp(player, "idle") && channel_x > 0 && t % 20 == 0 && dug < 14) {
      /* lower the channel's points to level 0, shore first, two rows wide */
      int x = channel_x + dug;
      memset(g->reach[0], 255, sizeof g->reach[0]);
      for (int z = channel_z; z <= channel_z + 1; z++)
        while (g->h[z][x] > 0) {
          g->mana[0] = GS_MANA_MAX;
          if (gs_shape(g, 0, x, z, -1, true) <= 0) break;
        }
      dug++;
    }
    gs_tick(g);
    g->nev = 0;
    gs_hint hint = gs_hints_next(&hints, g);
    if (t % GS_TPS == 0) hint_s[hint]++;
    P.hint = hint;
    if (pl >= 0) gs_god_tick(&P, g);
    if (rl >= 0) gs_god_tick(&R, g);
    if (profile) {
      double d = ms() - t0;
      sum += d;
      if (t > 120 && d > worst) worst = d;
    }
    live++;
    if (g->mana[0] >= GS_MANA_MAX * 0.97f) full_mana++;
    if (met < 0 && g->foe_steps[0] < GS_FAR) met = t / GS_TPS;
    for (int i = GS_TIERS; i > max_tier; i--)
      if (g->tiers[0][i]) max_tier = i, first_tier[i] = t / GS_TPS;
    if ((t + 1) % (GS_TPS * every) == 0) {
      int wet = 0;
      if (channel_x > 0)
        for (int k = 0; k < 14; k++) wet += g->w[channel_z][channel_x + k] >= GS_WET;
      int atflag = 0;
      if (g->flag_set[0])
        for (int i = 0; i < g->nwk; i++) {
          const gs_walker *w = &g->wk[i];
          if (w->alive && w->faction == 0 && abs((int)w->x - g->flag_x[0]) <= 1 && abs((int)w->z - g->flag_z[0]) <= 1) atflag += w->str;
        }
      printf("{\"t\":%d,\"pop\":%d,\"rival\":%d,\"walkers\":[%d,%d],\"settles\":[%d,%d],\"tiers\":[%d,%d,%d,%d,%d],\"rtiers\":[%d,%d,%d,%d,%d],\"mana\":[%.0f,%.0f],"
             "\"full\":[%d,%d],\"mode\":[%d,%d],\"shaped\":[%d,%d],\"met\":%d,\"hint\":%d,\"intent\":%d,\"bridged\":[%d,%d],\"weary\":%d,\"taken\":[%d,%d],\"phase\":%d,"
             "\"channel_wet\":%d,\"at_flag\":%d,\"leader\":%d,\"drowned\":%d,\"battles\":%d}\n",
             (t + 1) / GS_TPS, g->pop[0], g->pop[1], g->walkers[0], g->walkers[1], g->settles[0], g->settles[1], g->tiers[0][1], g->tiers[0][2], g->tiers[0][3],
             g->tiers[0][4], g->tiers[0][5], g->tiers[1][1], g->tiers[1][2], g->tiers[1][3], g->tiers[1][4], g->tiers[1][5], g->mana[0], g->mana[1], g->full[0], g->full[1],
             (int)g->mode[0], (int)g->mode[1], g->shaped_by[0], g->shaped_by[1], g->foe_steps[0] < GS_FAR, (int)hint, (int)R.intent, P.bridged, R.bridged, g->weary_total,
             g->taken_by[0], g->taken_by[1], g->phase, wet, atflag, g->leader[0] >= 0, g->drowned_total, g->battles);
    }
  }
  printf("{\"end\":1,\"seed\":%u,\"player\":\"%s\",\"rival\":\"%s\",\"winner\":%d,\"seconds\":%d,\"over\":%d,\"peak\":[%d,%d],\"max_tier\":%d,\"first_tier\":[%d,%d,%d,%d,%d],"
         "\"hash\":%u,\"mana_full\":%.2f,\"met\":%d,\"clash\":%d,\"hints\":[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d],\"worst_ms\":%.2f,\"mean_ms\":%.3f}\n",
         seed, player, rival, (int)g->winner, t / GS_TPS, g->phase == GS_OVER, (int)g->peak[0], (int)g->peak[1], max_tier, first_tier[1], first_tier[2], first_tier[3],
         first_tier[4], first_tier[5], gs_hash(g), live ? (double)full_mana / live : 0, met, t / GS_TPS >= GS_T_CLASH, hint_s[0], hint_s[1], hint_s[2], hint_s[3], hint_s[4],
         hint_s[5], hint_s[6], hint_s[7], hint_s[8], hint_s[9], hint_s[10], worst, live ? sum / live : 0);
  return 0;
}
