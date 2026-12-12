/* Groundswell's screen furniture (hud.h). */
#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/prompt.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "powers.h"

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color INK = { 0.97f, 0.95f, 0.90f, 1 }, QUIET = { 0.72f, 0.74f, 0.78f, 1 }, GOLD = { 1.0f, 0.80f, 0.35f, 1 };
static const cw_color TEAM[GS_FACTIONS] = { { 0.40f, 0.65f, 1.0f, 1 }, { 1.0f, 0.42f, 0.32f, 1 } };

static float text(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .shadow_color = rgba(0, 0, 0, 0.75f * c.a), .shadow_offset = cw_v2(0, size * 0.04f), .shadow_softness = size * 0.06f };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  if (al == CW_ALIGN_CENTER) x -= m.width * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= m.width;
  cw_r2d_text(f, s, cw_v2(x, y), &st);
  return m.width;
}
static void panel(float x, float y, float w, float h, float r) {
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), r, 0, rgba(0.05f, 0.06f, 0.09f, 0.72f));
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, h), r, 1.5f, 0, rgba(1, 0.92f, 0.75f, 0.16f));
}

/* ── the bar's places ────────────────────────────────────────────────── */
#define BAR_Y 958.0f
#define BAR_H 112.0f
static cw_rect item_rect(int i) {
  if (i <= HUD_POWER5) return cw_rect_make(420 + (float)(i - HUD_POWER0) * 78, BAR_Y + 12, 70, 70);
  if (i <= HUD_MODE3) return cw_rect_make(896 + (float)(i - HUD_MODE0) * 154, BAR_Y + 10, 146, 92);
  return cw_rect_make(1522 + (float)(i - HUD_FLAG) * 122, BAR_Y + 10, 114, 92);
}
bool hud_has(const gs_world *g, int i) {
  if (i <= HUD_POWER5) return g->allow[0] >> (i - HUD_POWER0) & 1;
  if (i <= HUD_MODE3) return i - HUD_MODE0 == GS_MODE_FLAG ? (g->tools & GS_TOOL_FLAG) != 0 : (g->tools & GS_TOOL_MODES) != 0;
  return i != HUD_FLAG || (g->tools & GS_TOOL_FLAG);
}
int hud_item_at(float x, float y) {
  for (int i = 0; i < HUD_ITEMS; i++) {
    cw_rect r = item_rect(i);
    if (x >= r.x - 4 && x <= r.x + r.w + 4 && y >= r.y - 8 && y <= r.y + r.h + 14) return i;
  }
  return -1;
}

/* small pictures, drawn from shapes (centred on c, about s across) */
static void pic_house(cw_vec2 c, float s, cw_color k) {
  cw_r2d_rect(cw_rect_make(c.x - s * 0.32f, c.y - s * 0.05f, s * 0.64f, s * 0.42f), k);
  cw_vec2 roof[3] = { { c.x - s * 0.44f, c.y - s * 0.05f }, { c.x, c.y - s * 0.42f }, { c.x + s * 0.44f, c.y - s * 0.05f } };
  cw_r2d_polygon(roof, 3, k);
}
static void pic_gather(cw_vec2 c, float s, cw_color k) {
  cw_r2d_circle(cw_v2(c.x - s * 0.2f, c.y + s * 0.12f), s * 0.13f, 0, k);
  cw_r2d_circle(cw_v2(c.x + s * 0.2f, c.y + s * 0.12f), s * 0.13f, 0, k);
  cw_r2d_circle(cw_v2(c.x, c.y - s * 0.18f), s * 0.15f, 0, k);
  for (int i = -1; i <= 1; i += 2) cw_r2d_line(cw_v2(c.x + (float)i * s * 0.42f, c.y + s * 0.3f), cw_v2(c.x + (float)i * s * 0.28f, c.y + s * 0.2f), s * 0.07f, k);
}
static void pic_fight(cw_vec2 c, float s, cw_color k) {
  for (int i = -1; i <= 1; i += 2) {
    float d = (float)i;
    cw_r2d_line(cw_v2(c.x - d * s * 0.36f, c.y - s * 0.36f), cw_v2(c.x + d * s * 0.28f, c.y + s * 0.28f), s * 0.09f, k);
    cw_r2d_line(cw_v2(c.x + d * s * 0.12f, c.y + s * 0.30f), cw_v2(c.x + d * s * 0.34f, c.y + s * 0.08f), s * 0.08f, k);
  }
}
static void pic_flag(cw_vec2 c, float s, cw_color k) {
  cw_r2d_rect(cw_rect_make(c.x - s * 0.22f, c.y - s * 0.42f, s * 0.07f, s * 0.84f), k);
  cw_vec2 f[3] = { { c.x - s * 0.15f, c.y - s * 0.42f }, { c.x + s * 0.36f, c.y - s * 0.22f }, { c.x - s * 0.15f, c.y - s * 0.02f } };
  cw_r2d_polygon(f, 3, k);
}
static void pic_map(cw_vec2 c, float s, cw_color k) {
  cw_r2d_round_rect_lines(cw_rect_make(c.x - s * 0.40f, c.y - s * 0.32f, s * 0.80f, s * 0.64f), 4, 3, 0, k);
  cw_r2d_line(cw_v2(c.x - s * 0.13f, c.y - s * 0.32f), cw_v2(c.x - s * 0.13f, c.y + s * 0.32f), 2.5f, k);
  cw_r2d_line(cw_v2(c.x + s * 0.13f, c.y - s * 0.32f), cw_v2(c.x + s * 0.13f, c.y + s * 0.32f), 2.5f, k);
}
static void pic_level(cw_vec2 c, float s, cw_color k) {
  cw_r2d_rect(cw_rect_make(c.x - s * 0.42f, c.y + s * 0.10f, s * 0.84f, s * 0.22f), k);
  cw_r2d_line(cw_v2(c.x - s * 0.42f, c.y - s * 0.06f), cw_v2(c.x + s * 0.42f, c.y - s * 0.06f), s * 0.06f, k);
  for (int i = -1; i <= 1; i += 2) {
    cw_vec2 t[3] = { { c.x + (float)i * s * 0.24f - s * 0.12f, c.y - s * 0.30f }, { c.x + (float)i * s * 0.24f + s * 0.12f, c.y - s * 0.30f }, { c.x + (float)i * s * 0.24f, c.y - s * 0.12f } };
    cw_r2d_polygon(t, 3, k);
  }
}
static void pic_hand(cw_vec2 c, float s, cw_color k) {
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.22f, c.y - s * 0.06f, s * 0.44f, s * 0.40f), s * 0.12f, 0, k);
  for (int i = 0; i < 4; i++) cw_r2d_round_rect(cw_rect_make(c.x - s * 0.22f + (float)i * s * 0.115f, c.y - s * (i == 1 || i == 2 ? 0.42f : 0.34f), s * 0.09f, s * 0.45f), s * 0.045f, 0, k);
  cw_r2d_line(cw_v2(c.x + s * 0.20f, c.y + s * 0.16f), cw_v2(c.x + s * 0.40f, c.y - s * 0.04f), s * 0.11f, k);
}
/* the powers' */
static void pic_power(int p, cw_vec2 c, float s, cw_color k) {
#define P(u_, v_) { c.x + (u_) * s, c.y + (v_) * s }
  cw_color dim = rgba(k.r, k.g, k.b, k.a * 0.55f);
  switch (p) {
  case GS_P_QUAKE: { /* split ground */
    cw_vec2 l[5] = { P(-0.46f, -0.06f), P(-0.08f, -0.06f), P(-0.16f, 0.12f), P(-0.04f, 0.22f), P(-0.10f, 0.40f) }, lb[3] = { P(-0.46f, 0.40f), P(-0.46f, -0.06f), P(-0.10f, 0.40f) };
    cw_vec2 r[5] = { P(0.10f, 0.02f), P(0.46f, 0.02f), P(0.46f, 0.42f), P(0.04f, 0.42f), P(0.14f, 0.22f) };
    cw_r2d_polygon(l, 5, k), cw_r2d_polygon(lb, 3, k), cw_r2d_polygon(r, 5, k);
    cw_vec2 bolt[6] = { P(0.10f, -0.46f), P(-0.10f, -0.20f), P(0.02f, -0.20f), P(-0.04f, 0.0f), P(0.16f, -0.28f), P(0.04f, -0.28f) };
    cw_r2d_polygon(bolt, 6, k);
    break;
  }
  case GS_P_MIRE: /* a head and an arm over the mud */
    cw_r2d_circle(cw_v2(c.x - s * 0.08f, c.y - s * 0.10f), s * 0.11f, 0, k);
    cw_r2d_line(cw_v2(c.x + s * 0.12f, c.y + s * 0.10f), cw_v2(c.x + s * 0.22f, c.y - s * 0.34f), s * 0.08f, k);
    for (int i = 0; i < 3; i++) cw_r2d_round_rect(cw_rect_make(c.x - s * (0.42f - 0.06f * (float)i), c.y + s * (0.10f + 0.12f * (float)i), s * (0.84f - 0.12f * (float)i), s * 0.07f), s * 0.035f, 0, i ? dim : k);
    break;
  case GS_P_HERO: { /* a sword */
    cw_vec2 b[5] = { P(-0.06f, -0.30f), P(0, -0.46f), P(0.06f, -0.30f), P(0.06f, 0.16f), P(-0.06f, 0.16f) };
    cw_r2d_polygon(b, 5, k);
    cw_r2d_round_rect(cw_rect_make(c.x - s * 0.22f, c.y + s * 0.15f, s * 0.44f, s * 0.08f), s * 0.04f, 0, k);
    cw_r2d_round_rect(cw_rect_make(c.x - s * 0.05f, c.y + s * 0.22f, s * 0.10f, s * 0.22f), s * 0.05f, 0, k);
    break;
  }
  case GS_P_MOUNT: {
    cw_vec2 m[4] = { P(-0.46f, 0.38f), P(-0.13f, -0.10f), P(0.13f, -0.10f), P(0.46f, 0.38f) };
    cw_r2d_polygon(m, 4, k);
    for (int i = -1; i <= 1; i++) cw_r2d_line(cw_v2(c.x + (float)i * s * 0.06f, c.y - s * 0.16f), cw_v2(c.x + (float)i * s * 0.24f, c.y - s * (i ? 0.34f : 0.46f)), s * 0.08f, k);
    break;
  }
  case GS_P_TIDE:
    for (int w = 0; w < 3; w++) {
      cw_vec2 q[13];
      for (int i = 0; i < 13; i++) q[i] = cw_v2(c.x + s * (-0.44f + 0.88f * (float)i / 12), c.y + s * (-0.24f + 0.24f * (float)w) + sinf((float)i * 0.95f + (float)w) * s * 0.085f);
      cw_r2d_polyline(q, 13, s * 0.085f, false, w ? dim : k);
    }
    break;
  default: { /* the hill, and everybody's arrow at it */
    cw_r2d_arc(cw_v2(c.x, c.y + s * 0.36f), 0, s * 0.34f, 3.14159f, 6.28318f, 24, k);
    for (int i = -1; i <= 1; i++) {
      cw_vec2 a[3] = { P(0.32f * (float)i - 0.09f, -0.36f), P(0.32f * (float)i + 0.09f, -0.36f), P(0.22f * (float)i, -0.10f) };
      cw_r2d_polygon(a, 3, k);
    }
  }
  }
#undef P
}
static void pic(int item, cw_vec2 c, float s, cw_color k) {
  if (item <= HUD_POWER5) pic_power(item - HUD_POWER0, c, s, k);
  else if (item == HUD_MODE0) pic_house(c, s, k);
  else if (item == HUD_MODE1) pic_gather(c, s, k);
  else if (item == HUD_MODE2) pic_fight(c, s, k);
  else if (item == HUD_MODE3) pic_flag(c, s, k);
  else if (item == HUD_FLAG) pic_flag(c, s, k);
  else if (item == HUD_LEVEL) pic_level(c, s, k);
  else pic_map(c, s, k);
}
static const char *const ITEM_NAME[HUD_ITEMS] = { "Landbreak", "Mire", "Champion", "Firemount", "Great Tide", "The Call", "Settle", "Gather", "Fight", "Rally", "Rally flag", "Level", "Map" };
static const char *const TOOL_NAME[3] = { "Flag", "Level", "Map" };

static void bar(const hud_state *h) {
  const gs_world *g = h->g;
  panel(24, BAR_Y - 6, 1872, BAR_H + 22, 22);
  /* the mana: a long bar, marked at each power's price */
  float x = 48, w = 350, by = BAR_Y + 46, bh = 26;
  text(h->sans, "MANA", x, BAR_Y + 6, 24, QUIET, CW_ALIGN_LEFT);
  char b[64];
  snprintf(b, sizeof b, "%d", (int)g->mana[0]);
  text(h->serif, b, x + w, BAR_Y, 34, GOLD, CW_ALIGN_RIGHT);
  cw_r2d_round_rect(cw_rect_make(x, by, w, bh), 13, 0, rgba(0, 0, 0, 0.5f));
  float f = g->mana[0] / GS_MANA_MAX;
  if (f > 0.01f) cw_r2d_round_rect(cw_rect_make(x, by, fmaxf(26, w * f), bh), 13, 0, rgba(1.0f, 0.76f, 0.28f, 0.95f));
  for (int i = 0; i < 6; i++) {
    if (!hud_has(g, HUD_POWER0 + i)) continue;
    float mx = x + w * GS_POWER_PRICE[i] / GS_MANA_MAX;
    cw_r2d_rect(cw_rect_make(mx - 1.5f, by - 5, 3, bh + 10), rgba(1, 1, 1, g->mana[0] >= GS_POWER_PRICE[i] ? 0.8f : 0.3f));
  }
  text(h->sans, "your people's faith fills it", x, by + 34, 18, QUIET, CW_ALIGN_LEFT);
  /* the powers, in order of price: each fills as the mana comes up to it, and lights */
  for (int i = HUD_POWER0; i <= HUD_POWER5; i++) {
    if (!hud_has(g, i)) continue;
    cw_rect r = item_rect(i);
    cw_vec2 c = { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
    bool sel = h->bar_focus && h->item == i;
    int pw = i - HUD_POWER0;
    float have = fminf(1, g->mana[0] / GS_POWER_PRICE[pw]);
    bool can = have >= 1, on = h->power == pw;
    cw_r2d_circle(c, 34, 0, on ? rgba(1.0f, 0.76f, 0.28f, 0.30f) : can ? rgba(0.26f, 0.19f, 0.08f, 0.95f) : rgba(0.10f, 0.11f, 0.15f, 0.9f));
    cw_r2d_circle_lines(c, 34, sel ? 4 : 2, 0, sel ? GOLD : rgba(1, 1, 1, 0.18f));
    if (!can) cw_r2d_arc(c, 31, 34, -1.5708f, -1.5708f + 6.2831853f * have, 40, rgba(1.0f, 0.76f, 0.28f, 0.75f));
    pic_power(pw, c, 44, can ? GOLD : rgba(0.55f, 0.57f, 0.63f, 0.75f));
    snprintf(b, sizeof b, "%d", (int)GS_POWER_PRICE[pw]);
    text(h->sans, b, c.x, r.y + r.h + 6, 18, can ? GOLD : QUIET, CW_ALIGN_CENTER);
  }
  /* the modes */
  for (int i = HUD_MODE0; i <= HUD_MODE3; i++) {
    if (!hud_has(g, i)) continue;
    cw_rect r = item_rect(i);
    bool on = (int)g->mode[0] == i - HUD_MODE0;
    bool sel = h->bar_focus && h->item == i;
    cw_r2d_round_rect(r, 14, 0, on ? rgba(1.0f, 0.76f, 0.28f, 0.24f) : rgba(0.10f, 0.11f, 0.15f, 0.85f));
    cw_r2d_round_rect_lines(r, 14, sel ? 4 : on ? 2.5f : 1.5f, 0, sel ? GOLD : on ? rgba(1, 0.8f, 0.4f, 0.8f) : rgba(1, 1, 1, 0.16f));
    cw_color k = on ? GOLD : INK;
    pic(i, cw_v2(r.x + 33, r.y + r.h * 0.5f), 48, k);
    text(h->sans, ITEM_NAME[i], r.x + 62, r.y + 33, 23, k, CW_ALIGN_LEFT);
  }
  /* the tools */
  for (int i = HUD_FLAG; i <= HUD_MAP; i++) {
    if (!hud_has(g, i)) continue;
    cw_rect r = item_rect(i);
    bool sel = h->bar_focus && h->item == i;
    bool on = (i == HUD_FLAG && h->placing) || (i == HUD_LEVEL && h->levelling);
    cw_r2d_round_rect(r, 14, 0, on ? rgba(1.0f, 0.76f, 0.28f, 0.24f) : rgba(0.10f, 0.11f, 0.15f, 0.85f));
    cw_r2d_round_rect_lines(r, 14, sel ? 4 : 1.5f, 0, sel ? GOLD : rgba(1, 1, 1, 0.16f));
    pic(i, cw_v2(r.x + r.w * 0.5f, r.y + 34), 50, i == HUD_FLAG || on ? GOLD : INK);
    text(h->sans, TOOL_NAME[i - HUD_FLAG], r.x + r.w * 0.5f, r.y + 62, 20, INK, CW_ALIGN_CENTER);
  }
  /* what the focus item is */
  if (h->bar_focus) {
    const char *name = ITEM_NAME[h->item];
    const char *what = h->item <= HUD_POWER5 ? GS_POWER_SAYS[h->item - HUD_POWER0]
                       : h->item == HUD_MODE0 ? "everyone finds flat ground to live on"
                       : h->item == HUD_MODE1 ? "walkers join into bigger bands, then settle"
                       : h->item == HUD_MODE2 ? "walkers seek out the rival's people"
                       : h->item == HUD_MODE3 ? "walkers go to the rally flag"
                       : h->item == HUD_FLAG  ? "place it: the next press plants it on the map"
                       : h->item == HUD_LEVEL ? "makes the ground under the cursor level"
                                              : "the whole world at a glance";
    cw_rect r = item_rect(h->item);
    float w1 = cw_font_measure(h->serif, name, &(cw_text_style){ .size = 32 }).width, w2 = cw_font_measure(h->sans, what, &(cw_text_style){ .size = 22 }).width;
    float cx = r.x + r.w * 0.5f, tw = fmaxf(380, fmaxf(w1, w2) + 56); /* (never narrower than what it says) */
    cx = fminf(fmaxf(cx, 24 + tw * 0.5f), 1896 - tw * 0.5f);
    panel(cx - tw * 0.5f, BAR_Y - 110, tw, 92, 16);
    text(h->serif, name, cx, BAR_Y - 102, 32, GOLD, CW_ALIGN_CENTER);
    text(h->sans, what, cx, BAR_Y - 60, 22, INK, CW_ALIGN_CENTER);
  }
}

/* how many homes a people has; in the last battle, how many of them still have anybody in */
static void homes_text(const gs_world *g, int f, char *b, size_t n) {
  int k = g->settles[f];
  if (g->phase == GS_CLASH) {
    k = 0;
    for (int i = 0; i < g->nst; i++) k += g->st[i].alive && g->st[i].faction == f && g->st[i].pop > 0;
    if (!k) { snprintf(b, n, g->settles[f] ? "homes empty" : "no homes"); return; }
  }
  snprintf(b, n, k == 1 ? "%d home" : "%d homes", k);
}
static void counts(const hud_state *h) {
  const gs_world *g = h->g;
  char b[96];
  panel(24, 24, 392, h->rival ? 210 : 176, 18);
  text(h->sans, "YOUR PEOPLE", 46, 36, 24, TEAM[0], CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "%d", g->pop[0]);
  text(h->serif, b, 46, 60, 60, INK, CW_ALIGN_LEFT);
  homes_text(g, 0, b, sizeof b);
  text(h->sans, b, 216, 70, 24, QUIET, CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "%d walking", g->walkers[0]);
  text(h->sans, b, 216, 100, 24, QUIET, CW_ALIGN_LEFT);
  cw_r2d_rect(cw_rect_make(46, 142, 348, 1.5f), rgba(1, 1, 1, 0.14f));
  snprintf(b, sizeof b, "RIVAL  %d", g->pop[1]);
  text(h->sans, b, 46, 152, 24, TEAM[1], CW_ALIGN_LEFT);
  homes_text(g, 1, b, sizeof b);
  text(h->sans, b, 216, 152, 24, QUIET, CW_ALIGN_LEFT);
  if (h->rival) {
    pic_hand(cw_v2(60, 202), 26, TEAM[1]);
    text(h->sans, g->phase == GS_OVER ? "" : h->rival->intent == GS_INTENT_POWER && h->rival->pw >= 0 ? GS_POWER_NAME[h->rival->pw] : GS_INTENT_SAYS[h->rival->intent], 84, 186, 24, INK, CW_ALIGN_LEFT);
  }
}

/* the two peoples' shares of the world's people; once a god has called the last battle, how long until the hill rises
 * (there is no clock before that) */
static void balance(const hud_state *h) {
  const gs_world *g = h->g;
  float w = 460, x = 960 - w * 0.5f, y = 34, total = (float)(g->pop[0] + g->pop[1]);
  static float mine = 0.5f;
  float share = total > 0 ? (float)g->pop[0] / total : 0.5f;
  mine += (share - mine) * fminf(1, h->dt * 2);
  panel(x - 16, y - 12, w + 32, g->phase == GS_PLAYING ? 78 : 86, 16);
  cw_r2d_round_rect(cw_rect_make(x, y, w, 20), 10, 0, TEAM[1]);
  cw_r2d_round_rect(cw_rect_make(x, y, fmaxf(20, w * mine), 20), 10, 0, TEAM[0]);
  cw_r2d_rect(cw_rect_make(959, y - 3, 2, 26), rgba(1, 1, 1, 0.8f));
  char b[64];
  int s = gs_seconds_left(g);
  if (g->phase == GS_PLAYING) {
    int pc = total > 0 ? (int)lroundf(100.0f * share) : 50;
    snprintf(b, sizeof b, "%d in a hundred of the people are yours", pc);
    text(h->sans, b, 960, y + 28, 24, QUIET, CW_ALIGN_CENTER);
  } else if (g->phase == GS_OMEN) {
    snprintf(b, sizeof b, "The hill rises in %d:%02d", s / 60, s % 60); /* (called: a minute's warning, no clock) */
    text(h->sans, b, 960, y + 26, 34, GOLD, CW_ALIGN_CENTER);
  } else if (g->phase == GS_CLASH) {
    int m = gs_muster_left(g);
    if (m) snprintf(b, sizeof b, "They meet in %d:%02d", m / 60, m % 60);
    int jam = g->host[1].press < 0.85f ? 1 : g->host[0].press < 0.85f ? 0 : -1; /* (which people is too many for the ground it stands on) */
    text(h->sans, m ? b : g->high > 0.35f ? "You have the higher ground" : g->high < -0.35f ? "They have the higher ground" : jam == 1 ? "Too narrow for all their people" : jam == 0 ? "Too narrow for all your people" : "The last battle", 960, y + 26, 34, m ? GOLD : g->high > 0.35f || (jam == 1 && g->high > -0.35f) ? TEAM[0] : g->high < -0.35f || jam == 0 ? TEAM[1] : GOLD, CW_ALIGN_CENTER);
  } else text(h->sans, g->phase == GS_RISING ? "The hill is rising" : "It is over", 960, y + 26, 34, GOLD, CW_ALIGN_CENTER);
}

static float HINT_LEFT = 1920; /* the hint's left edge on the line over the bar, 1920 when there is none there */
static void hint(const hud_state *h) {
  HINT_LEFT = 1920;
  if (h->overview) return;
  if (h->hint) {
    cw_vec2 sz = cw_prompt_text_size(h->sans, h->hint, -1, 34);
    float w = sz.x + 64, x = 960 - w * 0.5f, y = BAR_Y - (h->bar_focus ? 214 : 88);
    HINT_LEFT = x;
    cw_r2d_round_rect(cw_rect_make(x, y, w, 64), 20, 0, rgba(0.05f, 0.06f, 0.09f, 0.80f));
    cw_prompt_text(h->sans, h->hint, -1, cw_v2(960, y + 14), 34, INK, CW_ALIGN_CENTER);
  }
  if (h->warn && h->warn_a > 0.01f) {
    float a = fminf(1, h->warn_a);
    cw_vec2 sz = cw_prompt_text_size(h->sans, h->warn, -1, 32);
    float w = sz.x + 56, x = 960 - w * 0.5f;
    cw_r2d_round_rect(cw_rect_make(x, 134, w, 60), 18, 0, rgba(0.30f, 0.10f, 0.05f, 0.75f * a));
    cw_prompt_text(h->sans, h->warn, -1, cw_v2(960, 147), 32, rgba(1, 0.85f, 0.7f, a), CW_ALIGN_CENTER);
  }
}

static void tooltip(const hud_state *h) {
  /* what is under the cursor, in the corner over the bar: never over the people it speaks of */
  if (!h->tip1 || h->overview || h->bar_focus) return;
  float w1 = cw_font_measure(h->serif, h->tip1, &(cw_text_style){ .size = 30 }).width;
  float w2 = h->tip2 ? cw_font_measure(h->sans, h->tip2, &(cw_text_style){ .size = 24 }).width : 0;
  float w = fmaxf(w1, w2) + 44, hh = h->tip2 ? 92 : 58, x = 24, y = BAR_Y - 18 - hh;
  if (HINT_LEFT < x + w + 14) y -= 82; /* (a long hint comes this far: over it) */
  panel(x, y, w, hh, 16);
  text(h->serif, h->tip1, x + 22, y + 10, 30, INK, CW_ALIGN_LEFT);
  if (h->tip2) text(h->sans, h->tip2, x + 22, y + 52, 24, QUIET, CW_ALIGN_LEFT);
}

/* what the walkers near the cursor are doing, a small mark over each head */
static void intents(const hud_state *h) {
  if (h->overview || h->round) return;
  const gs_world *g = h->g;
  /* homes that are full, their people with nowhere to go: a mark over the roof */
  int marks = 0;
  for (int i = 0; i < g->nst && marks < 16; i++) {
    const gs_settle *s = &g->st[i];
    float sx, sy;
    if (!s->alive || s->faction || !gs_wants_room(g, i) || !gv_project((float)s->tx + 0.5f, gv_ground((float)s->tx + 0.5f, (float)s->tz + 0.5f) + 1.7f + 0.35f * (float)s->tier, (float)s->tz + 0.5f, &sx, &sy)) continue;
    if (sx < 0 || sx > 1920 || sy < 60 || sy > 930) continue;
    marks++;
    cw_r2d_circle(cw_v2(sx, sy), 20, 0, rgba(0.05f, 0.06f, 0.09f, 0.8f));
    pic_level(cw_v2(sx, sy), 28, rgba(1.0f, 0.66f, 0.2f, 1));
  }
  /* the walkers right by the cursor: a small mark, well clear of the head (the rest show what they are at by what they
   * carry and the dots before them) */
  for (int i = 0; i < h->ui->nfocus; i++) {
    const gs_walker *w = &g->wk[h->ui->focus_walkers[i]];
    float sx, sy, dx = w->x - h->ui->cur_x, dz = w->z - h->ui->cur_z;
    if (!w->alive || dx * dx + dz * dz > 2.4f * 2.4f) continue;
    if (!gv_project(w->x, gv_ground(w->x, w->z) + 1.25f, w->z, &sx, &sy)) continue;
    cw_color k = w->state == GS_W_SETTLE ? rgba(0.5f, 1.0f, 0.55f, 0.95f)
                 : w->state == GS_W_FLAG || w->state == GS_W_LEAD ? GOLD
                 : w->state == GS_W_GATHER ? rgba(0.45f, 0.9f, 1.0f, 0.95f)
                 : w->state >= GS_W_HUNT ? rgba(1.0f, 0.4f, 0.3f, 0.95f) : rgba(0.85f, 0.85f, 0.9f, 0.9f);
    cw_vec2 c = { sx, sy - 34 };
    if (w->state == GS_W_SETTLE) pic_house(c, 22, k);
    else if (w->state == GS_W_FLAG || w->state == GS_W_LEAD) pic_flag(c, 24, k);
    else if (w->state == GS_W_GATHER) pic_gather(c, 24, k);
    else if (w->state >= GS_W_HUNT) pic_fight(c, 24, k);
  }
}

/* ── the overview ────────────────────────────────────────────────────── */
#define MAP_X 460.0f
#define MAP_Y 80.0f
#define MAP_S 860.0f
bool hud_map_at(float x, float y, float *tx, float *tz) {
  if (x < MAP_X || y < MAP_Y || x > MAP_X + MAP_S || y > MAP_Y + MAP_S) return false;
  *tx = (x - MAP_X) / MAP_S * GS_W, *tz = (y - MAP_Y) / MAP_S * GS_W;
  return true;
}
static cw_vec2 map_pt(float tx, float tz) { return cw_v2(MAP_X + tx / GS_W * MAP_S, MAP_Y + tz / GS_W * MAP_S); }
/* a panel the world shows through, its edge soft: a few rounded shadows, each a little wider and fainter */
static void soft_panel(float x, float y, float w, float hh, float r, float a) {
  for (int i = 5; i >= 1; i--) {
    float e = (float)i * 5;
    cw_r2d_round_rect(cw_rect_make(x - e, y - e, w + 2 * e, hh + 2 * e), r + e, 0, rgba(0.03f, 0.04f, 0.07f, 0.07f));
  }
  cw_r2d_round_rect(cw_rect_make(x, y, w, hh), r, 0, rgba(0.04f, 0.05f, 0.08f, a));
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, hh), r, 2, 0, rgba(1, 0.92f, 0.75f, 0.30f));
}
/* the overview: the whole world at a glance, the land showing through it; homes and people by whose, the hill, where
 * the view is (a frame) and the map's own cursor (raise goes there) */
static void overview(const hud_state *h) {
  const gs_world *g = h->g;
  soft_panel(MAP_X - 16, MAP_Y - 16, MAP_S + 32, MAP_S + 32, 20, 0.22f);
  cw_r2d_sprite(&(cw_sprite){ .texture = h->map, .pos = cw_v2(MAP_X, MAP_Y), .size = cw_v2(MAP_S, MAP_S), .color = rgba(1, 1, 1, 0.68f) });
  for (int i = 0; i < g->nst; i++) {
    const gs_settle *s = &g->st[i];
    if (!s->alive) continue;
    cw_vec2 c = map_pt((float)s->tx + 0.5f, (float)s->tz + 0.5f);
    cw_color k = TEAM[s->faction];
    cw_r2d_circle(c, 3.0f + (float)s->tier * 1.1f, 0, rgba(0, 0, 0, 0.6f));
    cw_r2d_circle(c, 2.0f + (float)s->tier * 1.1f, 0, k);
  }
  for (int i = 0; i < g->nwk; i++) {
    const gs_walker *w = &g->wk[i];
    if (!w->alive) continue;
    cw_vec2 c = map_pt(w->x, w->z);
    cw_r2d_rect(cw_rect_make(c.x - 1.5f, c.y - 1.5f, 3, 3), rgba(TEAM[w->faction].r, TEAM[w->faction].g, TEAM[w->faction].b, 0.9f));
  }
  for (int f = 0; f < GS_FACTIONS; f++)
    if (g->flag_set[f]) pic_flag(map_pt((float)g->flag_x[f] + 0.5f, (float)g->flag_z[f] + 0.5f), 34, f ? TEAM[1] : GOLD);
  if (g->phase >= GS_OMEN) cw_r2d_circle_lines(map_pt(GS_MID, GS_MID), 34 + 6 * sinf((float)g->tick * 0.05f), 4, 0, GOLD);
  else if (g->phase == GS_PLAYING) cw_r2d_circle_lines(map_pt(GS_MID, GS_MID), 30, 2, 0, rgba(1, 0.85f, 0.5f, 0.45f)); /* (where the hill would rise, were it called) */
  if (h->rival && h->ui->hand) {
    cw_vec2 p = map_pt(h->rival->x, h->rival->z);
    cw_r2d_circle(p, 18, 0, rgba(0.05f, 0.03f, 0.03f, 0.85f));
    pic_hand(p, 28, TEAM[1]);
  }
  /* where the view looks, a diamond turned with it, and the map's own cursor */
  cw_vec2 v = map_pt(h->ui->cam_x, h->ui->cam_z);
  float yw = 0.7853982f + (float)h->ui->quarter * 1.5707963f, rx = 15.0f * h->ui->zoom / GS_W * MAP_S, rz = 10.0f * h->ui->zoom / GS_W * MAP_S;
  cw_vec2 q[4];
  for (int i = 0; i < 4; i++) {
    float ax = (i == 0 || i == 3 ? -1 : 1) * rx, az = (i < 2 ? -1 : 1) * rz;
    q[i] = cw_v2(v.x + cosf(yw) * ax + sinf(yw) * az, v.y - sinf(yw) * ax + cosf(yw) * az);
  }
  cw_r2d_polyline(q, 4, 5.5f, true, rgba(0, 0, 0, 0.45f));
  cw_r2d_polyline(q, 4, 2.5f, true, rgba(1, 1, 1, 0.9f));
  cw_vec2 m = map_pt(h->map_x, h->map_z);
  cw_r2d_circle_lines(m, 12, 3, 0, GOLD);
  cw_r2d_line(cw_v2(m.x - 20, m.y), cw_v2(m.x - 8, m.y), 2, GOLD), cw_r2d_line(cw_v2(m.x + 8, m.y), cw_v2(m.x + 20, m.y), 2, GOLD);
  cw_r2d_line(cw_v2(m.x, m.y - 20), cw_v2(m.x, m.y - 8), 2, GOLD), cw_r2d_line(cw_v2(m.x, m.y + 8), cw_v2(m.x, m.y + 20), 2, GOLD);
  /* what it shows, and the buttons, in a panel of their own to the left */
  soft_panel(40, 80, 380, h->rival ? 470 : 430, 18, 0.62f);
  text(h->serif, "The world", 64, 96, 48, INK, CW_ALIGN_LEFT);
  static const char *const LINES[] = { "{raise} go there", "{lower} or {bar} back" };
  for (int i = 0; i < 2; i++) cw_prompt_text(h->sans, LINES[i], -1, cw_v2(64, 170 + (float)i * 46), 28, INK, CW_ALIGN_LEFT);
  for (int f = 0; f < GS_FACTIONS; f++) {
    float y = 284 + (float)f * 40;
    cw_r2d_circle(cw_v2(78, y + 14), 10, 0, rgba(0, 0, 0, 0.6f)), cw_r2d_circle(cw_v2(78, y + 14), 8, 0, TEAM[f]);
    cw_r2d_rect(cw_rect_make(98, y + 12, 4, 4), TEAM[f]), cw_r2d_rect(cw_rect_make(106, y + 16, 4, 4), TEAM[f]);
    text(h->sans, f ? "the rival's homes, people" : "your homes, people", 120, y, 24, INK, CW_ALIGN_LEFT);
  }
  cw_r2d_circle_lines(cw_v2(78, 378), 11, 2, 0, g->phase >= GS_OMEN ? GOLD : rgba(1, 0.85f, 0.5f, 0.7f));
  text(h->sans, g->phase >= GS_OMEN ? "the hill: the last battle" : "where the hill would rise", 120, 364, 24, INK, CW_ALIGN_LEFT);
  cw_r2d_polyline((cw_vec2[4]){ { 66, 410 }, { 90, 404 }, { 92, 424 }, { 68, 430 } }, 4, 2.5f, true, rgba(1, 1, 1, 0.9f));
  text(h->sans, "what you see now", 120, 404, 24, INK, CW_ALIGN_LEFT);
  if (h->rival) pic_hand(cw_v2(78, 458), 24, TEAM[1]), text(h->sans, "the rival's hand", 120, 444, 24, INK, CW_ALIGN_LEFT);
}

void hud_map_pixels(const gs_world *g, uint8_t *px) {
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) {
      uint8_t *p = px + (z * GS_W + x) * 4;
      float gr = g->gr[z][x], w = g->w[z][x];
      float r, gg, b;
      if (w > 0.1f) {
        float k = fminf(1, w / 2.5f);
        r = 0.28f - 0.2f * k, gg = 0.58f - 0.32f * k, b = 0.74f - 0.2f * k;
      } else if (gr < 1.2f) r = 0.78f, gg = 0.70f, b = 0.48f;
      else {
        float k = fminf(1, (gr - 1) / 9.0f);
        r = 0.26f + 0.5f * k, gg = 0.48f + 0.2f * k, b = 0.16f + 0.5f * k;
        if (gr > 9.5f) r = gg = b = 0.94f;
        /* light from the north-west, so the hills stand out */
        float dx = x > 0 && z > 0 ? gr - g->gr[z - 1][x - 1] : 0;
        float lit = 1 + 0.14f * fmaxf(-1, fminf(1, dx));
        r *= lit, gg *= lit, b *= lit;
      }
      int c = g->claim[z][x];
      if (c) {
        bool mine = g->st[c - 1].faction == 0;
        r = r * 0.6f + (mine ? 0.35f : 0.42f), gg = gg * 0.6f + (mine ? 0.28f : 0.14f), b = b * 0.6f + (mine ? 0.10f : 0.10f);
      }
      p[0] = (uint8_t)(255 * fminf(1, r)), p[1] = (uint8_t)(255 * fminf(1, gg)), p[2] = (uint8_t)(255 * fminf(1, b)), p[3] = 255;
    }
}

/* ── the controls, in a row ──────────────────────────────────────────── */
/* each face button's glyph (the one to press solid) with what it does now; whichever is down turns gold */
static void pad_row(const hud_state *h) {
  const char *says[4] = { h->power >= 0 && !h->bar_focus ? "cast" : h->placing ? "plant" : h->levelling ? "level" : h->bar_focus ? "use" : "raise", (h->power >= 0 && !h->bar_focus) || h->placing ? "cancel" : h->levelling ? "done" : h->bar_focus ? "back" : "lower",
                          h->bar_focus ? "map" : "bar", "next" };
  const float G = 46, T = 28, H = 112;
  float w = 28;
  for (int i = 0; i < 4; i++) w += cw_prompt_action_size(h->acts[i], 0, G).x + 10 + cw_font_measure(h->sans, says[i], &(cw_text_style){ .size = T }).width + 26;
  float x = 1896 - w, y = 24;
  panel(x, y, w, H, 18);
  x += 20;
  cw_prompt_text(h->sans, "{zoom_out} out  {zoom_in} in   {map} map   {pause} pause", 0, cw_v2(x + 4, y + 68), T, INK, CW_ALIGN_LEFT);
  for (int i = 0; i < 4; i++) {
    bool down = cw_action_pressed(0, h->acts[i]);
    cw_vec2 sz = cw_prompt_action(h->acts[i], 0, cw_v2(x, y + 9), G, down ? GOLD : rgba(1, 1, 1, 1));
    x += sz.x + 10;
    x += text(h->sans, says[i], x, y + 14, T, down ? GOLD : INK, CW_ALIGN_LEFT) + 26;
  }
}

/* ── over the world: the rival's hand named, the way to it, the guard on a home ── */
static void marks(const hud_state *h) {
  const gs_world *g = h->g;
  float sx, sy;
  if (h->rival && h->ui->hand && gv_project(h->rival->x, gv_ground(h->rival->x, h->rival->z) + 2.9f, h->rival->z, &sx, &sy) && sx > 60 && sx < 1860 && sy > 60 && sy < 920) {
    char said[64];
    const char *s = GS_INTENT_SAYS[h->rival->intent];
    if (h->rival->intent == GS_INTENT_POWER && h->rival->pw >= 0) snprintf(said, sizeof said, "gathering: %s", GS_POWER_NAME[h->rival->pw]), s = said;
    float w = cw_font_measure(h->sans, s, &(cw_text_style){ .size = 24 }).width + 62;
    cw_r2d_round_rect(cw_rect_make(sx - w * 0.5f, sy - 40, w, 40), 14, 0, rgba(0.22f, 0.05f, 0.04f, 0.82f));
    pic_hand(cw_v2(sx - w * 0.5f + 24, sy - 20), 26, TEAM[1]);
    text(h->sans, s, sx - w * 0.5f + 44, sy - 35, 24, INK, CW_ALIGN_LEFT);
  }
  if (h->point) {
    /* toward the rival's nearest home, from the middle of the view */
    int best = -1;
    float bd = 1e18f;
    for (int i = 0; i < g->nst; i++) {
      const gs_settle *s = &g->st[i];
      if (!s->alive || s->faction != 1) continue;
      float dx = (float)s->tx - h->ui->cam_x, dz = (float)s->tz - h->ui->cam_z, dd = dx * dx + dz * dz;
      if (dd < bd) bd = dd, best = i;
    }
    float ox, oy, px, py;
    if (best >= 0 && bd > 12 * 12 && gv_project(h->ui->cam_x, 1, h->ui->cam_z, &ox, &oy)) {
      float l = sqrtf(bd), ux = ((float)g->st[best].tx - h->ui->cam_x) / l * 4, uz = ((float)g->st[best].tz - h->ui->cam_z) / l * 4;
      if (gv_project(h->ui->cam_x + ux, 1, h->ui->cam_z + uz, &px, &py)) {
        float dx = px - ox, dy = py - oy, dl = sqrtf(dx * dx + dy * dy);
        dx /= dl, dy /= dl;
        float t = fminf(fabsf(dx) > 0.001f ? 780 / fabsf(dx) : 1e9f, fabsf(dy) > 0.001f ? 300 / fabsf(dy) : 1e9f) + 8 * sinf((float)g->tick * 0.08f);
        cw_vec2 c = { 960 + dx * t, 520 + dy * t };
        cw_vec2 a[3] = { { c.x + dx * 46, c.y + dy * 46 }, { c.x - dx * 18 - dy * 34, c.y - dy * 18 + dx * 34 }, { c.x - dx * 18 + dy * 34, c.y - dy * 18 - dx * 34 } };
        cw_r2d_circle(c, 62, 0, rgba(0.05f, 0.03f, 0.03f, 0.55f));
        cw_r2d_polygon(a, 3, TEAM[1]);
      }
    }
  }
  const gs_settle *doom = h->guard > 0.01f && h->ui->doomed >= 0 && h->ui->doomed < g->nst ? &g->st[h->ui->doomed] : NULL;
  if (doom && gv_project((float)doom->tx + 0.5f, gv_ground((float)doom->tx + 0.5f, (float)doom->tz + 0.5f) + 0.5f, (float)doom->tz + 0.5f, &sx, &sy)) {
    cw_r2d_arc(cw_v2(sx, sy), 62, 76, -1.5708f, -1.5708f + 6.2831853f * h->guard, 48, rgba(1.0f, 0.25f, 0.15f, 1));
  }
}
static void banner(const hud_state *h) {
  if (h->banner_a <= 0 || !h->banner || h->round) return;
  float a = fminf(1, fminf(h->banner_a, (7.0f - h->banner_a) * 1.5f));
  if (a <= 0) return;
  cw_r2d_rect(cw_rect_make(0, 300, 1920, 190), rgba(0.03f, 0.03f, 0.05f, 0.62f * a));
  text(h->serif, h->banner, 960, 318, 88, rgba(GOLD.r, GOLD.g, GOLD.b, a), CW_ALIGN_CENTER);
  text(h->sans, h->banner2, 960, 428, 36, rgba(INK.r, INK.g, INK.b, a), CW_ALIGN_CENTER);
}

/* ── the panel a match begins and ends with ──────────────────────────── */
static cw_rect round_rect(int i) {
  if (i < GS_LEVELS) return cw_rect_make(436 + (float)i * 356, 592, 336, 150);
  return cw_rect_make(760, 778, 400, 80);
}
int hud_round_at(float x, float y) {
  for (int i = 0; i <= GS_LEVELS; i++) {
    cw_rect r = round_rect(i);
    if (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) return i;
  }
  return -1;
}
static void round_panel(const hud_state *h) {
  const gs_world *g = h->g;
  char b[128];
  cw_r2d_rect(cw_rect_make(0, 0, 1920, 1080), rgba(0.02f, 0.02f, 0.04f, 0.45f));
  panel(400, 190, 1120, 700, 28);
  bool won = g->winner == 0;
  if (h->over) {
    text(h->serif, won ? "The world is yours" : "Your people are gone", 960, 222, 92, won ? GOLD : TEAM[1], CW_ALIGN_CENTER);
    text(h->sans, won ? "Not one of the rival's people is left." : "The rival's people have the world to themselves.", 960, 336, 38, INK, CW_ALIGN_CENTER);
    int s = (int)(g->tick / GS_TPS);
    snprintf(b, sizeof b, "%d:%02d played     %d people at your most, the rival %d", s / 60, s % 60, (int)g->peak[0], (int)g->peak[1]);
    text(h->sans, b, 960, 400, 30, QUIET, CW_ALIGN_CENTER);
    snprintf(b, sizeof b, "you took %d of its homes, it took %d of yours", g->taken_by[0], g->taken_by[1]);
    text(h->sans, b, 960, 440, 30, QUIET, CW_ALIGN_CENTER);
    text(h->serif, "Another round, against", 960, 516, 46, INK, CW_ALIGN_CENTER);
  } else {
    text(h->serif, "Two peoples, one world", 960, 222, 80, GOLD, CW_ALIGN_CENTER);
    text(h->sans, "Make level ground, and your people will settle it and grow.", 960, 330, 34, INK, CW_ALIGN_CENTER);
    text(h->sans, "Another god across the sea is doing the same. Leave it no people.", 960, 376, 34, INK, CW_ALIGN_CENTER);
    text(h->sans, "Grow the stronger, then cast The Call: a hill rises, and one last battle ends it.", 960, 424, 26, QUIET, CW_ALIGN_CENTER);
    text(h->serif, "Your rival", 960, 516, 46, INK, CW_ALIGN_CENTER);
  }
  for (int i = 0; i < GS_LEVELS; i++) {
    cw_rect r = round_rect(i);
    bool on = h->level == i;
    cw_r2d_round_rect(r, 18, 0, on ? rgba(1.0f, 0.76f, 0.28f, 0.22f) : rgba(0.10f, 0.11f, 0.15f, 0.85f));
    cw_r2d_round_rect_lines(r, 18, on ? 5 : 1.5f, 0, on ? GOLD : rgba(1, 1, 1, 0.2f));
    for (int k = 0; k <= i; k++) pic_hand(cw_v2(r.x + r.w * 0.5f + ((float)k - (float)i * 0.5f) * 40, r.y + 36), 38, on ? TEAM[1] : QUIET);
    text(h->serif, GS_LEVEL_NAME[i], r.x + r.w * 0.5f, r.y + 62, 42, on ? GOLD : INK, CW_ALIGN_CENTER);
    text(h->sans, GS_LEVEL_SAYS[i], r.x + r.w * 0.5f, r.y + 112, 24, QUIET, CW_ALIGN_CENTER);
  }
  cw_prompt_text(h->sans, h->over ? "{move_left|move_right} choose     {raise} play again" : "{move_left|move_right} choose     {raise} begin", -1, cw_v2(960, 796), 44, INK, CW_ALIGN_CENTER);
}

void hud_draw(const hud_state *h) {
  if (h->round) { if (!h->campaign) round_panel(h); return; }
  intents(h);
  if (h->overview) { overview(h); return; }
  marks(h);
  counts(h);
  if (GS_MATCH) balance(h);
  bar(h);
  hint(h);
  tooltip(h);
  banner(h);
  /* the controls, at the top right, unless the player turned them off (Settings, Show controls); the hints stay */
  if (cw_shell_prompts_shown()) pad_row(h);
}
