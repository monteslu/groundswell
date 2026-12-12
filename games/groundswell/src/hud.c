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
                                              : "the small map: pick a place and go there";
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
  if (!h->tip1 || h->mini_focus || h->bar_focus) return;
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
  if (h->round) return;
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

/* ── the small map ───────────────────────────────────────────────────── */
/* The whole world in the corner under the controls, turned the way the view looks (so the stick's right is its right)
 * and a little flattened as the view flattens the ground: a lozenge. One texture holds the land, the sea, whose ground
 * is whose, the homes and the people; a few rows of it are made again each frame, and it goes to the GPU when a pass
 * over it is done (about twice a second). Over it, drawn each frame: what the view sees (a frame), the rally flag, the
 * hill once it is called, and with the focus on it the cursor that raise goes to. */
#define MM_TW 384
#define MM_TH 300
#define MM_SQ ((float)MM_TH / (float)MM_TW) /* how flat it lies */
#define MM_HALF 181.02f                     /* tiles from the middle of the world to a corner */
#define MM_HW 165.0f                        /* half its width on the canvas, at rest */
#define MM_GROW 0.45f                       /* how much bigger with the focus on it */
#define MM_RIGHT 1884.0f
#define MM_ROWS 12                          /* rows made again a frame */
static struct {
  uint8_t land[MM_TW * MM_TH * 4], px[MM_TW * MM_TH * 4];
  cw_texture tex;
  int row, quarter;
  uint32_t tick;
  bool made;
  /* where it was last drawn (a tap is read against it) */
  float cx, cy, hw, grow;
  bool shown;
} MM;
static void mm_dirs(int quarter, float *rx, float *rz, float *fx, float *fz) {
  float yaw = 0.78539816f + (float)quarter * 1.57079633f;
  *fx = -sinf(yaw), *fz = -cosf(yaw);
  *rx = -*fz, *rz = *fx;
}
/* a tile's colour on it: the sea by its depth (and thin, so the world shows through), the shore, the land by its
 * height and lit from one side, tinted with its people's colour where it is somebody's */
static void mm_tile(const gs_world *g, int x, int z, uint8_t *p) {
  float gr = g->gr[z][x], w = g->w[z][x], r, gg, b, a;
  if (w > 0.1f) {
    float k = fminf(1, w / 2.5f);
    r = 0.20f - 0.12f * k, gg = 0.44f - 0.22f * k, b = 0.62f - 0.18f * k, a = 0.54f;
  } else {
    a = 0.92f;
    if (gr < 1.2f) r = 0.80f, gg = 0.73f, b = 0.52f;
    else {
      float k = fminf(1, (gr - 1) / 9.0f);
      r = 0.30f + 0.46f * k, gg = 0.52f + 0.16f * k, b = 0.20f + 0.46f * k;
      if (gr > 9.5f) r = gg = b = 0.94f;
    }
    float d = x > 0 && z > 0 ? gr - g->gr[z - 1][x - 1] : 0, lit = 1 + 0.16f * fmaxf(-1, fminf(1, d));
    r *= lit, gg *= lit, b *= lit;
    int c = g->claim[z][x];
    if (c) {
      const cw_color *t = &TEAM[g->st[c - 1].faction];
      r = r * 0.62f + t->r * 0.38f, gg = gg * 0.62f + t->g * 0.38f, b = b * 0.62f + t->b * 0.38f;
    }
  }
  /* its rim fades out: a soft edge */
  int e = x < z ? x : z, e2 = GS_W - 1 - (x > z ? x : z);
  if (e2 < e) e = e2;
  if (e < 4) a *= ((float)e + 0.5f) / 4.5f;
  p[0] = (uint8_t)(255 * fminf(1, r)), p[1] = (uint8_t)(255 * fminf(1, gg)), p[2] = (uint8_t)(255 * fminf(1, b)), p[3] = (uint8_t)(255 * a);
}
static void mm_rows(const gs_world *g, int from, int n) {
  float rx, rz, fx, fz;
  mm_dirs(MM.quarter, &rx, &rz, &fx, &fz);
  for (int j = from; j < from + n && j < MM_TH; j++) {
    float v = ((float)j + 0.5f - MM_TH * 0.5f) / (MM_TH * 0.5f) * MM_HALF;
    for (int i = 0; i < MM_TW; i++) {
      float u = ((float)i + 0.5f - MM_TW * 0.5f) / (MM_TW * 0.5f) * MM_HALF;
      int x = (int)floorf(GS_MID + rx * u - fx * v), z = (int)floorf(GS_MID + rz * u - fz * v);
      uint8_t *p = MM.land + (j * MM_TW + i) * 4;
      if (x < 0 || z < 0 || x >= GS_W || z >= GS_W) p[0] = p[1] = p[2] = p[3] = 0;
      else mm_tile(g, x, z, p);
    }
  }
}
/* a tile on the texture */
static void mm_texel(float tx, float tz, float *i, float *j) {
  float rx, rz, fx, fz;
  mm_dirs(MM.quarter, &rx, &rz, &fx, &fz);
  float dx = tx - GS_MID, dz = tz - GS_MID;
  *i = MM_TW * 0.5f + (dx * rx + dz * rz) / MM_HALF * MM_TW * 0.5f, *j = MM_TH * 0.5f - (dx * fx + dz * fz) / MM_HALF * MM_TH * 0.5f;
}
/* a round mark: its colour, and a dark rim round it (rim texels wide) */
static void mm_dot(float ci, float cj, float r, float rim, cw_color k) {
  float ro = r + rim;
  for (int j = (int)floorf(cj - ro); j <= (int)ceilf(cj + ro); j++)
    for (int i = (int)floorf(ci - ro); i <= (int)ceilf(ci + ro); i++) {
      if (i < 0 || j < 0 || i >= MM_TW || j >= MM_TH) continue;
      float dx = (float)i + 0.5f - ci, dy = (float)j + 0.5f - cj, d = sqrtf(dx * dx + dy * dy);
      if (d > ro) continue;
      uint8_t *p = MM.px + (j * MM_TW + i) * 4;
      if (d <= r) p[0] = (uint8_t)(255 * k.r), p[1] = (uint8_t)(255 * k.g), p[2] = (uint8_t)(255 * k.b), p[3] = 255;
      else p[0] = (uint8_t)(p[0] * 0.3f), p[1] = (uint8_t)(p[1] * 0.3f), p[2] = (uint8_t)(p[2] * 0.3f), p[3] = p[3] > 215 ? p[3] : 215;
    }
}
/* the land's pass is done: the homes and the people over it (the people first: a home is the bigger mark), and to the GPU */
static void mm_finish(const gs_world *g) {
  memcpy(MM.px, MM.land, sizeof MM.px);
  float i, j;
  for (int n = 0; n < g->nwk; n++) {
    const gs_walker *w = &g->wk[n];
    if (!w->alive) continue;
    mm_texel(w->x, w->z, &i, &j);
    mm_dot(i, j, 1.3f, 0, w->faction ? rgba(1.0f, 0.66f, 0.58f, 1) : rgba(0.72f, 0.86f, 1.0f, 1));
  }
  for (int n = 0; n < g->nst; n++) {
    const gs_settle *s = &g->st[n];
    if (!s->alive) continue;
    mm_texel((float)s->tx + 0.5f, (float)s->tz + 0.5f, &i, &j);
    mm_dot(i, j, 1.8f + 0.45f * (float)s->tier, 0.9f, TEAM[s->faction]);
  }
  if (!MM.tex.id) MM.tex = cw_texture_from_pixels(MM_TW, MM_TH, MM.px, &(cw_texture_desc){ .standalone = true });
  else cw_texture_update(MM.tex, MM.px);
}
void hud_mini_update(const gs_world *g, int quarter) {
  if (!MM.made || quarter != MM.quarter || g->tick < MM.tick) { /* (the first of a world: all of it at once) */
    MM.quarter = quarter, MM.made = true, MM.row = 0;
    mm_rows(g, 0, MM_TH);
    mm_finish(g);
  } else {
    mm_rows(g, MM.row, MM_ROWS);
    MM.row += MM_ROWS;
    if (MM.row >= MM_TH) MM.row = 0, mm_finish(g);
  }
  MM.tick = g->tick;
}
static cw_vec2 mm_pt(float tx, float tz) {
  float rx, rz, fx, fz, s = MM.hw / MM_HALF;
  mm_dirs(MM.quarter, &rx, &rz, &fx, &fz);
  float dx = tx - GS_MID, dz = tz - GS_MID;
  return cw_v2(MM.cx + (dx * rx + dz * rz) * s, MM.cy - (dx * fx + dz * fz) * s * MM_SQ);
}
bool hud_mini_at(float x, float y, float *tx, float *tz) {
  if (!MM.shown) return false;
  float rx, rz, fx, fz, s = MM.hw / MM_HALF;
  mm_dirs(MM.quarter, &rx, &rz, &fx, &fz);
  float u = (x - MM.cx) / s, v = (y - MM.cy) / (s * MM_SQ);
  float px = GS_MID + rx * u - fx * v, pz = GS_MID + rz * u - fz * v;
  if (px < 0 || pz < 0 || px > GS_W || pz > GS_W) return false;
  *tx = fminf(fmaxf(px, 1), GS_W - 1), *tz = fminf(fmaxf(pz, 1), GS_W - 1);
  return true;
}
/* the lozenge, e canvas pixels wider all round */
static void mm_lozenge(float e, cw_vec2 q[4]) {
  float hw = MM.hw + e, hh = MM.hw * MM_SQ + e * MM_SQ;
  q[0] = cw_v2(MM.cx, MM.cy - hh), q[1] = cw_v2(MM.cx + hw, MM.cy), q[2] = cw_v2(MM.cx, MM.cy + hh), q[3] = cw_v2(MM.cx - hw, MM.cy);
}
static void minimap(const hud_state *h) {
  const gs_world *g = h->g;
  /* it grows with the focus on it, and goes while a banner has the middle of the screen */
  MM.grow += ((h->mini_focus ? 1.0f : 0.0f) - MM.grow) * fminf(1, h->dt * 10);
  float ba = h->banner && h->banner_a > 0 ? fminf(1, fminf(h->banner_a, (7.0f - h->banner_a) * 1.5f)) : 0;
  float a = 1 - fmaxf(0, fminf(1, ba * 1.5f));
  MM.shown = a > 0.5f && MM.tex.id;
  if (a <= 0.01f || !MM.tex.id) return;
  MM.hw = MM_HW * (1 + MM_GROW * MM.grow);
  MM.cx = MM_RIGHT - MM.hw, MM.cy = (cw_shell_prompts_shown() ? 150.0f : 30.0f) + MM.hw * MM_SQ;
  cw_vec2 q[4];
  for (int i = 4; i >= 1; i--) mm_lozenge((float)i * 5, q), cw_r2d_polygon(q, 4, rgba(0.03f, 0.04f, 0.07f, 0.07f * a));
  mm_lozenge(3, q);
  cw_r2d_polygon(q, 4, rgba(0.04f, 0.05f, 0.08f, (0.30f + 0.20f * MM.grow) * a));
  cw_r2d_sprite(&(cw_sprite){ .texture = MM.tex, .pos = cw_v2(MM.cx - MM.hw, MM.cy - MM.hw * MM_SQ), .size = cw_v2(MM.hw * 2, MM.hw * MM_SQ * 2), .color = rgba(1, 1, 1, a) });
  cw_r2d_polyline(q, 4, 1.5f + 1.5f * MM.grow, true, rgba(1, 0.92f - 0.12f * MM.grow, 0.75f - 0.40f * MM.grow, (0.30f + 0.65f * MM.grow) * a));
  /* the hill, once it is called: a ring that swells and eases */
  if (g->phase >= GS_OMEN && g->phase < GS_OVER) {
    cw_vec2 c = mm_pt(GS_MID, GS_MID);
    float r = 9 + 2.5f * sinf((float)g->tick * 0.05f);
    cw_r2d_circle_lines(c, r + 1, 5, 0, rgba(0, 0, 0, 0.45f * a)), cw_r2d_circle_lines(c, r, 2.5f, 0, rgba(GOLD.r, GOLD.g, GOLD.b, a));
  }
  if (g->flag_set[0]) pic_flag(mm_pt((float)g->flag_x[0] + 0.5f, (float)g->flag_z[0] + 0.5f), 20, rgba(GOLD.r, GOLD.g, GOLD.b, a));
  /* what the view sees now: the map lies as the view does, so a plain frame */
  cw_vec2 v = mm_pt(h->ui->cam_x, h->ui->cam_z);
  float s = MM.hw / MM_HALF, fw = fmaxf(7, 15.0f * h->ui->zoom * s), fh = fmaxf(5, 10.0f * h->ui->zoom * s * MM_SQ);
  cw_r2d_rect_lines(cw_rect_make(v.x - fw - 1.5f, v.y - fh - 1.5f, fw * 2 + 3, fh * 2 + 3), 4.5f, rgba(0, 0, 0, 0.40f * a));
  cw_r2d_rect_lines(cw_rect_make(v.x - fw, v.y - fh, fw * 2, fh * 2), 2, rgba(1, 1, 1, 0.95f * a));
  /* with the focus on it: the cursor raise goes to */
  if (MM.grow > 0.3f) {
    cw_vec2 m = mm_pt(h->map_x, h->map_z);
    cw_color k = rgba(GOLD.r, GOLD.g, GOLD.b, MM.grow * a), d = rgba(0, 0, 0, 0.5f * MM.grow * a);
    /* what the view will see from there (it stops short of the world's rim, as the view does) */
    cw_vec2 l = mm_pt(fminf(fmaxf(h->map_x, 8), GS_W - 8), fminf(fmaxf(h->map_z, 8), GS_W - 8));
    cw_r2d_rect_lines(cw_rect_make(l.x - fw - 1.5f, l.y - fh - 1.5f, fw * 2 + 3, fh * 2 + 3), 4.5f, rgba(0, 0, 0, 0.35f * MM.grow * a));
    cw_r2d_rect_lines(cw_rect_make(l.x - fw, l.y - fh, fw * 2, fh * 2), 2, k);
    cw_r2d_circle_lines(m, 5, 5, 0, d), cw_r2d_circle_lines(m, 5, 2.5f, 0, k);
  }
}

/* ── the controls, in a row ──────────────────────────────────────────── */
/* each face button's glyph (the one to press solid) with what it does now; whichever is down turns gold */
static void pad_row(const hud_state *h) {
  bool field = !h->bar_focus && !h->mini_focus;
  const char *says[4] = { h->mini_focus ? "go" : h->power >= 0 && field ? "cast" : h->placing ? "plant" : h->levelling ? "level" : h->bar_focus ? "use" : "raise",
                          h->mini_focus ? "back" : (h->power >= 0 && field) || h->placing ? "cancel" : h->levelling ? "done" : h->bar_focus ? "back" : "lower",
                          h->mini_focus ? "land" : h->bar_focus ? "map" : "bar", "next" };
  const float G = 46, T = 28, H = 112;
  float w = 28;
  for (int i = 0; i < 4; i++) w += cw_prompt_action_size(h->acts[i], 0, G).x + 10 + cw_font_measure(h->sans, says[i], &(cw_text_style){ .size = T }).width + 26;
  float x = 1896 - w, y = 24;
  panel(x, y, w, H, 18);
  x += 20;
  cw_prompt_text(h->sans, "{zoom_out} out  {zoom_in} in   {pause} pause", 0, cw_v2(x + 4, y + 68), T, INK, CW_ALIGN_LEFT);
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
  marks(h);
  counts(h);
  if (GS_MATCH) balance(h);
  bar(h);
  hint(h);
  tooltip(h);
  if (h->mini) minimap(h);
  else MM.shown = false;
  banner(h);
  /* the controls, at the top right, unless the player turned them off (Settings, Show controls); the hints stay */
  if (cw_shell_prompts_shown()) pad_row(h);
}
