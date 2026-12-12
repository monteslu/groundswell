/* Groundswell: shape the land, and your people do the rest.
 *
 *   play     the d-pad or the left stick (alike) moves the cursor over the land, and the view follows when it nears
 *            the edge. A held raises the ground at the cursor, B held lowers it, faster the longer. X goes round:
 *            the bottom bar (the follower modes, the powers, the rally flag, the level tool), then the small map in the
 *            corner (it grows; its cursor moves fast; A jumps the view there), then the land again; B goes back to the land
 *            from either. Time slows while there. Y jumps to the next point of interest; the shoulders step the view out and
 *            in (close, normal, wide); start pauses. A tap on the small map goes there. A match is against the rival god (god.c), chosen as it begins. The keyboard is pad 0 (every host maps it); a touch host draws the pad, and the bar can be tapped.
 *   groundswell_auto plays itself through the same pad with the newcomer bot (god.c): the hints on the screen and nothing else.
 * Debug commands: "goto <x> <z>", "mana <n>", "level <x> <z> <r> <h>" (flatten a square), "mode <0..3>",
 * "flag <x> <z>", "quarter <n>", "seed <n>", "speed <n>" (rules ticks a frame tick), "rival <0..2|none>", "clock
 * <seconds>" (the match's time on: it brings nothing, only The Call does), "fate <0|1>" (everyone else's people gone). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/gpu.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "battle.h"
#include "campaign.h"
#include "fx.h"
#include "god.h"
#include "miniature.h"
#include "hud.h"
#include "look.h"
#include "pad_prompts.h"
#include "powers.h"
#include "sim.h"
#include "sound.h"
#include "view.h"

#ifndef GROUNDSWELL_AUTOPILOT
#define GROUNDSWELL_AUTOPILOT 0
#endif

typedef enum { F_MAP, F_BAR, F_MINI, F_ROUND, F_CHART, F_END } focus_t; /* F_MAP: the land; F_MINI: the small map in the corner; F_ROUND: the panel that begins and ends a match; F_CHART: the campaign's map; F_END: its ending */

static struct {
  gs_world g;
  bool in_match, built;
  cw_action mv[4], raise, lower, bar, poi, view_out, view_in;
  /* the cursor, the view, the focus */
  float cur_x, cur_z, cam_x, cam_z;
  int quarter;                      /* the view's quarter turns (a debug command's: play looks one way) */
  int step;                         /* how near the view is: 0 close, 1 normal, 2 wide */
  float zoom;                       /* and on its way there: the eye's distance against the normal's */
  focus_t focus;
  int going;                        /* where the picture fades to (a GO_), 0 nowhere */
  float fade;                       /* 0..1: how dark it is on the way */
  bool look_now;                    /* the world has just been made: its look comes at once */
  float said_t;                     /* seconds a word of the families has still to show */
  int item;
  bool placing, levelling;          /* the flag tool, the level tool */
  int power;                        /* the power being aimed (gs_power), or -1 */
  int omen;                         /* the rival's power last warned of: 1 + which, 0 none */
  char said[160];                   /* a hint made up as it goes */
  int lev_x, lev_z, lev_h;          /* the level tool's square */
  bool lev_on;                      /* its button is down */
  int shape_px, shape_pz;           /* the point the press is on */
  int doomed;                       /* the home that would fall (guard > 0) */
  float guard;                      /* how long the button has been held on a home of the player's own, 0..1 */
  int barred_t;                     /* counts down from a refusal for want of reach: the edge of it shows */
  gs_god rival;
  bool has_rival;
  int level;                        /* the rival's */
  int mini;                         /* the miniature blur (Settings): 0 or 1 */
  gs_hints hints;
  int stones; /* how many stones the families brought here (the view's first) */
  gs_hint hint;
  int32_t over_t;                   /* ticks since the match ended */
  const char *banner, *banner2;
  float banner_a;
  int hold_t;                       /* ticks the cursor has moved */
  int shape_dir, shape_wait, shape_n; /* the shaping hold */
  int poi_i;
  float map_x, map_z;
  int slow;                         /* counts ticks in the bar (the rules run one in four) */
  uint32_t ticks;
  /* hints and warnings */
  const char *warn;
  float warn_a;
  char tip1[96], tip2[96];
  float tip_x, tip_y;
  gv_ui ui;
  /* debug fields */
  int32_t d_playing, d_pop, d_rival, d_settles, d_walkers, d_mana, d_mode, d_flag, d_fx, d_fz, d_cx, d_cz, d_quarter, d_step, d_focus, d_item, d_tick, d_shaped,
      d_tier_max, d_tiers[GS_TIERS + 1], d_leader, d_placing, d_chunks_land, d_chunks_water, d_inst_walkers, d_inst_bld, d_inst_trees, d_drowned,
      d_battles, d_warn, d_moved, d_settled, d_hash_lo, d_levelling, d_level, d_phase, d_winner, d_intent, d_hint, d_left, d_reach, d_taken0, d_taken1, d_rival_homes, d_guard,
      d_met, d_people, d_world, d_at;
  float d_hand_x, d_hand_z;
  float d_cur_x, d_cur_z;
  int32_t d_shaped_mine;
  uint32_t d_hash;
} G;

static cw_font serif, sans;
static bool no_minimap; /* (the part command: what the small map costs) */

static void bot_reset(void);
static void clamp_cam(void);
static void jump_to(float x, float z);
/* where the game can go, through a fade to black and back: a world of the campaign (GO_WORLD + which) */
enum { GO_NOWHERE, GO_CHART, GO_SINGLE, GO_END, GO_WORLD };
static void go(int where) { if (!G.going) G.going = where; }
static void pause_menu(void);
static void save(void) { gc_keep(), cw_shell_save_commit(); }
/* ── the match ───────────────────────────────────────────────────────── */
static void enter(void);
static void begin(uint32_t seed) {
  if (!seed) seed = 0x51f1e1du ^ (G.ticks * 2654435761u);
  gc_none();
  gs_new(&G.g, seed);
  enter();
  const char *lv = cw_test_env("GROUNDSWELL_RIVAL"); /* a test's rival: 0 to 2, or none */
  if (lv && *lv >= '0' && *lv <= '2') G.level = *lv - '0';
  G.has_rival = GS_MATCH && (!lv || strcmp(lv, "none"));
  gs_god_init(&G.rival, &G.g, 1, (gs_level)G.level);
}
/* the world is made: the player's place in it, and nothing said or done yet */
static void enter(void) {
  G.in_match = true, G.has_rival = true, G.look_now = true;
  G.cam_x = G.g.start_x[0], G.cam_z = G.g.start_z[0];
  G.cur_x = G.cam_x + 4.5f, G.cur_z = G.cam_z + 0.5f;
  G.quarter = 0, G.step = 1, G.zoom = 1, G.item = HUD_MODE0, G.placing = G.levelling = false, G.power = -1, G.omen = 0;
  G.focus = !GS_MATCH || GROUNDSWELL_AUTOPILOT || cw_test_env("GROUNDSWELL_STAGE") ? F_MAP : F_ROUND;
  G.hold_t = G.shape_dir = G.shape_wait = G.shape_n = 0;
  G.warn = NULL, G.warn_a = 0, G.banner = NULL, G.banner_a = 0, G.guard = 0, G.over_t = 0;
  memset(&G.hints, 0, sizeof G.hints);
  if (!hud_has(&G.g, G.item)) G.item = HUD_LEVEL;
  G.said_t = 0;
  bot_reset();
  gv_reset(), G.stones = 0;
  pause_menu();
}
static void begin_world(int w) {
  gc_begin(&G.g, &G.rival, w);
  enter();
  float xz[12][2];
  int fresh, n = gc_stones(&G.g, xz, 12, &fresh);
  for (int i = 0; i < n; i++) gv_stone(xz[i][0], xz[i][1], i < fresh && i < 2);
  G.stones = n;
}
static float CHART_Z = 3.2f; /* how far off the eye is over the campaign's map */
static void chart_at(float *x, float *z) { /* where it looks: the island a little above the middle */
  *x = (float)GW_AT[gc_map_at()][0] + 4.0f, *z = (float)GW_AT[gc_map_at()][1] + 4.0f;
}
static void open_chart(void) {
  gc_map(&G.g);
  enter();
  G.has_rival = false, G.focus = F_CHART, G.zoom = CHART_Z;
  chart_at(&G.cam_x, &G.cam_z);
  clamp_cam();
}
/* the ending's scene: a town of theirs by the shore, in the evening */
static void open_ending(void) {
  gc_none();
  gs_new(&G.g, 7);
  enter();
  gs_showcase(&G.g, 62, 128, false);
  gv_reset();
  G.has_rival = false, G.focus = F_END;
  jump_to(63.5f, 128.5f);
  gc_end_begin();
  save();
  pause_menu();
}
static void start(int players, void *u) {
  (void)players, (void)u;
  const char *w = cw_test_env("GROUNDSWELL_WORLD"); /* a test's: straight into a world (1 to 20) */
  if (w && atoi(w) >= 1 && atoi(w) <= GW_WORLDS) { begin_world(atoi(w) - 1); return; }
  if (GROUNDSWELL_AUTOPILOT || cw_test_env("GROUNDSWELL_STAGE")) begin(0);
  else open_chart();
}
static void shell_quit(void *u) { (void)u; G.in_match = false; }
static void draw_background(cw_shell_screen s, cw_vec2 canvas, void *u) { (void)s, (void)canvas, (void)u; } /* the world shows through */
static void pause_menu(void) {
  static const char *const CHART[2] = { NULL, NULL }, *const WORLD[2] = { "Start this world again", "The map" }, *const SINGLE[2] = { "New world", "The map" };
  const char *const *it = G.focus == F_CHART || G.focus == F_END ? CHART : gc_world() >= 0 ? WORLD : SINGLE;
  cw_shell_set_pause_items(it);
}
static void pause_item(int index, void *u) {
  (void)u;
  if (!G.in_match) return;
  if (index == 1) go(GO_CHART);
  else if (gc_world() >= 0) go(GO_WORLD + gc_world());
  else begin(0);
}

static const char *const OFF_ON[2] = { "Off", "On" };
static const char *const RIVALS[GS_LEVELS] = { "Gentle", "Fair", "Fierce" };
static const cw_shell_setting SETTINGS[2] = { { "Rival", "rival", &G.level, RIVALS, GS_LEVELS }, { "Miniature blur", "miniature", &G.mini, OFF_ON, 2 } };
static void warn(const char *s) { G.warn = s, G.warn_a = 3.5f, G.d_warn++; }
static void banner(const char *a, const char *b) { G.banner = a, G.banner2 = b, G.banner_a = 7.0f; }

/* ── the cursor ──────────────────────────────────────────────────────── */
static void ground_dirs(float *rx, float *rz, float *fx, float *fz) {
  float yaw = 0.78539816f + (float)G.quarter * 1.57079633f;
  *fx = -sinf(yaw), *fz = -cosf(yaw);
  *rx = -*fz, *rz = *fx;
}
/* near something worth slowing for: a settlement, the flag, the leader */
static bool near_target(void) {
  const gs_world *g = &G.g;
  if (g->flag_set[0]) {
    float dx = G.cur_x - ((float)g->flag_x[0] + 0.5f), dz = G.cur_z - ((float)g->flag_z[0] + 0.5f);
    if (dx * dx + dz * dz < 2.0f) return true;
  }
  int tx = (int)G.cur_x, tz = (int)G.cur_z;
  for (int z = tz - 1; z <= tz + 1; z++)
    for (int x = tx - 1; x <= tx + 1; x++)
      if (x >= 0 && z >= 0 && x < GS_W && z < GS_W && g->occ[z][x]) return true;
  int L = g->leader[0];
  if (L >= 0 && g->wk[L].alive) {
    float dx = G.cur_x - g->wk[L].x, dz = G.cur_z - g->wk[L].z;
    if (dx * dx + dz * dz < 2.0f) return true;
  }
  return false;
}
static void clamp_cam(void) {
  G.cam_x = fminf(fmaxf(G.cam_x, 8), GS_W - 8), G.cam_z = fminf(fmaxf(G.cam_z, 8), GS_W - 8);
}
static void move_cursor(cw_vec2 v, float dt) {
  float mag = sqrtf(v.x * v.x + v.y * v.y);
  if (mag < 0.05f) { G.hold_t = 0; return; }
  if (mag > 1) v.x /= mag, v.y /= mag, mag = 1;
  G.hold_t++;
  G.d_moved++;
  float ramp = fminf(1, (float)G.hold_t / 40.0f);
  float speed = (4.5f + 13.0f * ramp * ramp) * mag * (0.45f + 0.55f * G.zoom);
  if (near_target()) speed *= 0.5f;
  float rx, rz, fx, fz;
  ground_dirs(&rx, &rz, &fx, &fz);
  G.cur_x += (rx * v.x - fx * v.y) * speed * dt;
  G.cur_z += (rz * v.x - fz * v.y) * speed * dt;
  G.cur_x = fminf(fmaxf(G.cur_x, 1.0f), GS_W - 1.01f), G.cur_z = fminf(fmaxf(G.cur_z, 1.0f), GS_W - 1.01f);
}
/* the view follows the cursor near its edge: the cursor stays in a box in the view's own directions */
static void edge_scroll(void) {
  float rx, rz, fx, fz;
  ground_dirs(&rx, &rz, &fx, &fz);
  float dx = G.cur_x - G.cam_x, dz = G.cur_z - G.cam_z;
  float a = dx * rx + dz * rz, b = dx * fx + dz * fz; /* right, forward */
  const float RX = 8.0f * G.zoom, FWD = 5.5f * G.zoom, BACK = 3.2f * G.zoom;
  float ox = a > RX ? a - RX : a < -RX ? a + RX : 0, ob = b > FWD ? b - FWD : b < -BACK ? b + BACK : 0;
  G.cam_x += rx * ox + fx * ob, G.cam_z += rz * ox + fz * ob;
  clamp_cam();
}
/* the view steps in or out about the cursor, which stays where it is on the screen and on the land */
static void zoom_tick(void) {
  static const float STEP[3] = { 0.28f, 1.0f, 1.8f };
  float to = STEP[G.step], was = G.zoom;
  G.zoom += (to - G.zoom) * 0.12f;
  if (fabsf(to - G.zoom) < 0.002f) G.zoom = to;
  if (G.zoom == was) return;
  G.cam_x = G.cur_x + (G.cam_x - G.cur_x) * G.zoom / was, G.cam_z = G.cur_z + (G.cam_z - G.cur_z) * G.zoom / was;
  clamp_cam();
}
static void jump_to(float x, float z) {
  G.cur_x = x, G.cur_z = z, G.cam_x = x, G.cam_z = z;
  clamp_cam();
}
/* the next place worth looking at: the flag, the leader, a battle, the people's biggest settlements, the rival's */
static void next_poi(void) {
  const gs_world *g = &G.g;
  float px[64], pz[64];
  int n = 0, threats;
  /* what is being done to the player's people, first of all */
  if (g->phase == GS_CLASH && g->host[0].n) px[n] = g->host[0].x - g->host[0].dx, pz[n] = g->host[0].z - g->host[0].dz, n++; /* (the player's host, before anything) */
  if (G.has_rival && G.rival.pw >= 0 && GS_POWER_R[G.rival.pw] > 0 && gs_god_gathers(&G.rival) > 0) px[n] = G.rival.pw_x, pz[n] = G.rival.pw_z, n++;
  for (int i = 0; i < GS_ACTS; i++)
    if (g->act[i].on && g->act[i].f == 1 && GS_POWER_R[g->act[i].power] > 0 && gs_act_age(g, &g->act[i]) < 12 * GS_TPS) px[n] = (float)g->act[i].x, pz[n] = (float)g->act[i].z, n++;
  threats = n;
  for (int i = 0; i < g->nwk && n < 10; i++)
    if (g->wk[i].alive && g->wk[i].hero) px[n] = g->wk[i].x, pz[n] = g->wk[i].z, n++;
  if (g->flag_set[0]) px[n] = (float)g->flag_x[0] + 0.5f, pz[n] = (float)g->flag_z[0] + 0.5f, n++;
  int L = g->leader[0];
  if (L >= 0 && g->wk[L].alive) px[n] = g->wk[L].x, pz[n] = g->wk[L].z, n++;
  for (int i = 0; i < g->nwk && n < 12; i++) {
    const gs_walker *w = &g->wk[i];
    if (w->alive && w->faction == 0 && w->state == GS_W_BATTLE) px[n] = w->x, pz[n] = w->z, n++;
  }
  /* the people's settlements by tier, biggest first (each tier's first few) */
  for (int t = GS_TIERS; t >= 1; t--) {
    int k = 0;
    for (int i = 0; i < g->nst && k < 4 && n < 40; i++)
      if (g->st[i].alive && g->st[i].faction == 0 && g->st[i].tier == t) px[n] = (float)g->st[i].tx + 0.5f, pz[n] = (float)g->st[i].tz + 0.5f, n++, k++;
  }
  for (int i = 0, k = 0; i < g->nst && k < 2 && n < 60; i++)
    if (g->st[i].alive && g->st[i].faction == 1 && g->st[i].tier >= 3) px[n] = (float)g->st[i].tx + 0.5f, pz[n] = (float)g->st[i].tz + 0.5f, n++, k++;
  if (G.has_rival && n < 62 && G.ui.hand) px[n] = G.rival.x, pz[n] = G.rival.z, n++; /* the rival at work */
  if (g->phase >= GS_OMEN && n < 63) px[n] = pz[n] = GS_MID, n++;
  if (!n) return;
  G.poi_i = (G.poi_i + 1) % n;
  if (threats && (fabsf(px[0] - G.cur_x) > 3 || fabsf(pz[0] - G.cur_z) > 3)) G.poi_i = 0;
  jump_to(px[G.poi_i], pz[G.poi_i]);
}

/* ── shaping ─────────────────────────────────────────────────────────── */
static void refused(int why) {
  if (why == GS_NO_MANA) warn("Not enough mana: your people's faith fills the bar.");
  else if (why == GS_NO_REACH) G.barred_t = 100, warn("None of your people are near enough: you shape the land inside the blue edge.");
  else if (why == GS_NO_THEIRS) warn("The rival's fields will not move for you.");
}
#define PRESS_MOST 3 /* levels */
#define GUARD_T 100 /* ticks of holding before a home of the player's own falls */
static void shape_hold(void) {
  bool up = cw_action_pressed(0, G.raise), dn = cw_action_pressed(0, G.lower);
  int dir = up == dn ? 0 : up ? 1 : -1;
  if (dir != G.shape_dir) G.shape_dir = dir, G.shape_wait = 0, G.shape_n = 0, G.guard = 0;
  if (!dir) { G.guard = 0; return; }
  if (G.shape_wait > 0) { G.shape_wait--; return; }
  int px = (int)lroundf(G.cur_x), pz = (int)lroundf(G.cur_z);
  /* a press heaves or digs so far and no further (its slopes widen with every level): the next press goes on */
  if (G.shape_n >= PRESS_MOST && px == G.shape_px && pz == G.shape_pz) return;
  if (px != G.shape_px || pz != G.shape_pz) G.shape_px = px, G.shape_pz = pz, G.shape_n = G.shape_n < 2 ? G.shape_n : 2;
  bool felled = G.guard >= 1;
  int r = gs_shape(&G.g, 0, px, pz, dir, felled);
  if (r > 0) {
    G.shape_n++;
    cw_input_rumble(0, 0.25f, 0.12f, 60);
    /* faster the longer it is held */
    G.shape_wait = G.shape_n < 2 ? 18 : G.shape_n < 4 ? 12 : G.shape_n < 8 ? 8 : 5;
    if (felled) G.shape_wait = 40;
    G.guard = 0;
  } else if (r == GS_NO_OWN) {
    /* a home of the player's own would fall: only a long, felt press does it */
    G.doomed = gs_shape_falls();
    G.guard = fminf(1, G.guard + 1.0f / GUARD_T);
    if (G.guard > 0.28f && G.guard < 0.28f + 1.5f / GUARD_T) warn("That pulls down your own home. Keep holding if you mean it.");
    if (G.ticks % 12 == 0) cw_input_rumble(0, 0.15f + 0.6f * G.guard, 0.1f, 90);
  } else {
    refused(r);
    G.guard = 0;
    G.shape_wait = r == GS_NO_MOVE ? 10 : 40; /* (the top of the world, or its rim; or a refusal) */
  }
}
/* the level tool: the square of tiles under the cursor, or a home's own when it is near one, brought to one height */
static void level_square(void) {
  const gs_world *g = &G.g;
  int tx = (int)G.cur_x, tz = (int)G.cur_z, best = -1;
  float bd = 2.6f * 2.6f;
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive || s->faction != 0) continue;
    float dx = (float)s->tx + 0.5f - G.cur_x, dz = (float)s->tz + 0.5f - G.cur_z, d = dx * dx + dz * dz;
    if (d < bd) bd = d, best = i;
  }
  if (best >= 0) G.lev_x = g->st[best].tx, G.lev_z = g->st[best].tz, G.lev_h = g->st[best].h;
  else {
    G.lev_x = tx, G.lev_z = tz;
    G.lev_h = g->h[(int)lroundf(G.cur_z)][(int)lroundf(G.cur_x)];
    if (G.lev_h < 1) G.lev_h = 1;
  }
}
static void level_hold(void) {
  bool down = cw_action_pressed(0, G.raise);
  if (!down) G.lev_on = false;
  if (!G.lev_on) level_square(); /* (the square stays put while the button is down) */
  if (!down) { G.shape_dir = 0; return; }
  G.lev_on = true;
  if (G.shape_wait > 0) { G.shape_wait--; return; }
  int px, pz, dir, blocked = 0;
  if (!gs_level_next(&G.g, 0, G.lev_x, G.lev_z, 2, G.lev_h, false, G.cur_x, G.cur_z, &px, &pz, &dir, NULL)) {
    if (G.shape_dir) cw_input_rumble(0, 0.4f, 0.1f, 140); /* done */
    else {
      gs_level_next(&G.g, 0, G.lev_x, G.lev_z, 2, G.lev_h, false, G.cur_x, G.cur_z, &px, &pz, &dir, &blocked);
      if (blocked && !gs_reach(&G.g, 0, G.lev_x, G.lev_z)) refused(GS_NO_REACH), G.shape_wait = 60;
    }
    G.shape_dir = 0;
    return;
  }
  int r = gs_shape(&G.g, 0, px, pz, dir, false);
  if (r > 0) G.shape_dir = dir ? dir : 1, G.shape_wait = 3, cw_input_rumble(0, 0.15f, 0.08f, 40);
  else refused(r), G.shape_dir = 0, G.shape_wait = 40;
}

/* ── the bar ─────────────────────────────────────────────────────────── */
static void power_refused(int why, int p) {
  static char s[96];
  if (why == GS_NO_MANA) snprintf(s, sizeof s, "%s takes %d mana: your people's faith fills the bar.", GS_POWER_NAME[p], (int)GS_POWER_PRICE[p]);
  else if (why == GS_NO_MERCY) snprintf(s, sizeof s, "They have hardly a home left: finish it with your people.");
  else if (why == GS_NO_WAY) snprintf(s, sizeof s, "A champion needs a way on dry land to the rival.");
  else if (why == GS_NO_PLACE) snprintf(s, sizeof s, "Too near the edge of the world.");
  else if (p == GS_P_CALL) snprintf(s, sizeof s, "It is too soon, or too late, to call the Groundswell.");
  else snprintf(s, sizeof s, "One is already at work in the world.");
  warn(s);
}
static void use_item(int i) {
  if (i >= HUD_MODE0 && i <= HUD_MODE3) {
    if (G.g.phase == GS_CLASH && i != HUD_MODE2 && i != HUD_MODE3) { warn("In the last battle they hear two things: Fight, and Rally at your flag."); return; }
    gs_set_mode(&G.g, 0, (gs_mode)(i - HUD_MODE0));
    if (i == HUD_MODE3 && !G.g.flag_set[0]) warn("Plant the rally flag first: {bar}, then the flag.");
    cw_input_rumble(0, 0.2f, 0.2f, 60);
  } else if (i == HUD_FLAG) {
    G.placing = true, G.levelling = false, G.focus = F_MAP;
  } else if (i == HUD_LEVEL) {
    G.levelling = true, G.placing = false, G.lev_on = false, G.focus = F_MAP;
  } else if (i == HUD_MAP) {
    G.focus = F_MINI, G.map_x = G.cur_x, G.map_z = G.cur_z;
  } else {
    int r = gs_power_test(&G.g, 0, i, GS_MID, GS_MID);
    if (r <= 0) { power_refused(r, i); return; }
    G.power = i, G.placing = G.levelling = false, G.focus = F_MAP;
    cw_input_rumble(0, 0.2f, 0.2f, 60);
  }
}
static void cast_power(void) {
  int r = gs_cast(&G.g, 0, G.power, G.cur_x, G.cur_z);
  if (r <= 0) { power_refused(r, G.power); return; }
  G.power = -1;
  cw_input_rumble(0, 0.6f, 0.5f, 260);
}
static void plant_flag(void) {
  gs_set_flag(&G.g, 0, (int)G.cur_x, (int)G.cur_z);
  /* planting it calls the people (the mode can be changed in the bar) */
  gs_set_mode(&G.g, 0, GS_MODE_FLAG);
  G.placing = false;
  cw_input_rumble(0, 0.4f, 0.3f, 120);
}

/* ── the hints: which one is god.c's (gs_hints_next), so the newcomer bot reads what the player does ── */
static const char *hint_text(void) {
  if (G.focus >= F_ROUND) return NULL;
  if (G.power >= 0 && G.focus == F_MAP) {
    int homes, people, own;
    gs_power_hits(&G.g, 0, G.power, G.cur_x, G.cur_z, &homes, &people, &own);
    if (GS_POWER_R[G.power] > 0 || G.power == GS_P_TIDE) {
      char mine[48] = "";
      if (own) snprintf(mine, sizeof mine, ", and %d of YOUR OWN", own);
      if (G.g.phase == GS_CLASH) snprintf(G.said, sizeof G.said, "%s here: %d of the rival's people%s.   {raise} cast for %d mana   {lower} cancel", GS_POWER_NAME[G.power], people, own ? ", and some of YOUR OWN" : "", (int)GS_POWER_PRICE[G.power]);
      else snprintf(G.said, sizeof G.said, "%s here: %d of the rival's homes%s.   {raise} cast for %d mana   {lower} cancel", G.power == GS_P_TIDE ? "Drowns all that is blue" : GS_POWER_NAME[G.power], homes, mine, (int)GS_POWER_PRICE[G.power]);
    } else snprintf(G.said, sizeof G.said, "%s: %s.   {raise} cast for %d mana   {lower} cancel", GS_POWER_NAME[G.power], GS_POWER_SAYS[G.power], (int)GS_POWER_PRICE[G.power]);
    return G.said;
  }
  if (G.placing) return "Move to where you want them, then {raise} plants the flag.  {lower} cancels.";
  if (G.levelling) return "Hold {raise} to level the square.  {lower} puts the tool away.";
  if (G.focus == F_BAR) return "{move_left|move_right} choose   {raise} use   {lower} back to the land   {bar} the map";
  if (G.focus == F_MINI) return "{move_left|move_right|move_up|move_down} pick a place on the map   {raise} go there   {lower} back to the land";
  switch (G.hint) {
  case GS_HINT_SHAPE: return "Hold {raise} to raise the land, hold {lower} to lower it.";
  case GS_HINT_FLATTEN: return "Level and clear the ground round your homes: each tile is a field, and more fields make a bigger home.";
  case GS_HINT_ROOM: return "Your homes are full. Level new ground near them, and your people will settle it.";
  case GS_HINT_FLAG: return "{bar}, then choose the flag: plant it and your people walk to it.";
  case GS_HINT_SETTLE: return "Choose Settle in the bar ({bar}) so your people spread out again.";
  case GS_HINT_BRIDGE: return "Raise a bridge of land across the sea, toward the red arrow. Your people will follow.";
  case GS_HINT_FIGHT: return "You are stronger than the rival: choose Fight in the bar ({bar}).";
  case GS_HINT_FEW: return "The rival has more people. Level more ground for yours: {bar}, then Level.";
  case GS_HINT_OMEN:
    if (G.g.phase == GS_RISING) return "Save your mana: you can shape the land under the last battle.";
    return G.g.caller == 1 ? "The rival has called the last battle: the hill rises in a minute. Grow all the people you can." : "You called the last battle: the hill rises in a minute. Grow all the people you can.";
  case GS_HINT_CALL: return "You have more people than the rival. Cast The Call ({bar}), and the last battle comes.";
  case GS_HINT_POWER:
    snprintf(G.said, sizeof G.said, "You can cast %s: %s. {bar}, then choose it.", GS_POWER_NAME[G.hints.power], GS_POWER_SAYS[G.hints.power]);
    return G.said;
  case GS_HINT_SAVE:
    snprintf(G.said, sizeof G.said, "Save your mana for the %s: %d of %d.", strncmp(GS_POWER_NAME[G.hints.power], "The ", 4) ? GS_POWER_NAME[G.hints.power] : GS_POWER_NAME[G.hints.power] + 4, (int)G.g.mana[0], (int)GS_POWER_PRICE[G.hints.power]);
    return G.said;
  case GS_HINT_DRAIN: return "A bog is swallowing your home! {bar}, then Level: drain the ground round it.";
  case GS_HINT_CLASH: {
    const gs_world *g = &G.g;
    const gs_host *h = &g->host[0];
    float dx = G.cur_x - h->x, dz = G.cur_z - h->z;
    bool muster = gs_muster_left(g) > 0;
    if (dx * dx + dz * dz > 18 * 18) return "{poi} takes you to your people at the hill.";
    if (muster && (g->tools & GS_TOOL_FLAG) && !gs_holds(g, 0)) return "{bar}, then the flag: plant it on the hilltop, and your people will hold the high ground.";
    if (g->high > 0.9f || (g->high > 0.35f && g->tick / (6 * GS_TPS) % 2)) {
      for (int k = 0; k < GS_P_TIDE; k++)
        if (gs_power_test(g, 0, k, GS_MID, GS_MID) > 0) { snprintf(G.said, sizeof G.said, "You can still cast a power on their ranks: {bar}, then %s.", GS_POWER_NAME[k]); return G.said; }
      return "You have the higher ground: whoever stands higher strikes harder.";
    }
    if (g->host[0].n * 5 < g->host[1].n * 4 && g->host[1].press > 0.85f && g->mana[0] >= 20 && g->tick / (8 * GS_TPS) % 2) return "They are more than you: let the sea in on both sides with {lower}, and they cannot all get at you.";
    if (g->mana[0] >= 20) return "Hold {raise} on your own people: whoever stands higher strikes harder.";
    return "The last people standing win.";
  }
  default: return NULL;
  }
}

/* the hint as it is shown: one the player did not ask for (the hints, the last battle's advice) changes at most once a
 * second, and only to one that has held for a quarter of one, so no rule on the edge of a threshold can make it flicker
 * (no strobe). Its numbers (mana saved) still count as they come. What the player asked for (a power aimed, the flag, the
 * Level tool, the bar) shows at once. Counted in frames drawn. */
static void hint_key(const char *s, char *k, size_t n) {
  size_t j = 0;
  for (; s && *s && j + 1 < n; s++)
    if (*s < '0' || *s > '9') k[j++] = *s;
  k[j] = 0;
}
static const char *held_hint(void) {
  static char shown[256], shown_key[256], cand_key[256], now_key[256];
  static bool any, cand_any;
  static uint32_t frame, shown_at, cand_at;
  frame++;
  const char *s = hint_text();
  bool asked = G.focus < F_ROUND && ((G.power >= 0 && G.focus == F_MAP) || G.placing || G.levelling || G.focus == F_BAR || G.focus == F_MINI);
  hint_key(s, now_key, sizeof now_key);
  if ((s != NULL) != cand_any || strcmp(now_key, cand_key)) memcpy(cand_key, now_key, sizeof cand_key), cand_any = s != NULL, cand_at = frame;
  bool same = (s != NULL) == any && !strcmp(now_key, shown_key);
  if (asked || G.focus >= F_ROUND || same || (frame - cand_at >= 15 && frame - shown_at >= 60)) {
    if (!same) shown_at = asked ? frame - 60 : frame; /* (what was asked for may go at once) */
    any = s != NULL, memcpy(shown_key, now_key, sizeof shown_key);
    if (s) snprintf(shown, sizeof shown, "%s", s);
  }
  return any ? shown : NULL;
}

/* ── the tick ────────────────────────────────────────────────────────── */
static void publish(void) {
  const gs_world *g = &G.g;
  G.d_playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  G.d_pop = g->pop[0], G.d_rival = g->pop[1], G.d_settles = g->settles[0], G.d_walkers = g->walkers[0], G.d_mana = (int32_t)g->mana[0];
  G.d_mode = (int32_t)g->mode[0], G.d_flag = g->flag_set[0], G.d_fx = g->flag_x[0], G.d_fz = g->flag_z[0];
  G.d_cx = (int32_t)lroundf(G.cur_x), G.d_cz = (int32_t)lroundf(G.cur_z), G.d_quarter = G.quarter, G.d_step = G.step, G.d_focus = (int32_t)G.focus, G.d_item = G.item;
  G.d_tick = (int32_t)g->tick, G.d_shaped = g->shaped_points, G.d_shaped_mine = g->shaped_by[0], G.d_placing = G.placing;
  G.d_tier_max = 0;
  for (int t = 0; t <= GS_TIERS; t++) {
    G.d_tiers[t] = g->tiers[0][t];
    if (g->tiers[0][t]) G.d_tier_max = t;
  }
  G.d_levelling = G.levelling, G.d_level = G.level, G.d_phase = g->phase, G.d_winner = g->winner, G.d_intent = (int32_t)G.rival.intent, G.d_hint = (int32_t)G.hint;
  G.d_left = gs_seconds_left(g), G.d_taken0 = g->taken_by[0], G.d_taken1 = g->taken_by[1], G.d_rival_homes = g->settles[1], G.d_guard = (int32_t)(G.guard * 100);
  G.d_reach = gs_reach(g, 0, (int)lroundf(G.cur_x), (int)lroundf(G.cur_z)), G.d_met = g->foe_steps[0] < GS_FAR;
  G.d_hand_x = G.rival.x, G.d_hand_z = G.rival.z;
  G.d_leader = g->leader[0], G.d_drowned = g->drowned_total, G.d_battles = g->battles, G.d_settled = g->settled_total;
  G.d_cur_x = G.cur_x, G.d_cur_z = G.cur_z;
  if ((g->tick % 30) == 0) G.d_hash = gs_hash(g);
  G.d_people = gv_villagers(), G.d_world = gc_world() + 1, G.d_at = gc_map_at() + 1;
  gv_counts(&G.d_chunks_land, &G.d_chunks_water, &G.d_inst_walkers, &G.d_inst_bld, &G.d_inst_trees);
}

static int tick_scale = 1;
static bool churn;
static void sim_tick(void) {
  gs_tick(&G.g);
  gc_tick(&G.g);
  if (G.has_rival) gs_god_tick(&G.rival, &G.g);
  G.hint = gs_hints_next(&G.hints, &G.g);
  gv_events(&G.g);
  if (G.g.phase == GS_OVER && G.focus != F_CHART && ++G.over_t == 1 && gc_world() >= 0) gc_over(&G.g), save();
  for (int i = 0; i < G.g.nev; i++) {
    const gs_event *e = &G.g.ev[i];
    if (e->kind == GS_EV_TIER && e->b > e->c && G.g.st[e->a].faction == 0) cw_input_rumble(0, 0.35f, 0.15f, 160);
    if (e->kind == GS_EV_RUIN && e->c == 0) {
      cw_input_rumble(0, 0.7f, 0.3f, 250);
      warn(e->b == 1 ? "The water took a home: live a step up from the sea." : e->b == 2 ? "The ground broke under a home of yours: level it, and they will build again."
           : e->b == 3 ? "The bog has swallowed a home of yours." : e->b == 4 ? "A home of yours has burned." : "A home fell: its ground is no longer level.");
    }
    if (e->kind == GS_EV_CAST && e->b == 1) {
      static char s[128];
      snprintf(s, sizeof s, GS_POWER_R[e->a] > 0 ? "The rival casts %s on your people! {poi} to see" : "The rival casts %s!", GS_POWER_NAME[e->a]);
      warn(s);
    }
    if (e->kind == GS_EV_HERO && e->b == 0 && G.focus == F_MAP) jump_to((float)e->x + 0.5f, (float)e->z + 0.5f); /* (the player sees who was chosen) */
    if (e->kind == GS_EV_HERO && G.g.phase == GS_CLASH) warn(e->b ? "The rival has a champion in the fight." : "Your champion goes into the fight.");
    else if (e->kind == GS_EV_HERO) warn(e->b ? "The rival's champion is coming: cut its road with water, or meet it together." : "Your champion sets out to burn the rival's homes.");
    if (e->kind == GS_EV_FALL && e->b == 1) warn(e->a ? "The rival's champion has fallen." : "Your champion has fallen.");
    if (e->kind == GS_EV_TAKEN && G.g.phase != GS_CLASH) {
      if (e->c == 0) cw_input_rumble(0, 0.7f, 0.3f, 250), warn("The rival has taken one of your homes.");
      else warn("Your people have taken a home of the rival's.");
    }
    if (e->kind == GS_EV_DROWN && e->a == 0) warn("Your people are drowning: raise dry land for them.");
    if (e->kind == GS_EV_BATTLE && G.warn_a <= 0 && G.g.phase != GS_CLASH) warn("Your people are fighting the rival's.");
    if (e->kind == GS_EV_PHASE) {
      cw_input_rumble(0, 0.5f, 0.5f, 500);
      if (e->a == GS_OMEN) banner("THE GROUNDSWELL IS COMING", G.g.caller == 1 ? "the rival has called it: in a minute a hill rises in the middle of the sea, and everyone fights for it" : "you have called it: in a minute a hill rises in the middle of the sea, and everyone fights for it");
      if (e->a == GS_RISING) banner("THE GROUNDSWELL", "the land heaves up out of the sea");
      if (e->a == GS_CLASH) banner("THE LAST BATTLE", "all the people of the world march to the hill: shape the land under them, and they will fight the better for it");
      if (e->a == GS_OVER) G.banner_a = 0;
    }
  }
  G.g.nev = 0;
}

/* a test's scene (GROUNDSWELL_STAGE=show: the program survey's, every kind of thing at once; or a debug command) */
static void stage_show(void) {
  gs_world *g = &G.g;
  int cx = g->start_x[0] + 2, cz = g->start_z[0] + 6;
  for (int z = cz - 14; z <= cz + 14; z++)
    for (int x = cx - 14; x <= cx + 14; x++) gs_set_height(g, x, z, x < cx - 6 ? 4 : x == cx - 6 ? 3 : 2);
  memset(g->reach, 255, sizeof g->reach);
  for (int t = 1; t <= GS_TIERS; t++) {
    for (int f = 0; f < 2; f++) {
      int s = gs_found(g, f, cx - 10 + t * 5 - (t >= 4 ? 0 : 1), cz - 9 + f * 12, 5);
      if (s >= 0) g->st[s].tier = (uint8_t)t, g->st[s].h = 2;
    }
  }
  gs_set_flag(g, 0, cx - 2, cz + 1), gs_set_flag(g, 1, cx + 6, cz - 2);
  for (int i = 0; i < 6; i++) gs_spawn_walker(g, 0, (float)cx - 4 + (float)i * 1.4f, (float)cz - 3.5f, 1 + i * i * 2);
  for (int i = 0; i < 4; i++) gs_spawn_walker(g, 1, (float)cx - 3 + (float)i * 1.2f, (float)cz - 3.1f, 2 + i * 8);
  gs_set_mode(g, 0, GS_MODE_FLAG);
  /* each power at work, the mountain already pouring */
  static const struct { uint8_t p; int8_t x, z; } AT[3] = { { GS_P_QUAKE, -7, 8 }, { GS_P_MIRE, 9, 2 }, { GS_P_MOUNT, 8, 10 } };
  for (int i = 0; i < 3; i++) {
    g->mana[0] = GS_MANA_MAX, g->settles[1] = 9;
    if (gs_cast(g, 0, AT[i].p, (float)(cx + AT[i].x), (float)(cz + AT[i].z)) > 0 && AT[i].p == GS_P_MOUNT) g->act[2].t -= GS_POWER_OMEN[GS_P_MOUNT] + GS_MOUNT_T - 120;
  }
  g->phase = GS_OMEN;
  G.placing = true;
  jump_to((float)cx + 0.5f, (float)cz + 0.5f);
  G.rival.x = G.rival.px = (float)cx + 3, G.rival.z = G.rival.pz = (float)cz, G.rival.shaping = 1;
}
static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  G.ticks++;
  if (!G.built) return;
  if (!cw_shell_update()) { publish(); return; }
  if (!G.in_match) { publish(); return; }
  static bool staged;
  const char *st = cw_test_env("GROUNDSWELL_STAGE");
  if (st && !strcmp(st, "show") && !staged && G.g.tick > 20) staged = true, stage_show();
  if (staged && G.g.tick % 60 == 0) G.placing = !G.placing, G.levelling = !G.placing, G.power = G.placing ? GS_P_TIDE : -1;
  if (G.going) {
    /* to black, there, and back */
    if ((G.fade += 1.0f / (0.45f * GS_TPS)) < 1) { if (G.focus == F_CHART) gs_tick(&G.g), G.g.nev = 0; publish(); return; }
    int to = G.going;
    G.going = 0, G.fade = 1;
    if (to == GO_CHART) open_chart();
    else if (to == GO_SINGLE) begin(0);
    else if (to == GO_END) open_ending();
    else begin_world(to - GO_WORLD);
    publish();
    return;
  }
  G.fade = fmaxf(0, G.fade - 1.0f / (0.6f * GS_TPS));
  cw_vec2 v = cw_input_vector(0, G.mv[0], G.mv[1], G.mv[2], G.mv[3], CW_DEADZONE_SCALED_RADIAL, 0.2f);
  bool jp_raise = cw_action_just_pressed(0, G.raise), jp_lower = cw_action_just_pressed(0, G.lower), jp_bar = cw_action_just_pressed(0, G.bar);
  if (G.focus == F_CHART) {
    /* over the campaign's map the eye glides from island to island */
    float x, z;
    chart_at(&x, &z);
    G.zoom = CHART_Z, G.cam_x += (x - G.cam_x) * 0.06f, G.cam_z += (z - G.cam_z) * 0.06f, G.cur_x = (float)GW_AT[gc_map_at()][0] + 0.5f, G.cur_z = (float)GW_AT[gc_map_at()][1] + 0.5f;
  } else {
  if (cw_action_just_pressed(0, G.view_out) && G.step < 2) G.step++;
  if (cw_action_just_pressed(0, G.view_in) && G.step > 0) G.step--;
  zoom_tick();
  }
  /* the bar tapped (a finger or the mouse) */
  cw_pointer pt = cw_input_pointer();
  if (pt.present && pt.pressed) {
    cw_vec2 p = cw_r2d_window_to_canvas(pt.pos);
    float mx, mz;
    if (G.focus <= F_MINI && hud_mini_at(p.x, p.y, &mx, &mz)) jump_to(mx, mz), G.focus = F_MAP; /* (the small map tapped: the view goes there) */
    else {
      int it = hud_item_at(p.x, p.y);
      if (G.focus == F_CHART || G.focus == F_END || (G.focus == F_ROUND && gc_world() >= 0)) jp_raise = true;
      else if (G.focus == F_ROUND) {
        int lv = hud_round_at(p.x, p.y);
        if (lv >= 0 && lv < GS_LEVELS) G.level = lv;
        else if (lv == GS_LEVELS) jp_raise = true;
      } else if (it >= 0 && hud_has(&G.g, it)) G.item = it, use_item(it);
      else if (G.focus == F_MAP) {
        float x, z;
        if (gv_pick(p.x, p.y, &x, &z)) {
          G.cur_x = x, G.cur_z = z;
          if (G.placing) plant_flag();
          else if (G.power >= 0) cast_power();
        }
      }
    }
  }
  switch (G.focus) {
  case F_CHART: {
    int dx = cw_action_just_pressed(0, G.mv[1]) - cw_action_just_pressed(0, G.mv[0]), dy = cw_action_just_pressed(0, G.mv[3]) - cw_action_just_pressed(0, G.mv[2]);
    if ((dx || dy) && gc_map_move(dx, dx ? 0 : dy)) cw_input_rumble(0, 0.1f, 0.1f, 40);
    if (jp_raise) go(GO_WORLD + gc_map_at());
    else if (jp_bar) go(GO_SINGLE);
    break;
  }
  case F_END:
    if (jp_raise && !gc_end_next()) go(GO_CHART);
    break;
  case F_ROUND:
    if (gc_world() >= 0) {
      if (!G.over_t) {
        if (jp_raise) G.focus = F_MAP, G.shape_wait = 20, G.shape_dir = 1;
        else if (jp_lower) go(GO_CHART);
      } else if (jp_raise) go(G.g.winner != 0 ? GO_WORLD + gc_world() : gc_end_due() ? GO_END : GO_CHART);
      else if (jp_lower) go(gc_end_due() ? GO_END : GO_CHART);
      break;
    }
    if (cw_action_just_pressed(0, G.mv[0]) && G.level > 0) G.level--;
    if (cw_action_just_pressed(0, G.mv[1]) && G.level < GS_LEVELS - 1) G.level++;
    if (jp_raise) {
      save(); /* the rival's level */
      if (G.over_t) begin(0);
      else gs_god_init(&G.rival, &G.g, 1, (gs_level)G.level);
      G.focus = F_MAP;
      G.shape_wait = 20; /* (this press shapes nothing) */
      G.shape_dir = 1;
    }
    break;
  case F_MINI: /* (the bar button goes round: the land, the bar, the small map, the land) */
    if (jp_lower || jp_bar) { G.focus = F_MAP; break; }
    if (jp_raise) { jump_to(G.map_x, G.map_z); G.focus = F_MAP, G.shape_wait = 20, G.shape_dir = 1; break; } /* (this press shapes nothing) */
    {
      /* the map lies as the view does, so its cursor moves the way the stick is pushed; quickly, and quicker held: the
       * world from corner to corner in a second and a quarter, and a short push still a short way */
      static int held;
      held = v.x * v.x + v.y * v.y > 0.01f ? held + 1 : 0;
      float ramp = fminf(1, (float)held / 18.0f), sp = (120.0f + 200.0f * ramp * ramp) / GS_TPS;
      float rx, rz, fx, fz;
      ground_dirs(&rx, &rz, &fx, &fz);
      G.map_x = fminf(fmaxf(G.map_x + (rx * v.x - fx * v.y) * sp, 1), GS_W - 1), G.map_z = fminf(fmaxf(G.map_z + (rz * v.x - fz * v.y) * sp, 1), GS_W - 1);
    }
    break;
  case F_BAR:
    if (jp_lower) { G.focus = F_MAP; break; }
    if (jp_bar) { G.focus = F_MINI, G.map_x = G.cur_x, G.map_z = G.cur_z; break; }
    if (cw_action_just_pressed(0, G.mv[0])) do G.item = (G.item + HUD_ITEMS - 1) % HUD_ITEMS; while (!hud_has(&G.g, G.item));
    if (cw_action_just_pressed(0, G.mv[1])) do G.item = (G.item + 1) % HUD_ITEMS; while (!hud_has(&G.g, G.item));
    if (jp_raise) use_item(G.item);
    break;
  default:
    if (jp_bar) { G.focus = F_BAR, G.placing = G.levelling = false, G.power = -1; break; }
    if (cw_action_just_pressed(0, G.poi)) next_poi();
    move_cursor(v, 1.0f / GS_TPS);
    edge_scroll();
    if (G.power >= 0) {
      if (jp_lower) G.power = -1, G.shape_dir = -1, G.shape_wait = 20, G.shape_n = 99;
      else if (jp_raise) cast_power(), G.shape_wait = 30;
      if (G.power >= 0) G.shape_dir = 0;
      else G.shape_dir = jp_lower ? -1 : 1;
    } else if (G.placing) {
      if (jp_lower) G.placing = false;
      else if (jp_raise) plant_flag();
      G.shape_dir = 0;
    } else if (G.levelling) {
      if (jp_lower) G.levelling = false, G.shape_dir = -1, G.shape_wait = 20; /* (this press lowers nothing) */
      else level_hold();
    } else shape_hold();
    break;
  }
  /* the frame-cost test's land: shaped at the fastest a held button does, up for a second and down for one */
  if (churn && G.ticks % 5 == 0) {
    G.g.mana[0] = GS_MANA_MAX;
    memset(G.g.reach[0], 255, sizeof G.g.reach[0]);
    gs_shape(&G.g, 0, (int)lroundf(G.cur_x), (int)lroundf(G.cur_z), (G.ticks / 60) & 1 ? 1 : -1, true);
  }
  /* time slows while the bar or the small map has the focus */
  const char *said = gc_said();
  if (said) warn(said), G.warn_a = 6;
  bool slow = G.focus != F_MAP && G.focus < F_CHART;
  if (G.focus == F_ROUND && !G.over_t) { /* the world holds still until the match begins */
  } else if (slow && !G.over_t) {
    if (++G.slow % 4 == 0) sim_tick();
  } else
    for (int i = 0; i < tick_scale; i++) sim_tick();
  /* the match is over: the last of it is watched, then the panel */
  if (G.over_t > (G.g.clash_all ? 9 : 4) * GS_TPS && G.focus < F_ROUND && !GROUNDSWELL_AUTOPILOT) G.focus = F_ROUND, G.placing = G.levelling = false;
  /* the rival's hand gathers a power: said in time to do something */
  {
    float k = G.has_rival ? gs_god_gathers(&G.rival) : 0;
    if (k <= 0) G.omen = 0;
    else if (!G.omen) {
      static char s[128];
      G.omen = G.rival.pw + 1;
      snprintf(s, sizeof s, GS_POWER_R[G.rival.pw] > 0 ? "The rival gathers %s over your people! {poi} to see" : "The rival gathers %s!", GS_POWER_NAME[G.rival.pw]);
      warn(s);
      cw_input_rumble(0, 0.4f, 0.2f, 300);
    }
  }
  float rum = G.focus == F_MAP && G.in_match ? fx_rumble(&G.g, G.cur_x, G.cur_z) : 0;
  if (rum > 0.05f && G.ticks % 8 == 0) cw_input_rumble(0, 0.7f * rum, 0.35f * rum, 150);
  publish();
}

/* ── the frame ───────────────────────────────────────────────────────── */
static void fill_ui(void) {
  gv_ui *ui = &G.ui;
  memset(ui, 0, sizeof *ui);
  ui->cur_x = G.cur_x, ui->cur_z = G.cur_z;
  ui->pt_x = (int)lroundf(G.cur_x), ui->pt_z = (int)lroundf(G.cur_z);
  ui->cam_x = G.cam_x, ui->cam_z = G.cam_z, ui->quarter = G.quarter, ui->zoom = G.zoom;
  if (G.focus >= F_CHART) ui->reach = ui->hand = false;
  ui->cursor = G.in_match && G.focus == F_MAP && G.g.phase != GS_OVER;
  ui->barred = !gs_reach(&G.g, 0, ui->pt_x, ui->pt_z);
  ui->guard = G.guard;
  ui->doomed = G.guard > 0 ? G.doomed : -1;
  ui->edge = G.barred_t > 0;
  ui->reach = G.in_match && G.g.phase < GS_OVER && G.focus < F_CHART;
  ui->hand = !(G.g.phase == GS_CLASH && G.zoom < 0.6f) && G.in_match && G.has_rival && G.g.phase < GS_OVER && G.focus != F_ROUND && (G.rival.intent != GS_INTENT_REST || G.rival.proj);
  ui->hand_x = G.rival.x, ui->hand_z = G.rival.z, ui->hand_shaping = G.rival.shaping != 0;
  {
    int tx = (int)G.cur_x, tz = (int)G.cur_z;
    if (ui->cursor && G.levelling) ui->zone = ui->zone_tool = true, ui->zone_x = G.lev_x, ui->zone_z = G.lev_z, ui->zone_h = G.lev_h;
    else if (ui->cursor && !G.placing && G.shape_dir && gs_site(&G.g, tx, tz, NULL)) ui->zone = true, ui->zone_x = tx, ui->zone_z = tz, ui->zone_h = G.g.h[tz][tx];
  }
  ui->power = G.in_match && G.focus == F_MAP ? G.power : -1, ui->power_ok = G.power >= 0 && gs_power_test(&G.g, 0, G.power, G.cur_x, G.cur_z) > 0;
  if (G.has_rival && G.rival.pw >= 0 && G.in_match) {
    ui->omen_k = gs_god_gathers(&G.rival);
    ui->omen = ui->omen_k > 0 && GS_POWER_R[G.rival.pw] > 0, ui->omen_power = G.rival.pw, ui->omen_x = G.rival.pw_x, ui->omen_z = G.rival.pw_z;
  }
  ui->placing_flag = G.placing;
  ui->shaping = G.focus == F_MAP && !G.placing && !ui->barred ? G.shape_dir : 0;
  /* the walkers near the cursor show their way */
  const gs_world *g = &G.g;
  float best[16];
  for (int i = 0; i < g->nwk; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive || w->faction != 0) continue;
    float dx = w->x - G.cur_x, dz = w->z - G.cur_z, d = dx * dx + dz * dz;
    if (d > 6.0f * 6.0f) continue;
    /* keep the nearest few */
    int at = ui->nfocus;
    while (at > 0 && best[at - 1] > d) at--;
    if (at >= 10) continue;
    if (ui->nfocus < 10) ui->nfocus++;
    for (int k = ui->nfocus - 1; k > at; k--) best[k] = best[k - 1], ui->focus_walkers[k] = ui->focus_walkers[k - 1];
    best[at] = d, ui->focus_walkers[at] = i;
  }
}
static void tooltip(void) {
  G.tip1[0] = G.tip2[0] = 0;
  const gs_world *g = &G.g;
  int tx = (int)G.cur_x, tz = (int)G.cur_z;
  int o = g->occ[tz][tx];
  for (int dz = -1; dz <= 1 && !o; dz++)
    for (int dx = -1; dx <= 1; dx++)
      if (tx + dx >= 0 && tz + dz >= 0 && tx + dx < GS_W && tz + dz < GS_W && g->occ[tz + dz][tx + dx]) o = g->occ[tz + dz][tx + dx];
  gv_project(G.cur_x, gv_ground(G.cur_x, G.cur_z), G.cur_z, &G.tip_x, &G.tip_y);
  {
    float sx, sz;
    for (int i = 0; i < G.stones && gv_stone_pos(i, &sx, &sz); i++) gc_stone_move(i, sx, sz); /* (where the view keeps them now) */
    const char *two, *one = gc_stone_at(G.cur_x, G.cur_z, &two);
    if (one) { snprintf(G.tip1, sizeof G.tip1, "%s", one), snprintf(G.tip2, sizeof G.tip2, "%s", two); return; }
  }
  if (o) {
    const gs_settle *s = &g->st[o - 1];
    const char *whose = gc_home(g, o - 1);
    snprintf(G.tip1, sizeof G.tip1, "%s%s%s", s->faction ? "Rival " : whose ? whose : "", whose ? "' " : "", GS_TIER_NAME[s->tier]);
    if (G.tip1[0] >= 'a' && G.tip1[0] <= 'z') G.tip1[0] = (char)(G.tip1[0] - 32);
    if (!s->faction && gs_wants_room(g, o - 1)) snprintf(G.tip2, sizeof G.tip2, "full, and its people have nowhere to go");
    else if (g->phase == GS_CLASH && s->pop <= 0) snprintf(G.tip2, sizeof G.tip2, "empty: its people have marched");
    else snprintf(G.tip2, sizeof G.tip2, "%d of %d people, %d of 24 fields", s->pop, gs_capacity(s->tier), s->fields);
    return;
  }
  for (int i = 0; i < G.ui.nfocus; i++) {
    const gs_walker *w = &g->wk[G.ui.focus_walkers[i]];
    float dx = w->x - G.cur_x, dz = w->z - G.cur_z;
    if (dx * dx + dz * dz > 1.0f) continue;
    static const char *const DOING[GS_W_STATES] = { "looking about", "going to settle", "looking for flat ground", "going to the flag", "leads your people", "joining another band", "running for their lives",
                                                    "hunting the rival", "fighting", "storming a rival home" };
    snprintf(G.tip1, sizeof G.tip1, w->leader ? "The leader" : "%d %s", w->str, w->str == 1 ? "person" : "people");
    snprintf(G.tip2, sizeof G.tip2, "%s", g->phase == GS_CLASH && w->state == GS_W_FLAG ? (w->rank < 0 ? "marching to the hill" : "taking their place") : g->phase == GS_CLASH && w->state == GS_W_IDLE ? "in the ranks" : g->phase != GS_CLASH && w->out > 85 * GS_TPS ? "weary: they need a home" : DOING[w->state]);
    return;
  }
  int fields, tier = gs_site(g, tx, tz, &fields);
  if (tier) {
    snprintf(G.tip1, sizeof G.tip1, "Room for a %s", GS_TIER_NAME[tier]);
    snprintf(G.tip2, sizeof G.tip2, "%d fields; %d more for a %s", fields, (tier < GS_TIERS ? (tier == 1 ? 3 : tier == 2 ? 8 : tier == 3 ? 15 : 22) - fields : 0),
             tier < GS_TIERS ? GS_TIER_NAME[tier + 1] : "citadel");
    if (tier == GS_TIERS) snprintf(G.tip2, sizeof G.tip2, "%d fields: the biggest there is", fields);
  }
}

static void render(void *u, double alpha) {
  (void)u;
  pad_prompts_seats(1, pad_prompts_playing());
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)fminf(0.1f, (float)(now - last)) : 1.0f / 60;
  last = now;
  if (G.banner_a > 0) G.banner_a -= dt;
  if (G.barred_t > 0) G.barred_t--;
  if (G.built) {
    if (!G.in_match) {
      /* the title: a slow drift over the land */
      G.cam_x = G.g.start_x[0] + 4 + 14 * cosf((float)now * 0.05f), G.cam_z = G.g.start_z[0] + 12 * sinf((float)now * 0.05f);
      clamp_cam();
    }
    fill_ui();
    if (!G.in_match || cw_test_env("GROUNDSWELL_NO_HUD")) G.ui.cursor = false;
    /* slowed (the bar, the map), a rules tick spreads over four frame ticks */
    float a = G.in_match && G.focus == F_ROUND && !G.over_t ? 1 : G.in_match && G.focus != F_MAP && G.focus < F_CHART && !G.over_t ? ((float)(G.slow % 4) + (float)alpha) * 0.25f : (float)alpha;
    gl_set(!G.in_match ? GW_COAST : G.focus == F_CHART ? GW[gc_map_at()].look : G.focus == F_END ? GW_DUSK : gc_world() >= 0 ? GW[gc_world()].look : GW_COAST, G.fade > 0.95f || G.look_now);
    G.look_now = false;
    gl_frame(dt);
    gv_frame(&G.g, &G.ui, a, dt);
    /* the miniature: sharp about the cursor's depth, soft above and below it */
    const char *mt = cw_test_env("GROUNDSWELL_MINI");
    bool mini = (mt ? *mt != '0' : G.mini) && (int)cw_quality_get() >= (int)CW_QUALITY_MEDIUM;
    float mood = gv_mood();
    bool alarm, fight;
    gv_trouble(&alarm, &fight);
    static int casts;
    int now_cast = 0;
    for (int p = 0; p < GS_POWERS; p++) now_cast += G.g.casts[0][p] + G.g.casts[1][p];
    gm_powers(G.in_match && G.focus == F_MAP ? fx_rumble(&G.g, G.cur_x, G.cur_z) : 0, G.in_match ? fx_tide(&G.g) : 0, now_cast > casts, dt);
    casts = now_cast;
    gm_sound(G.in_match ? mood : 0, alarm && G.in_match, fight && G.in_match, G.d_shaped, G.d_taken1, dt);
    cw_pipeline_set_scene_exposure(cw_pipeline_of(cw_scene_app_tree()), (float[3]){ gl_exposure()[0] * (1.0f - 0.26f * mood), gl_exposure()[1] * (1.0f - 0.17f * mood), gl_exposure()[2] * (1.0f - 0.02f * mood) });
    { /* (the corners' shade is laid over the finished picture: it would show through smoke, so smoke puts it out) */
      static float pall;
      pall += (fx_pall() - pall) * fminf(1, dt * 2.5f);
      cw_pipeline_settings(cw_pipeline_of(cw_scene_app_tree()))->ssao_intensity = 0.8f * (1 - 0.95f * pall);
    }
    /* what is drawn depth-only before the picture: on WebGPU the land, what grows and the homes (view.h), the people and
     * the small things left to the picture's own pass, where they cost a third of a millisecond less in a full world and
     * the picture is the same; on GL all of it, where that costs nothing more */
    cw_pipeline_settings(cw_pipeline_of(cw_scene_app_tree()))->depth_prepass_layers = cw_gpu_backend() == CW_GPU_WEBGPU ? GV_DEPTH_FIRST : 0;
    gm_miniature(mini, gv_focus(&G.ui, dt), 1.0f + 0.55f * (1.0f - G.zoom) * (G.zoom < 1 ? 0.4f : 0.6f), fmaxf(mood, fminf(1, (1 - G.zoom) * 1.67f)), dt);
  }
  if (G.warn_a > 0) G.warn_a -= dt;
  if (G.in_match && cw_shell_hud_shown() && !cw_test_env("GROUNDSWELL_NO_HUD")) {
    /* the small map: in play, not under a panel, the campaign's map or its ending */
    bool mini = G.focus <= F_MINI && !no_minimap;
    if (mini) hud_mini_update(&G.g, G.quarter);
    tooltip();
    hud_state hs = { .g = &G.g, .ui = &G.ui, .serif = serif, .sans = sans, .bar_focus = G.focus == F_BAR, .mini = mini, .mini_focus = G.focus == F_MINI,
                     .power = G.power, .placing = G.placing, .levelling = G.levelling, .campaign = gc_world() >= 0, .round = G.focus >= F_ROUND, .over = G.over_t > 0, .level = G.level, .rival = G.has_rival ? &G.rival : NULL,
                     .banner = G.banner, .banner2 = G.banner2, .banner_a = G.banner_a, .guard = G.guard, .point = G.hint == GS_HINT_BRIDGE,
                     .acts = { G.raise, G.lower, G.bar, G.poi }, .item = G.item, .map_x = G.map_x, .map_z = G.map_z, .hint = held_hint(), .warn = G.warn, .warn_a = G.warn_a,
                     .tip1 = G.tip1[0] ? G.tip1 : NULL, .tip2 = G.tip2[0] ? G.tip2 : NULL, .tip_x = G.tip_x, .tip_y = G.tip_y, .dt = dt };
    if (G.focus >= F_CHART) hs.campaign = true; /* (none of the hud) */
    cw_r2d_begin(NULL);
    hud_draw(&hs);
    if (G.focus == F_MAP && G.g.phase < GS_OVER) gc_names(&G.g, sans, G.cur_x, G.cur_z);
    if (G.focus == F_CHART) gc_map_draw(serif, sans, dt);
    else if (G.focus == F_END) gc_end_draw(serif, sans, dt);
    else if (G.focus == F_ROUND && gc_world() >= 0) gc_panel(&G.g, serif, sans, G.over_t > 0);
    cw_r2d_end();
  }
  if (G.fade > 0 && G.in_match) {
    cw_r2d_begin(NULL);
    cw_r2d_rect(cw_rect_make(-400, -400, 2720, 1880), (cw_color){ 0, 0, 0, G.fade * G.fade * (3 - 2 * G.fade) });
    cw_r2d_end();
  }
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY);
  cw_shell_draw();
}

/* ── the bot through the pad (groundswell_auto) ──────────────────────── */
static struct {
  gs_god god;
  int wait;
} AB;
static void bot_reset(void) { gs_god_init(&AB.god, &G.g, 0, GS_NEWCOMER), AB.wait = 0; }
static void bot_filter(cw_raw_input *in, uint64_t frame, void *u) {
  (void)frame, (void)u;
  if (!G.in_match || cw_shell_screen_now() != CW_SHELL_PLAY) return;
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  const char *mode = cw_test_env("GROUNDSWELL_BOT"); /* idle: the gates' control, nobody plays */
  if (mode && !strcmp(mode, "idle")) return;
  if (cw_test_env("GROUNDSWELL_STAGE")) return; /* the survey's scene plays by itself */
  gs_world *g = &G.g;
  if (g->phase == GS_OVER) {
    if (G.over_t == 14 * GS_TPS) begin(0); /* another round */
    return;
  }
#define TAP(b) do { in->pads[0].buttons |= 1u << (b), in->pads[0].pressed |= 1u << (b), AB.wait = 8; } while (0)
  if (AB.wait > 0) { AB.wait--; return; }
  /* it reads the hint on the screen, and that is all it knows */
  AB.god.hint = (int)G.hint, AB.god.hint_power = G.hints.power, AB.god.x = G.cur_x, AB.god.z = G.cur_z;
  gs_order o;
  bool got = gs_god_plan(&AB.god, g, G.cur_x, G.cur_z, &o);
  if (got && o.kind == GS_DO_POWER) {
    if (G.power < 0) {
      if (G.focus == F_MAP) { TAP(CW_PAD_WEST); return; }
      if (G.item != o.power) TAP(G.item < o.power ? CW_PAD_RIGHT : CW_PAD_LEFT);
      else TAP(CW_PAD_SOUTH);
      return;
    }
    if (GS_POWER_R[o.power] <= 0 || (fabsf((float)o.px - G.cur_x) < 0.8f && fabsf((float)o.pz - G.cur_z) < 0.8f)) { AB.god.pw = -1; TAP(CW_PAD_SOUTH); return; }
  } else if (G.power >= 0) { TAP(CW_PAD_EAST); return; }
  if (G.placing) { AB.god.want_flag = 0; TAP(CW_PAD_SOUTH); return; }
  if (got && (o.kind == GS_DO_MODE || o.kind == GS_DO_FLAG)) {
    if (G.focus == F_MAP) { TAP(CW_PAD_WEST); return; }
    int want = o.kind == GS_DO_FLAG ? HUD_FLAG : HUD_MODE0 + (int)o.mode;
    if (G.item != want) TAP(G.item < want ? CW_PAD_RIGHT : CW_PAD_LEFT);
    else {
      TAP(CW_PAD_SOUTH);
      if (o.kind == GS_DO_MODE) AB.god.want_mode = -1;
    }
    return;
  }
  if (G.focus == F_BAR || G.focus == F_MINI) { TAP(CW_PAD_EAST); return; } /* (back to the land: the bar button goes on to the map) */
  if (!got || (o.kind != GS_DO_SHAPE && o.kind != GS_DO_POWER)) return;
  float dx = (float)o.px - G.cur_x, dz = (float)o.pz - G.cur_z;
  if (fabsf(dx) > 0.35f || fabsf(dz) > 0.35f) {
    /* the d-pad toward the point, in the view's own directions */
    float rx, rz, fx, fz;
    ground_dirs(&rx, &rz, &fx, &fz);
    float a = dx * rx + dz * rz, b = dx * fx + dz * fz;
    if (a > 0.25f) in->pads[0].buttons |= 1u << CW_PAD_RIGHT;
    if (a < -0.25f) in->pads[0].buttons |= 1u << CW_PAD_LEFT;
    if (b > 0.25f) in->pads[0].buttons |= 1u << CW_PAD_UP;
    if (b < -0.25f) in->pads[0].buttons |= 1u << CW_PAD_DOWN;
    return;
  }
  if (o.kind == GS_DO_POWER) return;
  int bit = o.dir > 0 ? CW_PAD_SOUTH : CW_PAD_EAST;
  if (!G.shape_dir) in->pads[0].pressed |= 1u << bit;
  in->pads[0].buttons |= 1u << bit;
}

/* ── debug commands ──────────────────────────────────────────────────── */
static void cmd_goto(int argc, const char **argv, cw_reply *r) {
  if (argc < 3) { cw_reply_error(r, "usage: goto <x> <z>"); return; }
  if (!G.in_match || G.focus == F_CHART) begin(4242);
  if (G.focus == F_ROUND && !G.over_t) G.focus = F_MAP;
  jump_to((float)atof(argv[1]), (float)atof(argv[2]));
  cw_reply_printf(r, "{\"x\":%.1f,\"z\":%.1f}", G.cur_x, G.cur_z);
}
static void cmd_mana(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) G.g.mana[0] = (float)atof(argv[1]);
  cw_reply_printf(r, "{\"mana\":%.0f}", G.g.mana[0]);
}
static void cmd_level(int argc, const char **argv, cw_reply *r) {
  if (argc < 5) { cw_reply_error(r, "usage: level <x> <z> <r> <h>"); return; }
  int x = atoi(argv[1]), z = atoi(argv[2]), rr = atoi(argv[3]), h = atoi(argv[4]);
  for (int b = z - rr; b <= z + rr; b++)
    for (int a = x - rr; a <= x + rr; a++) gs_set_height(&G.g, a, b, h);
  cw_reply_printf(r, "{\"level\":%d}", h);
}
static void cmd_stones(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  int near, bad, was;
  gv_stones_check(&G.g, G.stones, &near, &bad, &was);
  float x = -1, z = -1;
  if (G.stones) gv_stone_pos(0, &x, &z);
  cw_reply_printf(r, "{\"stones\":%d,\"near\":%d,\"bad\":%d,\"bad_where_first_put\":%d,\"first\":[%.2f,%.2f]}", G.stones, near, bad, was, x, z);
}
static void cmd_mode(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) gs_set_mode(&G.g, 0, (gs_mode)(atoi(argv[1]) & 3));
  cw_reply_printf(r, "{\"mode\":%d}", (int)G.g.mode[0]);
}
static void cmd_flag(int argc, const char **argv, cw_reply *r) {
  if (argc < 3) { cw_reply_error(r, "usage: flag <x> <z>"); return; }
  gs_set_flag(&G.g, 0, atoi(argv[1]), atoi(argv[2]));
  cw_reply_printf(r, "{\"flag\":[%d,%d]}", G.g.flag_x[0], G.g.flag_z[0]);
}
static void cmd_step(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) G.step = atoi(argv[1]) < 0 ? 0 : atoi(argv[1]) > 2 ? 2 : atoi(argv[1]);
  cw_reply_printf(r, "{\"step\":%d}", G.step);
}
static void cmd_quarter(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) G.quarter = atoi(argv[1]);
  cw_reply_printf(r, "{\"quarter\":%d}", G.quarter);
}
static void cmd_seed(int argc, const char **argv, cw_reply *r) {
  uint32_t s = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : 1;
  begin(s);
  G.focus = F_MAP;
  cw_reply_printf(r, "{\"seed\":%u}", s);
}
static void cmd_world(int argc, const char **argv, cw_reply *r) {
  int w = argc > 1 ? atoi(argv[1]) : 1;
  if (w < 1 || w > GW_WORLDS) { cw_reply_error(r, "usage: world <1..20> [panel]"); return; }
  begin_world(w - 1);
  if (argc < 3) G.focus = F_MAP;
  cw_reply_printf(r, "{\"world\":%d,\"name\":\"%s\"}", w, GW[w - 1].name);
}
static void cmd_chart(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) gc_unlock(atoi(argv[1]));
  if (argc > 2) gc_grieve(atoi(argv[2]));
  open_chart();
  cw_reply_printf(r, "{\"chart\":%d}", gc_map_at());
}
static void cmd_ending(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  go(GO_END);
  cw_reply_printf(r, "{\"ending\":1}");
}
static void cmd_speed(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) tick_scale = atoi(argv[1]) < 1 ? 1 : atoi(argv[1]) > 32 ? 32 : atoi(argv[1]);
  cw_reply_printf(r, "{\"speed\":%d}", tick_scale);
}
static void cmd_churn(int argc, const char **argv, cw_reply *r) {
  churn = argc > 1 && atoi(argv[1]);
  cw_reply_printf(r, "{\"churn\":%d}", churn);
}
/* the grounding gate: how far anything drawn floats */
static void cmd_grounding(int argc, const char **argv, cw_reply *r) {
  float h, t, l, d;
  int n;
  gv_grounding(argc > 1 ? (float)atof(argv[1]) : 0, &h, &t, &l, &d, &n);
  cw_reply_printf(r, "{\"homes\":%.3f,\"trees\":%.3f,\"legs\":%.3f,\"deep\":%.3f,\"checked\":%d}", h, t, l, d, n);
}
static void cmd_rival(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) {
    G.has_rival = strcmp(argv[1], "none") != 0;
    if (G.has_rival) G.level = atoi(argv[1]) < 0 ? 0 : atoi(argv[1]) > 2 ? 2 : atoi(argv[1]), gs_god_init(&G.rival, &G.g, 1, (gs_level)G.level);
  }
  cw_reply_printf(r, "{\"rival\":%d,\"level\":%d,\"x\":%.1f,\"z\":%.1f,\"intent\":\"%s\"}", G.has_rival, G.level, G.rival.x, G.rival.z, GS_INTENT_SAYS[G.rival.intent]);
}
/* the match run on with nobody watching: the newcomer bot plays the player's side (in the rules, no pad) */
static void cmd_warp(int argc, const char **argv, cw_reply *r) {
  int n = (argc > 1 ? atoi(argv[1]) : 60) * GS_TPS;
  static gs_god me;
  static uint32_t seed;
  if (seed != G.g.seed || !G.g.tick) seed = G.g.seed, gs_god_init(&me, &G.g, 0, GS_NEWCOMER);
  for (int i = 0; i < n && i < 150 * GS_TPS; i++) {
    gs_tick(&G.g);
    G.hint = gs_hints_next(&G.hints, &G.g), me.hint = (int)G.hint, me.hint_power = G.hints.power;
    gs_god_tick(&me, &G.g);
    if (G.has_rival) gs_god_tick(&G.rival, &G.g);
    G.g.nev = 0;
  }
  cw_reply_printf(r, "{\"seconds\":%u,\"pop\":[%d,%d],\"homes\":[%d,%d],\"walkers\":[%d,%d]}", G.g.tick / GS_TPS, G.g.pop[0], G.g.pop[1], G.g.settles[0], G.g.settles[1], G.g.walkers[0], G.g.walkers[1]);
}
static void cmd_clock(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) {
    uint32_t t = (uint32_t)atoi(argv[1]) * GS_TPS;
    if (t > G.g.tick) G.g.tick = t;
  }
  cw_reply_printf(r, "{\"seconds\":%u,\"phase\":%d}", G.g.tick / GS_TPS, G.g.phase);
}
/* a test's: whether either god may cast The Call (off: a late match stays a match, however long it is warped on) */
static void cmd_calls(int argc, const char **argv, cw_reply *r) {
  uint8_t bit = 1 << GS_P_CALL;
  if (argc > 1) for (int f = 0; f < GS_FACTIONS; f++) G.g.allow[f] = atoi(argv[1]) ? (uint8_t)(G.g.allow[f] | bit) : (uint8_t)(G.g.allow[f] & ~bit);
  cw_reply_printf(r, "{\"calls\":[%d,%d],\"phase\":%d}", G.g.allow[0] >> GS_P_CALL & 1, G.g.allow[1] >> GS_P_CALL & 1, G.g.phase);
}
static void cmd_fate(int argc, const char **argv, cw_reply *r) {
  int f = argc > 1 ? atoi(argv[1]) & 1 : 0;
  for (int i = 0; i < G.g.nwk; i++)
    if (G.g.wk[i].alive && G.g.wk[i].faction != f) G.g.wk[i].str = 1, G.g.wk[i].out = 1 << 20, G.g.wk[i].out -= G.g.wk[i].out % (12 * GS_TPS) + 1;
  for (int i = 0; i < G.g.nst; i++)
    if (G.g.st[i].alive && G.g.st[i].faction != f) G.g.st[i].pop = 0, G.g.st[i].grow = -1000;
  cw_reply_printf(r, "{\"wins\":%d}", f);
}
static void cmd_showcase(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  begin(7);
  G.focus = F_MAP, G.hints.stage = 4;
  gs_showcase(&G.g, 62, 128, argc > 1 && !strcmp(argv[1], "few"));
  gv_reset();
  jump_to(63.5f, 128.5f);
  G.cur_x = 65, G.cur_z = 131;
  cw_reply_printf(r, "{\"showcase\":1}");
}
static void cmd_joints(int argc, const char **argv, cw_reply *r) {
  float h, s;
  int n;
  gv_joints(argc > 1 && !strcmp(argv[1], "old"), &h, &s, &n);
  cw_reply_printf(r, "{\"hips\":%.3f,\"shoulders\":%.3f,\"checked\":%d}", h, s, n);
}
static void cmd_poses(int argc, const char **argv, cw_reply *r) {
  int on = argc < 2 ? 1 : atoi(argv[1]);
  if (on) {
    int x = (int)G.cur_x, z = (int)G.cur_z;
    for (int b = -8; b <= 8; b++)
      for (int a = -8; a <= 8; a++) gs_set_height(&G.g, x + a, z + b, 3), G.g.wood[z + b][x + a] = 0;
  }
  gv_poses(on, G.cur_x, G.cur_z);
  cw_reply_printf(r, "{\"poses\":%d}", on);
}
static void cmd_scale(int argc, const char **argv, cw_reply *r) {
  gv_scale(argc > 1 ? atoi(argv[1]) : 0);
  gv_reset();
  cw_reply_printf(r, "{\"scale\":1}");
}
static void cmd_zoom(int argc, const char **argv, cw_reply *r) {
  gv_zoom(argc > 1 ? (float)atof(argv[1]) : 1);
  cw_reply_printf(r, "{\"zoom\":1}");
}
/* a test's raid: a band of the rival's sets on the home nearest the cursor */
static void cmd_raid(int argc, const char **argv, cw_reply *r) {
  int n = argc > 1 ? atoi(argv[1]) : 3;
  float dx = argc > 2 ? (float)atof(argv[2]) : 12, dz = argc > 3 ? (float)atof(argv[3]) : 0;
  for (int i = 0; i < n; i++) gs_spawn_walker(&G.g, 1, G.cur_x + dx + (float)i * 0.5f, G.cur_z + dz - (float)i * 1.0f, 18);
  gs_set_mode(&G.g, 1, GS_MODE_FIGHT);
  cw_reply_printf(r, "{\"raid\":%d}", n);
}
/* part <trees|bushes|grass|leafshade|homes|ssao|prepass> <0|1>: what a part costs (tests/groundswell-perf.mjs --parts) */
static void cmd_part(int argc, const char **argv, cw_reply *r) {
  cw_post_settings *ps = cw_pipeline_settings(cw_pipeline_of(cw_scene_app_tree()));
  const char *w = argc > 1 ? argv[1] : "";
  bool on = argc > 2 && atoi(argv[2]);
  if (!strcmp(w, "ssao")) ps->ssao = on;
  else if (!strcmp(w, "prepass")) ps->depth_prepass = on;
  else if (!strcmp(w, "minimap")) no_minimap = !on;
  else gv_part(w, on);
  cw_reply_printf(r, "{\"part\":%d}", on);
}
/* clash [n] [n] [str]: the last battle, so many bands of so many people a side */
static void cmd_clash(int argc, const char **argv, cw_reply *r) {
  int a = argc > 1 ? atoi(argv[1]) : 30, b = argc > 2 ? atoi(argv[2]) : a, s = argc > 3 ? atoi(argv[3]) : 12;
  if (G.focus == F_ROUND) G.focus = F_MAP;
  gs_stage_clash(&G.g, a, b, s);
  gv_reset();
  jump_to(GS_MID + 0.5f, GS_MID + 0.5f);
  cw_reply_printf(r, "{\"clash\":[%d,%d]}", a * s, b * s);
}
static void cmd_startle(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  gv_startle(G.cur_x, G.cur_z);
  cw_reply_printf(r, "{\"startle\":1}");
}
static void cmd_woods(int argc, const char **argv, cw_reply *r) {
  gv_woods(argc < 2 || atoi(argv[1]));
  cw_reply_printf(r, "{\"woods\":1}");
}
/* power <0..5> [x z] [0|1]: cast, free, at the cursor or there, by the player or the rival */
static void cmd_power(int argc, const char **argv, cw_reply *r) {
  int p = argc > 1 ? atoi(argv[1]) : 0, f = argc > 4 ? atoi(argv[4]) & 1 : 0;
  float x = argc > 3 ? (float)atof(argv[2]) : G.cur_x, z = argc > 3 ? (float)atof(argv[3]) : G.cur_z, was = G.g.mana[f];
  if (p < 0 || p >= GS_POWERS) { cw_reply_error(r, "usage: power <0..5> [x z] [0|1]"); return; }
  G.g.mana[f] = GS_MANA_MAX;
  int homes = G.g.settles[1 - f];
  G.g.settles[1 - f] = 99;
  int ok = gs_cast(&G.g, f, p, x, z);
  G.g.settles[1 - f] = homes, G.g.mana[f] = was;
  cw_reply_printf(r, "{\"cast\":%d}", ok);
}
static void cmd_aim(int argc, const char **argv, cw_reply *r) {
  G.power = argc > 1 ? atoi(argv[1]) : -1;
  G.focus = F_MAP;
  cw_reply_printf(r, "{\"aim\":%d}", G.power);
}
/* the view goes with the champion (of people 0 or 1) */
static void cmd_hero(int argc, const char **argv, cw_reply *r) { /* hero [dx dz]: the rival's champion, by the cursor */
  int w = gs_spawn_walker(&G.g, 1, G.cur_x + (argc > 1 ? (float)atof(argv[1]) : 6), G.cur_z + (argc > 2 ? (float)atof(argv[2]) : 2), 50);
  if (w >= 0) G.g.wk[w].hero = 1;
  cw_reply_printf(r, "{\"walker\":%d}", w);
}
static void cmd_follow(int argc, const char **argv, cw_reply *r) {
  int follow = argc > 1 ? atoi(argv[1]) : 0;
  int str = 0;
  for (int i = 0; i < G.g.nwk; i++)
    if (G.g.wk[i].alive && G.g.wk[i].hero && G.g.wk[i].faction == follow) jump_to(G.g.wk[i].x, G.g.wk[i].z), str = G.g.wk[i].str;
  cw_reply_printf(r, "{\"str\":%d,\"x\":%.0f,\"z\":%.0f,\"met\":%d}", str, G.cur_x, G.cur_z, G.g.foe_steps[0] < GS_FAR);
}
static void cmd_mini(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) G.mini = atoi(argv[1]) != 0;
  cw_reply_printf(r, "{\"mini\":%d}", G.mini);
}
static void cmd_bridge(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  int x0 = G.g.start_x[0], z0 = G.g.start_z[0], x1 = G.g.start_x[1], z1 = G.g.start_z[1];
  for (int i = 0; i <= 400; i++) {
    int x = x0 + (x1 - x0) * i / 400, z = z0 + (z1 - z0) * i / 400;
    for (int b = -1; b <= 2; b++)
      for (int a = -1; a <= 2; a++)
        if (G.g.h[z + b][x + a] < 1) gs_set_height(&G.g, x + a, z + b, 1);
  }
  cw_reply_printf(r, "{\"bridge\":1}");
}
/* a crowd for the frame cost: n walkers of the player's people round the cursor, on dry land */
static void cmd_crowd(int argc, const char **argv, cw_reply *r) {
  int n = argc > 1 ? atoi(argv[1]) : 100, made = 0;
  for (int i = 0; made < n && i < n * 8; i++) {
    float a = (float)i * 2.39996f, d = 1.0f + 0.35f * sqrtf((float)i);
    float x = G.cur_x + cosf(a) * d, z = G.cur_z + sinf(a) * d;
    if (x < 2 || z < 2 || x > GS_W - 2 || z > GS_W - 2 || !gs_dry(&G.g, (int)x, (int)z)) continue;
    if (gs_spawn_walker(&G.g, 0, x, z, 1 + i % 5) >= 0) made++;
  }
  cw_reply_printf(r, "{\"crowd\":%d}", made);
}
/* where things are, for the gates: the cursor and the biggest settlements and the flag on the canvas */
static void cmd_where(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  const gs_world *g = &G.g;
  int best = -1;
  for (int i = 0; i < g->nst; i++)
    if (g->st[i].alive && g->st[i].faction == 0 && (best < 0 || g->st[i].tier > g->st[best].tier)) best = i;
  float sx = 0, sy = 0;
  if (best >= 0) gv_project((float)g->st[best].tx + 0.5f, gv_ground((float)g->st[best].tx + 0.5f, (float)g->st[best].tz + 0.5f), (float)g->st[best].tz + 0.5f, &sx, &sy);
  cw_reply_printf(r, "{\"best\":%d,\"tx\":%d,\"tz\":%d,\"tier\":%d,\"sx\":%.0f,\"sy\":%.0f,\"cur\":[%.1f,%.1f]}", best, best >= 0 ? g->st[best].tx : -1,
                  best >= 0 ? g->st[best].tz : -1, best >= 0 ? g->st[best].tier : 0, sx, sy, G.cur_x, G.cur_z);
}

/* ── start up ────────────────────────────────────────────────────────── */
static bool warmup(void *u) {
  (void)u;
  if (!G.built) {
    gv_init(cw_tree_root(cw_scene_app_tree()));
    gl_init(cw_tree_root(cw_scene_app_tree()));
    gs_new(&G.g, 4242); /* the world behind the title */
    gs_god_init(&G.rival, &G.g, 1, GS_GENTLE);
    G.step = 1, G.zoom = 1;
    cw_font_preload_range(serif, 32, 126);
    cw_font_preload_range(sans, 32, 126);
    G.built = true;
  }
  return true;
}
static void menu_update(cw_shell_screen screen, void *u) {
  (void)u;
  G.ticks++;
  if (!G.built) return;
  if (!G.in_match) gs_tick(&G.g), G.g.nev = 0;
#if GROUNDSWELL_AUTOPILOT
  if (screen == CW_SHELL_TITLE && !G.in_match) cw_shell_start(1);
#endif
  (void)screen;
  publish();
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  const char *mv[4] = { "move_left", "move_right", "move_up", "move_down" };
  for (int i = 0; i < 4; i++) G.mv[i] = cw_action_find(mv[i]);
  G.raise = cw_action_find("raise"), G.lower = cw_action_find("lower"), G.bar = cw_action_find("bar"), G.poi = cw_action_find("poi");
  G.view_out = cw_action_find("zoom_out"), G.view_in = cw_action_find("zoom_in");
  serif = cw_font_load("fonts/Cinzel.ttf", &(cw_font_desc){ .sdf_padding = 8 });
  sans = cw_ui_font_sans();
  cw_prompt_set_font(sans);
  G.mini = 1;
  cw_shell_init(&(cw_shell_desc){ .title = "GROUNDSWELL", .subtitle = "shape the land, and they will come", .max_players = 1, .prompts_setting = true, .game_save_size = sizeof(gc_save), .game_save_version = 1, .start = start,
                                  .quit = shell_quit, .draw_background = draw_background, 
                                  .pause_item = pause_item, .settings_items = SETTINGS, .settings_item_count = 2, .menu_update = menu_update, .font = serif, .accent = (cw_color){ 1.0f, 0.80f, 0.42f, 1 } });
  gc_init(cw_shell_game_save());
  gm_sound_init();
  cw_quality_full_resolution(true);
  cw_post_settings *ps = cw_pipeline_settings(cw_pipeline_of(cw_scene_app_tree()));
  gm_miniature_init(cw_pipeline_of(cw_scene_app_tree()));
  ps->hdr = true;
  ps->tonemap = CW_TONEMAP_NEUTRAL;
  ps->exposure = 1.35f;
  ps->depth_prepass = true; /* (the leaf cards and the overdrawn land are shaded once) */
  ps->ssao = true, ps->ssao_slices = 1, ps->ssao_radius = 0.7f, ps->ssao_intensity = 0.8f;
  ps->bloom = true, ps->bloom_intensity = 0.05f, ps->bloom_threshold = 1.2f, ps->bloom_knee = 0.5f, ps->bloom_radius = 0.6f, ps->bloom_levels = 4;
  ps->vignette = true, ps->vignette_intensity = 0.16f, ps->vignette_smoothness = 0.6f;
  static const char *names[] = { "game.playing", "game.pop", "game.rival_pop", "game.settlements", "game.walkers", "game.mana", "game.mode", "game.flag",
                                 "game.flag_x", "game.flag_z", "cursor.x", "cursor.z", "view.quarter", "view.step", "ui.focus", "ui.item", "game.tick", "game.shaped",
                                 "game.tier_max", "game.leader", "ui.placing", "view.land_chunks", "view.water_chunks", "view.walkers", "view.buildings",
                                 "view.trees", "game.drowned", "game.battles", "ui.warnings", "input.moves", "game.settled_total", "ui.levelling", "rival.level", "game.phase",
                                 "game.winner", "rival.intent", "ui.hint", "game.seconds_left", "cursor.reach", "game.taken", "rival.taken", "rival.settlements", "ui.guard", "game.met", "view.villagers", "campaign.world", "campaign.at" };
  int32_t *ptrs[] = { &G.d_playing, &G.d_pop, &G.d_rival, &G.d_settles, &G.d_walkers, &G.d_mana, &G.d_mode, &G.d_flag, &G.d_fx, &G.d_fz, &G.d_cx,
                      &G.d_cz, &G.d_quarter, &G.d_step, &G.d_focus, &G.d_item, &G.d_tick, &G.d_shaped, &G.d_tier_max, &G.d_leader, &G.d_placing,
                      &G.d_chunks_land, &G.d_chunks_water, &G.d_inst_walkers, &G.d_inst_bld, &G.d_inst_trees, &G.d_drowned, &G.d_battles, &G.d_warn,
                      &G.d_moved, &G.d_settled, &G.d_levelling, &G.d_level, &G.d_phase, &G.d_winner, &G.d_intent, &G.d_hint, &G.d_left, &G.d_reach, &G.d_taken0,
                      &G.d_taken1, &G.d_rival_homes, &G.d_guard, &G.d_met, &G.d_people, &G.d_world, &G.d_at };
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_field("game.tiers", G.d_tiers, CW_DBG_I32, GS_TIERS + 1);
  cw_debug_f32("cursor.fx", &G.d_cur_x);
  cw_debug_f32("cursor.fz", &G.d_cur_z);
  cw_debug_i32("game.shaped_mine", &G.d_shaped_mine);
  cw_debug_f32("ui.map_x", &G.map_x);
  cw_debug_f32("ui.map_z", &G.map_z);
  cw_debug_f32("rival.x", &G.d_hand_x);
  cw_debug_f32("rival.z", &G.d_hand_z);
  cw_debug_u32("game.hash", &G.d_hash);
  cw_debug_command("goto", "goto <x> <z>: the cursor and the view to a tile", cmd_goto);
  cw_debug_command("mana", "mana <n>: the player's mana", cmd_mana);
  cw_debug_command("level", "level <x> <z> <r> <h>: a square of lattice points (radius r) to height h", cmd_level);
  cw_debug_command("mode", "mode <0 settle|1 gather|2 fight|3 flag>", cmd_mode);
  cw_debug_command("flag", "flag <x> <z>: the rally flag on a tile", cmd_flag);
  cw_debug_command("step", "step <0 close|1 normal|2 wide>: the view", cmd_step);
  cw_debug_command("quarter", "quarter <n>: the view's quarter turns", cmd_quarter);
  cw_debug_command("seed", "seed <n>: a new world from that seed", cmd_seed);
  cw_debug_command("speed", "speed <n>: rules ticks a frame tick (1 to 32)", cmd_speed);
  cw_debug_command("churn", "churn <0|1>: the land at the cursor raised and lowered without pause (the frame cost)", cmd_churn);
  cw_debug_command("grounding", "grounding [lift]: how far the worst thing drawn stands over the shown land", cmd_grounding);
  cw_debug_command("rival", "rival <0 gentle|1 fair|2 fierce|none>: the rival god", cmd_rival);
  cw_debug_command("clock", "clock <seconds>: the match's time on to then (it brings nothing: only The Call brings the last battle)", cmd_clock);
  cw_debug_command("warp", "warp <seconds>: the match run on that long, the newcomer bot playing (150 at most)", cmd_warp);
  cw_debug_command("fate", "fate <0|1>: that people wins", cmd_fate);
  cw_debug_command("calls", "calls <0|1>: whether either god may cast The Call", cmd_calls);
  cw_debug_command("bridge", "bridge: land joins the two first homes", cmd_bridge);
  cw_debug_command("showcase", "showcase: a town by the shore, as it plays", cmd_showcase);
  cw_debug_command("world", "world <1..20> [panel]: a world of the campaign", cmd_world);
  cw_debug_command("stones", "stones: the families' stones near the view, and how many stand on a field, a yard, a path, a home, water or a slope", cmd_stones);
  cw_debug_command("chart", "chart [n] [lost]: the campaign's map (the first n worlds won, so many of the families lost)", cmd_chart);
  cw_debug_command("ending", "ending: the campaign's", cmd_ending);
  cw_debug_command("joints", "joints [old]: how far the worst person's legs and arms stand from its body", cmd_joints);
  cw_debug_command("poses", "poses <0|1|2>: every pose, held still by the cursor (2: the few with something in their arms)", cmd_poses);
  cw_debug_command("scale", "scale <0|1|2>: people against everything else", cmd_scale);
  cw_debug_command("zoom", "zoom <f>: the eye this much nearer", cmd_zoom);
  cw_debug_command("raid", "raid <n> [dx dz]: n bands of the rival's by the cursor, at war", cmd_raid);
  cw_debug_command("part", "part <name> <0|1>: a part of the picture on or off", cmd_part);
  cw_debug_command("woods", "woods <0|1>: a wood on every tile (the frame cost)", cmd_woods);
  cw_debug_command("clash", "clash [n] [n] [str]: the last battle, so many bands of str people a side", cmd_clash);
  cw_debug_command("startle", "startle: those by the cursor throw up their hands", cmd_startle);
  cw_debug_command("power", "power <0..5> [x z] [0|1]: cast one, free", cmd_power);
  cw_debug_command("hero", "hero [dx dz]: the rival's champion by the cursor", cmd_hero);
  cw_debug_command("follow", "follow <0|1>: to that people's champion", cmd_follow);
  cw_debug_command("aim", "aim <0..5|-1>: a power picked", cmd_aim);
  cw_debug_command("mini", "mini <0|1>: the miniature blur", cmd_mini);
  cw_debug_command("crowd", "crowd <n>: that many walkers round the cursor", cmd_crowd);
  cw_debug_command("where", "where: the biggest home on the canvas, and the cursor", cmd_where);
#if GROUNDSWELL_AUTOPILOT
  cw_set_raw_input_filter(bot_filter, NULL);
#else
  (void)bot_filter;
#endif
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Groundswell", .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup,
                             .fixed_update = fixed_update, .render = render, .touch_pointer = true };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
