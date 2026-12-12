/* groundswell_soak: the rules with no window and no GPU. Plays a world for a while and prints what happened, as JSON
 * lines (tests/groundswell-rules.mjs and tests/groundswell-matches.mjs read them).
 *
 *   groundswell_soak [--seed n] [--seconds s] [--player newcomer|skilled|gentle|fair|fierce|idle] [--world n] [--rival none|gentle|fair|fierce]
 *                    [--scenario match|channel|flag] [--every seconds] [--profile 1]
 *     match    the player's god (newcomer: the hints on the screen, at a person's pace; idle: nobody shapes) against the
 *              rival's, to the end (or --seconds)
 *              (--world n: in that world of the campaign, against its own rival; --powers m: the player's powers, a bit each)
 *              (--keen k: the hints speak of power k, as in the world that brings it)
 *     channel  a channel is dug from the shore inland, a point at a time: how far the sea runs up it
 *     flag     the flag set on the island and the mode rally: how many walkers reach it
 *     --struck 1 (with quake): the rival's casts it, on the player's most crowded ground; each line then says how many of
 *              the player's homes there fell (fallen) and on how many of their grounds the player's god may still shape
 *              (fallen_reach). --fell s: how long a god reaches where a home of its people fell (the control: 0)
 *     quake|mire|hero|mount|tide|call   both gods play to --at seconds; then the player's casts that power on the rival's most
 *              crowded ground (the mana given it) and neither hand moves again. --answer: none (the control: no cast), poor
 *              (a mana short), drain (the rival's god drains the bog), bog (it lays one in the champion's road), wall (a ring of raised ground about the mountain), up (its
 *              low homes are stood a step up before a tide)
 *   --share p --then who   the last battle alone: both play to --at seconds, the hill rises, and as it begins the peoples are
 *              made p (0 to 1) the player's and the rest the rival's, and the player's hand is who's from then on (idle:
 *              nobody's; --rthen: the rival's)
 *   --lay w [--hold 1|2]   with it: the ground of the battle laid level, w points wide from one people to the other with the
 *              sea on both sides (0: open ground), the same height all over; hold: the player's flag is planted where its host stands
 *              (2: and the rival's behind where its host stands: both stand apart)
 * --rm, --pm: the rival's hand bent, and the player's (gs_manner: "war=420,odds=1.2")
 * --profile: the slowest tick and the mean, in milliseconds */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "god.h"
#include "powers.h"
#include "worlds.h"

static gs_world W;
static gs_god P, R;
static int STOOD[64][2], NSTOOD; /* --struck: where the player's homes stood before the cast */

static double ms(void) {
  struct timespec t;
  timespec_get(&t, TIME_UTC);
  return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}
static int level_of(const char *s) {
  static const char *const N[] = { "gentle", "fair", "fierce", "newcomer", "skilled" };
  for (int i = 0; i < 5; i++)
    if (!strcmp(s, N[i])) return i;
  return -1;
}

/* the world by a place: the powers' scenarios */
static void report(int t, int px, int pz) {
  const gs_world *g = &W;
  int homes[2] = { 0 }, pop[2] = { 0 }, mire = 0, lava = 0, rock = 0, fire = 0, wet = 0, low[2] = { 0 }, hero = -1, above = 0, slope = 0, wood = 0, beyond = 0, rubble = 0;
  float deep = 0, top = -9;
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive) continue;
    if (s->h <= 1) low[s->faction]++;
    if (abs(s->tx - px) <= 9 && abs(s->tz - pz) <= 9) homes[s->faction]++, pop[s->faction] += s->pop;
  }
  for (int i = 0; i < g->nwk; i++)
    if (g->wk[i].alive && g->wk[i].hero && !g->wk[i].faction) hero = g->wk[i].str;
  int fallen = 0, fallen_reach = 0;
  for (int k = 0; k < NSTOOD; k++) {
    int i = g->occ[STOOD[k][1]][STOOD[k][0]] - 1;
    if (i >= 0 && g->st[i].alive && !g->st[i].faction) continue;
    fallen++, fallen_reach += g->reach[0][STOOD[k][1]][STOOD[k][0]] >= 128;
  }
  for (int z = pz - 20; z <= pz + 20; z++)
    for (int x = px - 20; x <= px + 20; x++) {
      if (x < 1 || z < 1 || x >= GS_W - 1 || z >= GS_W - 1) continue;
      mire += g->mire[z][x] > 0, lava += g->lava[z][x] > 0.04f, rock += g->rock[z][x] == 2, beyond += g->rock[z][x] == 2 && (abs(x - px) > 12 || abs(z - pz) > 12), fire += g->fire[z][x] > 0, wood += g->wood[z][x], rubble += g->rock[z][x] == 1;
      if (g->lava[z][x] > deep) deep = g->lava[z][x];
      if (g->gr[z][x] > top) top = g->gr[z][x];
    }
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) wet += g->w[z][x] >= GS_WET && g->gr[z][x] >= 0.9f, above += g->gr[z][x] >= 0.9f;
  for (int z = 1; z < GS_P; z++)
    for (int x = 1; x < GS_P; x++)
      if (abs(g->h[z][x] - g->h[z][x - 1]) > 1 || abs(g->h[z][x] - g->h[z - 1][x]) > 1 || abs(g->h[z][x] - g->h[z - 1][x - 1]) > 1) slope++;
  printf("{\"t\":%d,\"x\":%d,\"z\":%d,\"pop\":[%d,%d],\"homes\":[%d,%d],\"near_homes\":[%d,%d],\"near_pop\":[%d,%d],\"mire\":%d,\"lava\":%d,\"deep\":%.2f,\"rock\":%d,\"fire\":%d,\"wood\":%d,\"beyond\":%d,\"rubble\":%d,"
         "\"land_wet\":%d,\"land\":%d,\"sea\":%.2f,\"low\":[%d,%d],\"drowned\":%d,\"swallowed\":%d,\"scorched\":%d,\"burned\":%d,\"hero\":%d,\"top\":%.1f,\"slope_bad\":%d,\"walkers\":[%d,%d],\"phase\":%d,\"left\":%d,\"fallen\":%d,\"fallen_reach\":%d}\n",
         t / GS_TPS, px, pz, g->pop[0], g->pop[1], g->settles[0], g->settles[1], homes[0], homes[1], pop[0], pop[1], mire, lava, deep, rock, fire, wood, beyond, rubble, wet, above, g->sea, low[0], low[1], g->drowned_total,
         g->swallowed_total, g->scorched_total, g->burned_total, hero, top, slope, g->walkers[0], g->walkers[1], g->phase, gs_seconds_left(g), fallen, fallen_reach);
}
static void answer_tick(gs_world *g, const char *how, int px, int pz, int age) {
  if (!strcmp(how, "drain") && age > 5 * GS_TPS && age % 10 == 0)
    for (int z = pz - 6; z <= pz + 6; z++)
      for (int x = px - 6; x <= px + 6; x++)
        if (g->mire[z][x] && gs_shape(g, 1, x, z, 0, false) > 0) return;
  /* bog: the rival lays a mire in the champion's road, as often as its mana allows */
  if (!strcmp(how, "bog") && age > 6 * GS_TPS && age % 60 == 0)
    for (int i = 0; i < g->nwk; i++) {
      const gs_walker *w = &g->wk[i];
      if (!w->alive || !w->hero || w->faction != 0 || w->state == GS_W_SIEGE || w->path_n <= w->path_i || g->mana[1] < GS_POWER_PRICE[GS_P_MIRE]) continue;
      int at = w->path[w->path_i + 6 < w->path_n ? w->path_i + 6 : w->path_n - 1];
      gs_cast(g, 1, GS_P_MIRE, (float)(at % GS_W), (float)(at / GS_W));
    }
  /* wall: a ring about the mountain; before a tide, the rival's low homes stood a step up */
  if (!strcmp(how, "wall") && age == 11 * GS_TPS && g->sea == GS_SEA)
    for (int z = pz - 11; z <= pz + 11; z++)
      for (int x = px - 11; x <= px + 11; x++) {
        int far = abs(x - px) > abs(z - pz) ? abs(x - px) : abs(z - pz);
        if (far >= 10 && x > 2 && z > 2 && x < GS_P - 3 && z < GS_P - 3) gs_set_height(g, x, z, 7);
      }
  if (!strcmp(how, "up") && age == 10)
    for (int i = 0; i < g->nst; i++) {
      gs_settle *s = &g->st[i];
      if (!s->alive || s->faction != 1 || s->h != 1) continue;
      for (int z = s->tz - 2; z <= s->tz + 3; z++)
        for (int x = s->tx - 2; x <= s->tx + 3; x++)
          if (g->h[z][x] < 2) gs_set_height(g, x, z, 2);
      s->h = 2;
    }
}

/* the ground of the battle laid level: a way between the two hosts, wide points across, or open ground */
static void lay(gs_world *g, int wide) {
  const gs_host *a = &g->host[0];
  float l = sqrtf(a->dx * a->dx + a->dz * a->dz), dx = a->dx / l, dz = a->dz / l;
  for (int z = GS_MID - 42; z <= GS_MID + 42; z++)
    for (int x = GS_MID - 42; x <= GS_MID + 42; x++) {
      float u = (float)(x - GS_MID) * dx + (float)(z - GS_MID) * dz, v = fabsf((float)(z - GS_MID) * dx - (float)(x - GS_MID) * dz), r = sqrtf(u * u + v * v);
      if (r > 42) continue;
      float off = fminf(v - (float)wide * 0.5f, 32 - r); /* (a bank a level at a time down to the sea) */
      int h = !wide || off <= 0 ? 2 : 2 - (int)ceilf(off / 1.5f);
      g->h[z][x] = (int8_t)(h < -2 ? -2 : h);
    }
  gs_enforce_slopes(g);
}

/* a hand bent for a test: "war=420,odds=1.2" */
static void bend(gs_manner *m, const char *s) {
  for (const char *p = s; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL) {
    const char *eq = strchr(p, '=');
    if (!eq) return;
    float v = (float)atof(eq + 1);
#define BEND(k, t) if (!strncmp(p, #k "=", sizeof #k)) m->k = (t)v
    BEND(speed, float); BEND(press, int); BEND(rest, int); BEND(look, int); BEND(bridge, int); BEND(war, int); BEND(odds, float); BEND(fight, int); BEND(peace, int);
    BEND(has, uint8_t); BEND(from, int); BEND(gap, int); BEND(gather, int); BEND(thrift, int); BEND(call_from, int); BEND(patience, int); BEND(grace, int); BEND(call_odds, float);
  }
}

int main(int argc, char **argv) {
  uint32_t seed = 1;
  int seconds = 1800, every = 30, profile = 0;
  const char *player = "newcomer", *rival = "none", *scen = "match", *answer = "", *rm = NULL, *pm = NULL;
  float share = -1;
  const char *then = "idle", *rthen = NULL;
  int at = 300, way = -1, hold = 0, world = -1, mask = -1, keen = 0, struck = 0, fell = -1;
  for (int i = 1; i + 1 < argc; i += 2) {
    if (!strcmp(argv[i], "--seed")) seed = (uint32_t)strtoul(argv[i + 1], NULL, 10);
    else if (!strcmp(argv[i], "--seconds")) seconds = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--player")) player = argv[i + 1];
    else if (!strcmp(argv[i], "--rival")) rival = argv[i + 1];
    else if (!strcmp(argv[i], "--scenario")) scen = argv[i + 1];
    else if (!strcmp(argv[i], "--every")) every = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--at")) at = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--share")) share = (float)atof(argv[i + 1]);
    else if (!strcmp(argv[i], "--lay")) way = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--hold")) hold = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--rthen")) rthen = argv[i + 1];
    else if (!strcmp(argv[i], "--then")) then = argv[i + 1];
    else if (!strcmp(argv[i], "--answer")) answer = argv[i + 1];
    else if (!strcmp(argv[i], "--names")) {
      for (int k = 0; k < GW_WORLDS; k++) {
        printf("{\"name\":\"%s\",\"powers\":%d,\"brings\":%d}\n", GW[k].name, GW[k].powers, gw_brings(k));
      }
      return 0;
    }
    else if (!strcmp(argv[i], "--world")) world = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--keen")) keen = atoi(argv[i + 1]) + 1;
    else if (!strcmp(argv[i], "--powers")) mask = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--struck")) struck = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--fell")) fell = atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--rm")) rm = argv[i + 1];
    else if (!strcmp(argv[i], "--pm")) pm = argv[i + 1];
    else if (!strcmp(argv[i], "--profile")) profile = atoi(argv[i + 1]);
  }
  gs_world *g = &W;
  if (world >= 0) gw_make(g, world), g->rng ^= seed * 2654435761u;
  else gs_new(g, seed);
  if (mask >= 0) g->allow[0] = (uint8_t)mask;
  if (fell >= 0) g->fell_s = fell;
  int pl = level_of(player), rl = level_of(rival);
  if (pl >= 0) gs_god_init(&P, g, 0, (gs_level)pl);
  if (world >= 0 && strcmp(rival, "quiet")) gw_rival(&R, g, world), rl = 0;
  else if (rl >= 0) gs_god_init(&R, g, 1, (gs_level)rl);
  if (world >= 0) P.rng ^= seed * 747796405u, R.rng ^= seed * 1013904223u; /* (a world is one land: the seed is how the gods play it) */
  P.m.has = 0xff;
  if (keen) g->brings = (uint8_t)keen;
  bend(&R.m, rm), bend(&P.m, pm);
  gs_hints hints = { 0 };
  int clash_pop[2] = { 0 }, max_tier = 0, first_tier[GS_TIERS + 1] = { 0 }, full_mana = 0, met = -1, live = 0, hint_s[GS_HINTS] = { 0 };
  int channel_x = -1, channel_z = g->start_z[0];
  if (!strcmp(scen, "channel")) {
    /* the shore west of the start, on its row: the first dry point from the sea going east. (Nobody shapes far from
     * their people: the digger's reach is the whole world here.) */
    for (int x = 2; x < GS_P - 20; x++)
      if (g->h[channel_z][x] >= 1) { channel_x = x; break; }
    pl = -1;
  }
  if (!strcmp(scen, "flag")) gs_set_flag(g, 0, g->start_x[0] + 4, g->start_z[0] - 4), gs_set_mode(g, 0, GS_MODE_FLAG), pl = -1;
  static const char *const PW[GS_POWERS] = { "quake", "mire", "hero", "mount", "tide", "call" };
  int power = -1, px = 0, pz = 0;
  for (int k = 0; k < GS_POWERS; k++)
    if (!strcmp(scen, PW[k])) power = k;
  if (power >= 0) P.pw_at = R.pw_at = 1 << 30, hints.taught = 0xff; /* (nobody casts but the test) */
  if (power >= 0) P.m.call_from = R.m.call_from = 0; /* (nor calls: the test does, --at) */
  if (share >= 0) P.m.call_held = R.m.call_held = true; /* (they play as for a Call, but the test makes it, --at) */
  int dug = 0, t, clash_at = 0;
  bool shared = false, verbose = getenv("SOAK_CLASH") != NULL;
  float clash_mana[2] = { 0 };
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
    if (power >= 0 && t == at * GS_TPS) {
      /* the rival's most crowded ground */
      int best = -1;
      for (int i = 0; i < g->nst; i++) {
        int n, p, o;
        if (!g->st[i].alive || g->st[i].faction != 1 - struck) continue;
        gs_power_hits(g, struck, GS_POWER_R[power] > 0 ? power : GS_P_QUAKE, (float)g->st[i].tx + 0.5f, (float)g->st[i].tz + 0.5f, &n, &p, &o);
        if (p > best) best = p, px = g->st[i].tx, pz = g->st[i].tz;
      }
      report(t, px, pz);
      g->mana[struck] = !strcmp(answer, "poor") ? GS_POWER_PRICE[power] - 1 : GS_MANA_MAX;
      for (int i = 0; i < g->nst && struck; i++) /* the player's homes about the place, as they stand now */
        if (g->st[i].alive && !g->st[i].faction && abs(g->st[i].tx - px) <= 9 && abs(g->st[i].tz - pz) <= 9 && NSTOOD < 64) STOOD[NSTOOD][0] = g->st[i].tx, STOOD[NSTOOD++][1] = g->st[i].tz;
      if (strcmp(answer, "none")) { int r = gs_cast(g, struck, power, (float)px + 0.5f, (float)pz + 0.5f); printf("{\"cast\":%d,\"mana\":%.0f}\n", r, g->mana[struck]); }
      pl = rl = -1;
      gs_set_mode(g, 0, GS_MODE_SETTLE), gs_set_mode(g, 1, GS_MODE_SETTLE);
      if (struck) gs_set_mode(g, 0, GS_MODE_FIGHT); /* (the player's people are away at war: nobody stands by what falls) */
    }
    if (share >= 0 && t == at * GS_TPS) { /* called, and the minute gone: by whichever god was putting mana by for it, which pays for it */
      int by = R.pw_want == GS_P_CALL && (P.pw_want != GS_P_CALL || g->mana[1] > g->mana[0]) ? 1 : 0;
      if (by || P.pw_want == GS_P_CALL) g->mana[by] = fmaxf(0, g->mana[by] - GS_POWER_PRICE[GS_P_CALL]);
      g->rise_s = at, g->caller = (int8_t)by;
    }
    if (share >= 0 && g->phase == GS_CLASH && !shared) {
      shared = true;
      /* the same people in all, shared out so (a band or a home at a time, what is over to the next) */
      int all = g->pop[0] + g->pop[1];
      for (int f = 0; f < 2; f++) {
        float k = (float)all * (f ? 1 - share : share) / (float)(g->pop[f] ? g->pop[f] : 1), over = 0;
        g->pop[f] = 0;
        for (int i = 0; i < g->nwk + g->nst; i++) {
          bool wk = i < g->nwk;
          gs_walker *w = &g->wk[wk ? i : 0];
          gs_settle *s = &g->st[wk ? 0 : i - g->nwk];
          if (wk ? !w->alive || w->faction != f : !s->alive || s->faction != f) continue;
          float want = (float)(wk ? w->str : s->pop) * k + over;
          int n = (int)want < (wk ? 1 : 0) ? wk : (int)want;
          over = want - (float)n;
          if (wk) w->str = (int16_t)n;
          else s->pop = (int16_t)n;
          g->pop[f] += n;
        }
      }
      g->clash_all = g->pop[0] + g->pop[1];
      clash_mana[0] = g->mana[0], clash_mana[1] = g->mana[1];
      pl = level_of(then);
      if (pl >= 0) { uint32_t r = P.rng; gs_god_init(&P, g, 0, (gs_level)pl), P.rng = r; }
      if (rthen) { uint32_t r = R.rng; rl = level_of(rthen); if (rl >= 0) gs_god_init(&R, g, 1, (gs_level)rl), R.rng = r; }
    }
    if (shared && way >= 0) lay(g, way), way = -1;
    if (shared && hold && t > clash_at + 5 * GS_TPS && clash_at) {
      gs_set_flag(g, 0, (int)g->host[0].x, (int)g->host[0].z), gs_set_mode(g, 0, GS_MODE_FLAG);
      if (hold == 2) gs_set_flag(g, 1, (int)(g->host[1].x - g->host[1].dx * 6), (int)(g->host[1].z - g->host[1].dz * 6)), gs_set_mode(g, 1, GS_MODE_FLAG); /* (both stand, apart) */
      hold = 0;
    }
    if (g->phase == GS_CLASH && !clash_at) clash_at = t;
    if (verbose && g->phase == GS_CLASH && t % (5 * GS_TPS) == 0)
      printf("{\"clash_t\":%d,\"pop\":[%d,%d],\"here\":[%d,%d],\"bands\":[%d,%d],\"fighting\":[%d,%d],\"high\":%.2f,\"room\":[%.1f,%.1f],\"press\":[%.2f,%.2f],\"mana\":[%.0f,%.0f],\"at\":[[%.1f,%.1f],[%.1f,%.1f]],\"shaped\":[%d,%d],\"top\":%d}\n", (t - clash_at) / GS_TPS, g->pop[0], g->pop[1], g->host[0].str, g->host[1].str, g->host[0].n, g->host[1].n, g->host[0].contact, g->host[1].contact, g->high, g->host[0].room, g->host[1].room, g->host[0].press, g->host[1].press, g->mana[0], g->mana[1], g->host[0].x, g->host[0].z, g->host[1].x, g->host[1].z, g->shaped_by[0], g->shaped_by[1], g->h[GS_MID][GS_MID]);
    if (verbose && g->phase == GS_CLASH && getenv("SOAK_MAP") && t - clash_at == atoi(getenv("SOAK_MAP")) * GS_TPS) { /* where they all are: dry ground ., a band a digit (its rank) the player's, a letter the rival's */
      for (int z = GS_MID - 14; z < GS_MID + 14; z++) {
        for (int x = GS_MID - 34; x < GS_MID + 34; x++) {
          char c = g->w[z][x] > 0.2f ? '~' : g->w[z][x] > GS_WET ? '-' : g->occ[z][x] ? '#' : '.';
          for (int i = 0; i < g->nwk; i++)
            if (g->wk[i].alive && (int)g->wk[i].x == x && (int)g->wk[i].z == z) { int r = g->wk[i].rank < 0 ? 9 : g->wk[i].rank > 8 ? 8 : g->wk[i].rank; c = (char)((g->wk[i].faction ? 'a' : '0') + r); if (g->wk[i].state == GS_W_BATTLE) c = g->wk[i].faction ? 'X' : '*'; }
          putchar(c);
        }
        putchar('\n');
      }
    }
    if (power >= 0 && t > at * GS_TPS) answer_tick(g, answer, px, pz, t - at * GS_TPS);
    gs_tick(g);
    g->nev = 0;
    gs_hint hint = gs_hints_next(&hints, g);
    if (t % GS_TPS == 0) hint_s[hint]++;
    P.hint = hint, P.hint_power = hints.power;
    if (pl >= 0) gs_god_tick(&P, g);
    if (rl >= 0) gs_god_tick(&R, g);
    if (profile) {
      double d = ms() - t0;
      sum += d;
      if (t > 120 && d > worst) worst = d;
    }
    live++;
    if (g->mana[0] >= GS_MANA_MAX * 0.97f) full_mana++;
    if (g->phase == GS_CLASH && !clash_pop[0] && (share < 0 || shared)) clash_pop[0] = g->pop[0], clash_pop[1] = g->pop[1];
    if (met < 0 && g->foe_steps[0] < GS_FAR) met = t / GS_TPS;
    for (int i = GS_TIERS; i > max_tier; i--)
      if (g->tiers[0][i]) max_tier = i, first_tier[i] = t / GS_TPS;
    if (power >= 0) {
      if (t > at * GS_TPS && (t - at * GS_TPS) % (GS_TPS * every) == 0) report(t, px, pz);
      continue;
    }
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
#define C(f, p) g->casts[f][p]
#define S(f, p) g->struck[f][p]
  printf("{\"end\":1,\"seed\":%u,\"player\":\"%s\",\"rival\":\"%s\",\"winner\":%d,\"seconds\":%d,\"over\":%d,\"taken\":[%d,%d],\"peak\":[%d,%d],\"clash_pop\":[%d,%d],\"max_tier\":%d,\"first_tier\":[%d,%d,%d,%d,%d],"
         "\"hash\":%u,\"mana_full\":%.2f,\"met\":%d,\"clash\":%d,\"fought\":%.1f,\"met_after\":%.1f,\"left\":[%d,%d],\"clash_mana\":[%.0f,%.0f],\"hints\":[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d],\"casts\":[[%d,%d,%d,%d,%d,%d],[%d,%d,%d,%d,%d,%d]],\"struck\":[[%d,%d,%d,%d,%d],[%d,%d,%d,%d,%d]],\"worst_ms\":%.2f,\"mean_ms\":%.3f,\"caller\":%d,\"called\":%d}\n",
         seed, player, rival, (int)g->winner, t / GS_TPS, g->phase == GS_OVER, g->taken_by[0], g->taken_by[1], (int)g->peak[0], (int)g->peak[1], clash_pop[0], clash_pop[1], max_tier, first_tier[1], first_tier[2], first_tier[3],
         first_tier[4], first_tier[5], gs_hash(g), live ? (double)full_mana / live : 0, met, clash_pop[0] > 0, clash_at ? (double)(t - clash_at) / GS_TPS : 0, g->met_t ? (double)(g->met_t - clash_at) / GS_TPS : 0, g->pop[0], g->pop[1], clash_mana[0], clash_mana[1], hint_s[0], hint_s[1], hint_s[2], hint_s[3], hint_s[4],
         hint_s[5], hint_s[6], hint_s[7], hint_s[8], hint_s[9], hint_s[10],
         C(0, 0), C(0, 1), C(0, 2), C(0, 3), C(0, 4), C(0, 5), C(1, 0), C(1, 1), C(1, 2), C(1, 3), C(1, 4), C(1, 5), S(0, 0), S(0, 1), S(0, 2), S(0, 3), S(0, 4), S(1, 0), S(1, 1), S(1, 2), S(1, 3), S(1, 4), worst, live ? sum / live : 0, (int)g->caller, g->rise_s ? g->rise_s - GS_CALL_T : -1);
  return 0;
}
