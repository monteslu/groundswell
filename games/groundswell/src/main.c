/* Groundswell: shape the land, and your people do the rest.
 *
 *   play     the d-pad or the left stick (alike) moves the cursor over the land, and the view follows when it nears
 *            the edge. A held raises the ground at the cursor, B held lowers it, faster the longer. X goes to the
 *            bottom bar (the follower modes, the rally flag, the map) and back, time slowing while there. Y jumps to
 *            the next point of interest; the shoulders turn the view a quarter; select opens the overview map; start
 *            pauses. The keyboard is pad 0 (every host maps it); a touch host draws the pad, and the bar can be tapped.
 *   groundswell_auto plays itself through the same pad with the newcomer bot (bot.c).
 * Debug commands: "goto <x> <z>", "mana <n>", "level <x> <z> <r> <h>" (flatten a square), "mode <0..3>",
 * "flag <x> <z>", "quarter <n>", "seed <n>", "speed <n>" (rules ticks a frame tick). */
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
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "bot.h"
#include "hud.h"
#include "pad_prompts.h"
#include "sim.h"
#include "view.h"

#ifndef GROUNDSWELL_AUTOPILOT
#define GROUNDSWELL_AUTOPILOT 0
#endif

typedef enum { F_MAP, F_BAR, F_OVERVIEW } focus_t;

static struct {
  gs_world g;
  bool in_match, built;
  cw_action mv[4], raise, lower, bar, poi, view_l, view_r, map;
  /* the cursor, the view, the focus */
  float cur_x, cur_z, cam_x, cam_z;
  int quarter;
  focus_t focus;
  int item;
  bool placing;
  int hold_t;                       /* ticks the cursor has moved */
  int shape_dir, shape_wait, shape_n; /* the shaping hold */
  int poi_i;
  float map_x, map_z;
  int slow;                         /* counts ticks in the bar (the rules run one in four) */
  uint32_t ticks;
  /* hints and warnings */
  int hints_done;
  const char *warn;
  float warn_a;
  char tip1[96], tip2[96];
  float tip_x, tip_y;
  cw_texture map_tex;
  uint8_t map_px[GS_W * GS_W * 4];
  uint32_t map_tick;
  gv_ui ui;
  /* debug fields */
  int32_t d_playing, d_pop, d_rival, d_settles, d_walkers, d_mana, d_mode, d_flag, d_fx, d_fz, d_cx, d_cz, d_quarter, d_focus, d_item, d_tick, d_shaped,
      d_tier_max, d_tiers[GS_TIERS + 1], d_leader, d_placing, d_chunks_land, d_chunks_water, d_inst_walkers, d_inst_bld, d_inst_trees, d_drowned,
      d_battles, d_warn, d_moved, d_settled, d_hash_lo;
  float d_cur_x, d_cur_z;
  uint32_t d_hash;
} G;

static cw_font serif, sans;

/* ── the match ───────────────────────────────────────────────────────── */
static void begin(uint32_t seed) {
  if (!seed) seed = 0x51f1e1du ^ (G.ticks * 2654435761u);
  gs_new(&G.g, seed);
  G.in_match = true;
  G.cur_x = 39.5f, G.cur_z = 66.5f, G.cam_x = 37, G.cam_z = 66;
  G.quarter = 0, G.focus = F_MAP, G.item = HUD_MODE0, G.placing = false;
  G.hold_t = G.shape_dir = G.shape_wait = G.shape_n = 0;
  G.hints_done = 0, G.warn = NULL, G.warn_a = 0;
  gv_reset();
}
static void start(int players, void *u) { (void)players, (void)u; begin(0); }
static void shell_quit(void *u) { (void)u; G.in_match = false; }
static void draw_background(cw_shell_screen s, cw_vec2 canvas, void *u) { (void)s, (void)canvas, (void)u; } /* the world shows through */
static const char *const PAUSE_ITEMS[2] = { "New world", NULL };
static void pause_item(int index, void *u) { (void)u; if (index == 0 && G.in_match) begin(0); }

static void warn(const char *s) { G.warn = s, G.warn_a = 3.0f, G.d_warn++; }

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
  float speed = (4.5f + 13.0f * ramp * ramp) * mag;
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
  const float RX = 11.0f, FWD = 8.0f, BACK = 5.0f;
  float ox = a > RX ? a - RX : a < -RX ? a + RX : 0, ob = b > FWD ? b - FWD : b < -BACK ? b + BACK : 0;
  G.cam_x += rx * ox + fx * ob, G.cam_z += rz * ox + fz * ob;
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
  int n = 0;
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
  if (!n) return;
  G.poi_i = (G.poi_i + 1) % n;
  jump_to(px[G.poi_i], pz[G.poi_i]);
}

/* ── shaping ─────────────────────────────────────────────────────────── */
static void shape_hold(void) {
  bool up = cw_action_pressed(0, G.raise), dn = cw_action_pressed(0, G.lower);
  int dir = up == dn ? 0 : up ? 1 : -1;
  if (dir != G.shape_dir) G.shape_dir = dir, G.shape_wait = 0, G.shape_n = 0;
  if (!dir) return;
  if (G.shape_wait > 0) { G.shape_wait--; return; }
  int px = (int)lroundf(G.cur_x), pz = (int)lroundf(G.cur_z);
  int r = gs_shape(&G.g, 0, px, pz, dir);
  if (r > 0) {
    G.shape_n++;
    cw_input_rumble(0, 0.25f, 0.12f, 60);
    /* faster the longer it is held */
    G.shape_wait = G.shape_n < 2 ? 18 : G.shape_n < 4 ? 12 : G.shape_n < 8 ? 8 : 5;
  } else if (r < 0) {
    warn("Not enough mana: your people's faith fills the bar.");
    G.shape_wait = 40;
  } else G.shape_wait = 10; /* the top of the world, or its rim */
}

/* ── the bar ─────────────────────────────────────────────────────────── */
static void use_item(int i) {
  if (i >= HUD_MODE0 && i <= HUD_MODE3) {
    gs_set_mode(&G.g, 0, (gs_mode)(i - HUD_MODE0));
    if (i == HUD_MODE3 && !G.g.flag_set[0]) warn("Plant the rally flag first: {bar}, then the flag.");
    cw_input_rumble(0, 0.2f, 0.2f, 60);
  } else if (i == HUD_FLAG) {
    G.placing = true, G.focus = F_MAP;
  } else if (i == HUD_MAP) {
    G.focus = F_OVERVIEW, G.map_x = G.cur_x, G.map_z = G.cur_z;
  } else warn("That power comes in a later world.");
}
static void plant_flag(void) {
  gs_set_flag(&G.g, 0, (int)G.cur_x, (int)G.cur_z);
  /* planting it calls the people (the mode can be changed in the bar) */
  gs_set_mode(&G.g, 0, GS_MODE_FLAG);
  G.placing = false;
  cw_input_rumble(0, 0.4f, 0.3f, 120);
}

/* ── the newcomer's hints: what to do next, in the order the game teaches it ── */
static const char *hint_text(void) {
  const gs_world *g = &G.g;
  if (G.placing) return "Move the cursor where you want them, then {raise} plants the flag.  {lower} cancels.";
  if (G.focus == F_BAR) return "{move_left|move_right} choose   {raise} use   {lower} or {bar} back to the land";
  if (G.hints_done == 0) {
    if (g->shaped_points >= 3) G.hints_done = 1;
    return "Hold {raise} to raise the land, hold {lower} to lower it.";
  }
  if (G.hints_done == 1) {
    /* until one of their homes is a hall (tier 4), or a good while has passed */
    for (int i = 0; i < g->nst; i++)
      if (g->shaped_points >= 12 && g->st[i].alive && g->st[i].faction == 0 && g->st[i].tier >= 4) G.hints_done = 2;
    if (g->tick > 150 * GS_TPS) G.hints_done = 2;
    return "Flatten ground beside your people's homes: each level green tile is a field, and more fields make a bigger home.";
  }
  if (G.hints_done == 2) {
    if (g->flag_set[0]) G.hints_done = 3;
    return "{bar}, then choose the flag: plant it and your people walk to it.";
  }
  if (G.hints_done == 3) {
    if (g->mode[0] == GS_MODE_SETTLE) G.hints_done = 4;
    return "Set them back to Settle in the bar ({bar}) so they spread out again.";
  }
  return NULL;
}

/* ── the tick ────────────────────────────────────────────────────────── */
static void publish(void) {
  const gs_world *g = &G.g;
  G.d_playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  G.d_pop = g->pop[0], G.d_rival = g->pop[1], G.d_settles = g->settles[0], G.d_walkers = g->walkers[0], G.d_mana = (int32_t)g->mana[0];
  G.d_mode = (int32_t)g->mode[0], G.d_flag = g->flag_set[0], G.d_fx = g->flag_x[0], G.d_fz = g->flag_z[0];
  G.d_cx = (int32_t)lroundf(G.cur_x), G.d_cz = (int32_t)lroundf(G.cur_z), G.d_quarter = G.quarter, G.d_focus = (int32_t)G.focus, G.d_item = G.item;
  G.d_tick = (int32_t)g->tick, G.d_shaped = g->shaped_points, G.d_placing = G.placing;
  G.d_tier_max = 0;
  for (int t = 0; t <= GS_TIERS; t++) {
    G.d_tiers[t] = g->tiers[0][t];
    if (g->tiers[0][t]) G.d_tier_max = t;
  }
  G.d_leader = g->leader[0], G.d_drowned = g->drowned_total, G.d_battles = g->battles, G.d_settled = g->settled_total;
  G.d_cur_x = G.cur_x, G.d_cur_z = G.cur_z;
  if ((g->tick % 30) == 0) G.d_hash = gs_hash(g);
  gv_counts(&G.d_chunks_land, &G.d_chunks_water, &G.d_inst_walkers, &G.d_inst_bld, &G.d_inst_trees);
}

static int tick_scale = 1;
static bool churn;
static void sim_tick(void) {
  gs_tick(&G.g);
  gv_events(&G.g);
  for (int i = 0; i < G.g.nev; i++) {
    const gs_event *e = &G.g.ev[i];
    if (e->kind == GS_EV_TIER && e->b > e->c && G.g.st[e->a].faction == 0) cw_input_rumble(0, 0.35f, 0.15f, 160);
    if (e->kind == GS_EV_RUIN && e->c == 0) {
      cw_input_rumble(0, 0.7f, 0.3f, 250);
      warn(e->b == 1 ? "The water took a settlement: keep homes above the sea." : e->b == 2 ? "The rival took a settlement." : "A settlement fell: its ground is no longer level.");
    }
    if (e->kind == GS_EV_DROWN && e->a == 0) warn("Your people are drowning: raise dry land for them.");
    if (e->kind == GS_EV_BATTLE) warn("Your people are fighting the rival's.");
  }
}

/* a test's scene (GROUNDSWELL_STAGE=show: the program survey's, every kind of thing at once; or a debug command) */
static void stage_show(void) {
  gs_world *g = &G.g;
  gs_set_flag(g, 0, 38, 66);
  for (int i = 0; i < 6; i++) gs_spawn_walker(g, 0, 36.5f + (float)i * 0.7f, 63.5f, 2 + i * 3);
  for (int i = 0; i < 4; i++) gs_spawn_walker(g, 1, 38.5f + (float)i * 0.7f, 63.9f, 2);
  for (int z = 70; z < 78; z++)
    for (int x = 30; x < 38; x++) gs_set_height(g, x, z, 4);
  gs_found(g, 0, 33, 73, 40);
  gs_set_mode(g, 0, GS_MODE_FLAG);
  G.placing = true;
  jump_to(35.5f, 75.5f); /* over open flat ground: the settle preview shows */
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
  cw_vec2 v = cw_input_vector(0, G.mv[0], G.mv[1], G.mv[2], G.mv[3], CW_DEADZONE_SCALED_RADIAL, 0.2f);
  bool jp_raise = cw_action_just_pressed(0, G.raise), jp_lower = cw_action_just_pressed(0, G.lower), jp_bar = cw_action_just_pressed(0, G.bar);
  if (cw_action_just_pressed(0, G.view_l)) G.quarter--;
  if (cw_action_just_pressed(0, G.view_r)) G.quarter++;
  /* the bar tapped (a finger or the mouse) */
  cw_pointer pt = cw_input_pointer();
  if (pt.present && pt.pressed) {
    cw_vec2 p = cw_r2d_window_to_canvas(pt.pos);
    float mx, mz;
    if (G.focus == F_OVERVIEW && hud_map_at(p.x, p.y, &mx, &mz)) jump_to(mx, mz), G.focus = F_MAP;
    else {
      int it = hud_item_at(p.x, p.y);
      if (it >= 0 && G.focus != F_OVERVIEW) G.item = it, use_item(it);
      else if (G.focus == F_MAP) {
        float x, z;
        if (gv_pick(p.x, p.y, &x, &z)) {
          G.cur_x = x, G.cur_z = z;
          if (G.placing) plant_flag();
        }
      }
    }
  }
  switch (G.focus) {
  case F_OVERVIEW:
    if (cw_action_just_pressed(0, G.map) || jp_lower) { G.focus = F_MAP; break; }
    if (jp_raise) { jump_to(G.map_x, G.map_z); G.focus = F_MAP; break; }
    {
      /* the map's cursor moves on the map's own axes, quickly */
      float sp = 40.0f / GS_TPS;
      G.map_x = fminf(fmaxf(G.map_x + v.x * sp, 1), GS_W - 1), G.map_z = fminf(fmaxf(G.map_z + v.y * sp, 1), GS_W - 1);
    }
    break;
  case F_BAR:
    if (jp_bar || jp_lower) { G.focus = F_MAP; break; }
    if (cw_action_just_pressed(0, G.mv[0])) G.item = (G.item + HUD_ITEMS - 1) % HUD_ITEMS;
    if (cw_action_just_pressed(0, G.mv[1])) G.item = (G.item + 1) % HUD_ITEMS;
    if (cw_action_just_pressed(0, G.map)) { G.focus = F_OVERVIEW, G.map_x = G.cur_x, G.map_z = G.cur_z; break; }
    if (jp_raise) use_item(G.item);
    break;
  default:
    if (cw_action_just_pressed(0, G.map)) { G.focus = F_OVERVIEW, G.map_x = G.cur_x, G.map_z = G.cur_z; break; }
    if (jp_bar) { G.focus = F_BAR, G.placing = false; break; }
    if (cw_action_just_pressed(0, G.poi)) next_poi();
    move_cursor(v, 1.0f / GS_TPS);
    edge_scroll();
    if (G.placing) {
      if (jp_lower) G.placing = false;
      else if (jp_raise) plant_flag();
      G.shape_dir = 0;
    } else shape_hold();
    break;
  }
  /* the frame-cost test's land: shaped at the fastest a held button does, up for a second and down for one */
  if (churn && G.ticks % 5 == 0) {
    G.g.mana[0] = GS_MANA_MAX;
    gs_shape(&G.g, 0, (int)lroundf(G.cur_x), (int)lroundf(G.cur_z), (G.ticks / 60) & 1 ? 1 : -1);
  }
  /* time slows while the bar or the overview has the focus */
  bool slow = G.focus != F_MAP;
  if (slow) {
    if (++G.slow % 4 == 0) sim_tick();
  } else
    for (int i = 0; i < tick_scale; i++) sim_tick();
  publish();
}

/* ── the frame ───────────────────────────────────────────────────────── */
static void fill_ui(void) {
  gv_ui *ui = &G.ui;
  memset(ui, 0, sizeof *ui);
  ui->cur_x = G.cur_x, ui->cur_z = G.cur_z;
  ui->pt_x = (int)lroundf(G.cur_x), ui->pt_z = (int)lroundf(G.cur_z);
  ui->cam_x = G.cam_x, ui->cam_z = G.cam_z, ui->quarter = G.quarter;
  ui->cursor = G.in_match && G.focus == F_MAP;
  ui->placing_flag = G.placing;
  ui->shaping = G.focus == F_MAP && !G.placing ? G.shape_dir : 0;
  /* the walkers near the cursor show their way */
  const gs_world *g = &G.g;
  float best[16];
  for (int i = 0; i < g->nwk; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive || w->faction != 0) continue;
    float dx = w->x - G.cur_x, dz = w->z - G.cur_z, d = dx * dx + dz * dz;
    if (d > 7.5f * 7.5f) continue;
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
  if (o) {
    const gs_settle *s = &g->st[o - 1];
    snprintf(G.tip1, sizeof G.tip1, "%s%s", s->faction ? "Rival " : "", GS_TIER_NAME[s->tier]);
    if (G.tip1[0] >= 'a' && G.tip1[0] <= 'z') G.tip1[0] = (char)(G.tip1[0] - 32);
    snprintf(G.tip2, sizeof G.tip2, "%d of %d people, %d fields", s->pop, gs_capacity(s->tier), s->fields);
    return;
  }
  for (int i = 0; i < G.ui.nfocus; i++) {
    const gs_walker *w = &g->wk[G.ui.focus_walkers[i]];
    float dx = w->x - G.cur_x, dz = w->z - G.cur_z;
    if (dx * dx + dz * dz > 1.0f) continue;
    static const char *const DOING[GS_W_STATES] = { "thinking", "going to settle", "looking for flat ground", "going to the flag", "leads your people", "joining another band",
                                                    "hunting the rival", "fighting", "storming a rival home" };
    snprintf(G.tip1, sizeof G.tip1, w->leader ? "The leader" : "%d %s", w->str, w->str == 1 ? "person" : "people");
    snprintf(G.tip2, sizeof G.tip2, "%s", DOING[w->state]);
    return;
  }
  int fields, tier = gs_site(g, tx, tz, 0, &fields);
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
  if (G.built) {
    if (!G.in_match) {
      /* the title: a slow drift over the land */
      G.cam_x = 64 + 30 * cosf((float)now * 0.05f), G.cam_z = 64 + 24 * sinf((float)now * 0.05f);
      clamp_cam();
    }
    fill_ui();
    if (!G.in_match) G.ui.cursor = false;
    /* slowed (the bar, the map), a rules tick spreads over four frame ticks */
    float a = G.in_match && G.focus != F_MAP ? ((float)(G.slow % 4) + (float)alpha) * 0.25f : (float)alpha;
    gv_frame(&G.g, &G.ui, a, dt);
  }
  if (G.warn_a > 0) G.warn_a -= dt;
  if (G.in_match && cw_shell_hud_shown() && !cw_test_env("GROUNDSWELL_NO_HUD")) {
    if (G.focus == F_OVERVIEW && (!G.map_tick || G.g.tick - G.map_tick > 30)) {
      hud_map_pixels(&G.g, G.map_px);
      if (!G.map_tex.id) G.map_tex = cw_texture_from_pixels(GS_W, GS_W, G.map_px, &(cw_texture_desc){ 0 });
      else cw_texture_update(G.map_tex, G.map_px);
      G.map_tick = G.g.tick ? G.g.tick : 1;
    }
    tooltip();
    hud_state hs = { .g = &G.g, .ui = &G.ui, .serif = serif, .sans = sans, .bar_focus = G.focus == F_BAR, .overview = G.focus == F_OVERVIEW,
                     .placing = G.placing, .item = G.item, .map_x = G.map_x, .map_z = G.map_z, .hint = hint_text(), .warn = G.warn, .warn_a = G.warn_a,
                     .tip1 = G.tip1[0] ? G.tip1 : NULL, .tip2 = G.tip2[0] ? G.tip2 : NULL, .tip_x = G.tip_x, .tip_y = G.tip_y, .map = G.map_tex, .dt = dt };
    cw_r2d_begin(NULL);
    hud_draw(&hs);
    cw_r2d_end();
  }
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY);
  cw_shell_draw();
}

/* ── the bot through the pad (groundswell_auto) ──────────────────────── */
static struct {
  gs_bot bot;
  int phase, wait, px, pz, dir;
  uint32_t t0;
} AB;
static void bot_filter(cw_raw_input *in, uint64_t frame, void *u) {
  (void)frame, (void)u;
  if (!G.in_match || cw_shell_screen_now() != CW_SHELL_PLAY) return;
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  const char *mode = cw_test_env("GROUNDSWELL_BOT"); /* idle: the gates' control, nobody plays */
  if (mode && !strcmp(mode, "idle")) return;
  if (cw_test_env("GROUNDSWELL_STAGE")) return; /* the survey's scene plays by itself */
  gs_world *g = &G.g;
  /* the order the hints teach: shape land round the homes; at two minutes, plant the flag by the biggest home; at
   * two and a half, settle again */
  uint32_t t = g->tick;
  if (AB.wait > 0) { AB.wait--; return; }
  if (t > 120 * GS_TPS && t < 150 * GS_TPS && !g->flag_set[0]) {
    if (G.focus == F_MAP && !G.placing) { in->pads[0].buttons |= 1u << CW_PAD_WEST, in->pads[0].pressed |= 1u << CW_PAD_WEST, AB.wait = 6; return; }
    if (G.focus == F_BAR) {
      if (G.item != HUD_FLAG) in->pads[0].buttons |= 1u << CW_PAD_RIGHT, in->pads[0].pressed |= 1u << CW_PAD_RIGHT, AB.wait = 6;
      else in->pads[0].buttons |= 1u << CW_PAD_SOUTH, in->pads[0].pressed |= 1u << CW_PAD_SOUTH, AB.wait = 10;
      return;
    }
    if (G.placing) { in->pads[0].buttons |= 1u << CW_PAD_SOUTH, in->pads[0].pressed |= 1u << CW_PAD_SOUTH, AB.wait = 6; return; }
  }
  if (t > 180 * GS_TPS && g->mode[0] != GS_MODE_SETTLE) {
    if (G.focus == F_MAP) { in->pads[0].buttons |= 1u << CW_PAD_WEST, in->pads[0].pressed |= 1u << CW_PAD_WEST, AB.wait = 6; return; }
    if (G.item != HUD_MODE0) { in->pads[0].buttons |= 1u << CW_PAD_LEFT, in->pads[0].pressed |= 1u << CW_PAD_LEFT, AB.wait = 6; return; }
    in->pads[0].buttons |= 1u << CW_PAD_SOUTH, in->pads[0].pressed |= 1u << CW_PAD_SOUTH, AB.wait = 10;
    return;
  }
  if (G.focus == F_BAR && AB.wait == 0) { in->pads[0].buttons |= 1u << CW_PAD_WEST, in->pads[0].pressed |= 1u << CW_PAD_WEST, AB.wait = 10; return; }
  int px, pz, dir;
  if (!gs_bot_next(&AB.bot, g, (int)lroundf(G.cur_x), (int)lroundf(G.cur_z), &px, &pz, &dir)) return;
  float dx = (float)px - G.cur_x, dz = (float)pz - G.cur_z;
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
  int bit = dir > 0 ? CW_PAD_SOUTH : CW_PAD_EAST;
  if (!(G.shape_dir)) in->pads[0].pressed |= 1u << bit;
  in->pads[0].buttons |= 1u << bit;
}

/* ── debug commands ──────────────────────────────────────────────────── */
static void cmd_goto(int argc, const char **argv, cw_reply *r) {
  if (argc < 3) { cw_reply_error(r, "usage: goto <x> <z>"); return; }
  if (!G.in_match) begin(4242);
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
static void cmd_mode(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) gs_set_mode(&G.g, 0, (gs_mode)(atoi(argv[1]) & 3));
  cw_reply_printf(r, "{\"mode\":%d}", (int)G.g.mode[0]);
}
static void cmd_flag(int argc, const char **argv, cw_reply *r) {
  if (argc < 3) { cw_reply_error(r, "usage: flag <x> <z>"); return; }
  gs_set_flag(&G.g, 0, atoi(argv[1]), atoi(argv[2]));
  cw_reply_printf(r, "{\"flag\":[%d,%d]}", G.g.flag_x[0], G.g.flag_z[0]);
}
static void cmd_quarter(int argc, const char **argv, cw_reply *r) {
  if (argc > 1) G.quarter = atoi(argv[1]);
  cw_reply_printf(r, "{\"quarter\":%d}", G.quarter);
}
static void cmd_seed(int argc, const char **argv, cw_reply *r) {
  uint32_t s = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : 1;
  begin(s);
  cw_reply_printf(r, "{\"seed\":%u}", s);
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
  float t, w, o, e, l;
  int n;
  gv_grounding(argc > 1 ? (float)atof(argv[1]) : 0, &t, &w, &o, &e, &l, &n);
  cw_reply_printf(r, "{\"tents\":%.3f,\"walls\":%.3f,\"towers\":%.3f,\"trees\":%.3f,\"legs\":%.3f,\"checked\":%d}", t, w, o, e, l, n);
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
    gs_new(&G.g, 4242); /* the world behind the title */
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
  if (!G.in_match) gs_tick(&G.g);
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
  G.view_l = cw_action_find("view_left"), G.view_r = cw_action_find("view_right"), G.map = cw_action_find("map");
  serif = cw_font_load("fonts/Cinzel.ttf", &(cw_font_desc){ .sdf_padding = 8 });
  sans = cw_ui_font_sans();
  cw_prompt_set_font(sans);
  cw_shell_init(&(cw_shell_desc){ .title = "GROUNDSWELL", .subtitle = "shape the land, and they will come", .max_players = 1, .prompts_setting = true, .start = start,
                                  .quit = shell_quit, .draw_background = draw_background, .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] },
                                  .pause_item = pause_item, .menu_update = menu_update, .font = serif, .accent = (cw_color){ 1.0f, 0.80f, 0.42f, 1 } });
  cw_quality_full_resolution(true);
  cw_post_settings *ps = cw_pipeline_settings(cw_pipeline_of(cw_scene_app_tree()));
  ps->hdr = true;
  ps->tonemap = CW_TONEMAP_AGX;
  ps->exposure = 1.0f;
  ps->bloom = true, ps->bloom_intensity = 0.05f, ps->bloom_threshold = 1.2f, ps->bloom_knee = 0.5f, ps->bloom_radius = 0.6f, ps->bloom_levels = 4;
  ps->vignette = true, ps->vignette_intensity = 0.2f, ps->vignette_smoothness = 0.6f;
  static const char *names[] = { "game.playing", "game.pop", "game.rival_pop", "game.settlements", "game.walkers", "game.mana", "game.mode", "game.flag",
                                 "game.flag_x", "game.flag_z", "cursor.x", "cursor.z", "view.quarter", "ui.focus", "ui.item", "game.tick", "game.shaped",
                                 "game.tier_max", "game.leader", "ui.placing", "view.land_chunks", "view.water_chunks", "view.walkers", "view.buildings",
                                 "view.trees", "game.drowned", "game.battles", "ui.warnings", "input.moves", "game.settled_total" };
  int32_t *ptrs[] = { &G.d_playing, &G.d_pop, &G.d_rival, &G.d_settles, &G.d_walkers, &G.d_mana, &G.d_mode, &G.d_flag, &G.d_fx, &G.d_fz, &G.d_cx,
                      &G.d_cz, &G.d_quarter, &G.d_focus, &G.d_item, &G.d_tick, &G.d_shaped, &G.d_tier_max, &G.d_leader, &G.d_placing,
                      &G.d_chunks_land, &G.d_chunks_water, &G.d_inst_walkers, &G.d_inst_bld, &G.d_inst_trees, &G.d_drowned, &G.d_battles, &G.d_warn,
                      &G.d_moved, &G.d_settled };
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_field("game.tiers", G.d_tiers, CW_DBG_I32, GS_TIERS + 1);
  cw_debug_f32("cursor.fx", &G.d_cur_x);
  cw_debug_f32("cursor.fz", &G.d_cur_z);
  cw_debug_u32("game.hash", &G.d_hash);
  cw_debug_command("goto", "goto <x> <z>: the cursor and the view to a tile", cmd_goto);
  cw_debug_command("mana", "mana <n>: the player's mana", cmd_mana);
  cw_debug_command("level", "level <x> <z> <r> <h>: a square of lattice points (radius r) to height h", cmd_level);
  cw_debug_command("mode", "mode <0 settle|1 gather|2 fight|3 flag>", cmd_mode);
  cw_debug_command("flag", "flag <x> <z>: the rally flag on a tile", cmd_flag);
  cw_debug_command("quarter", "quarter <n>: the view's quarter turns", cmd_quarter);
  cw_debug_command("seed", "seed <n>: a new world from that seed", cmd_seed);
  cw_debug_command("speed", "speed <n>: rules ticks a frame tick (1 to 32)", cmd_speed);
  cw_debug_command("churn", "churn <0|1>: the land at the cursor raised and lowered without pause (the frame cost)", cmd_churn);
  cw_debug_command("grounding", "grounding [lift]: how far the worst thing drawn stands over the shown land", cmd_grounding);
  cw_debug_command("crowd", "crowd <n>: that many walkers round the cursor", cmd_crowd);
  cw_debug_command("where", "where: the biggest home on the canvas, and the cursor", cmd_where);
#if GROUNDSWELL_AUTOPILOT
  gs_bot_init(&AB.bot);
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
