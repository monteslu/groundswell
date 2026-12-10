/* Groundswell's screen furniture (hud.h). */
#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/prompt.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"

const float HUD_POWER_MANA[6] = { 150, 300, 450, 600, 800, 1000 };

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
  if (i <= HUD_MODE3) return cw_rect_make(930 + (float)(i - HUD_MODE0) * 168, BAR_Y + 10, 158, 92);
  return cw_rect_make(1640 + (float)(i - HUD_FLAG) * 130, BAR_Y + 10, 120, 92);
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
static void pic_lock(cw_vec2 c, float s, cw_color k) {
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.22f, c.y - s * 0.04f, s * 0.44f, s * 0.34f), 4, 0, k);
  cw_r2d_arc(cw_v2(c.x, c.y - s * 0.06f), s * 0.11f, s * 0.17f, 3.14159f, 6.28318f, 16, k);
}
static void pic(int item, cw_vec2 c, float s, cw_color k) {
  if (item <= HUD_POWER5) pic_lock(c, s, k);
  else if (item == HUD_MODE0) pic_house(c, s, k);
  else if (item == HUD_MODE1) pic_gather(c, s, k);
  else if (item == HUD_MODE2) pic_fight(c, s, k);
  else if (item == HUD_MODE3) pic_flag(c, s, k);
  else if (item == HUD_FLAG) pic_flag(c, s, k);
  else pic_map(c, s, k);
}
static const char *const ITEM_NAME[HUD_ITEMS] = { "", "", "", "", "", "", "Settle", "Gather", "Fight", "Rally", "Rally flag", "Map" };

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
    float mx = x + w * HUD_POWER_MANA[i] / GS_MANA_MAX;
    cw_r2d_rect(cw_rect_make(mx - 1.5f, by - 5, 3, bh + 10), rgba(1, 1, 1, g->mana[0] >= HUD_POWER_MANA[i] ? 0.8f : 0.3f));
  }
  text(h->sans, "your people's faith fills it", x, by + 34, 18, QUIET, CW_ALIGN_LEFT);
  /* the powers, in order of price: a later build unlocks them */
  for (int i = HUD_POWER0; i <= HUD_POWER5; i++) {
    cw_rect r = item_rect(i);
    cw_vec2 c = { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
    bool sel = h->bar_focus && h->item == i;
    cw_r2d_circle(c, 34, 0, rgba(0.10f, 0.11f, 0.15f, 0.9f));
    cw_r2d_circle_lines(c, 34, sel ? 4 : 2, 0, sel ? GOLD : rgba(1, 1, 1, 0.18f));
    pic_lock(c, 48, rgba(0.6f, 0.62f, 0.68f, 0.8f));
    snprintf(b, sizeof b, "%d", (int)HUD_POWER_MANA[i]);
    text(h->sans, b, c.x, r.y + r.h + 6, 18, QUIET, CW_ALIGN_CENTER);
  }
  /* the modes */
  for (int i = HUD_MODE0; i <= HUD_MODE3; i++) {
    cw_rect r = item_rect(i);
    bool on = (int)g->mode[0] == i - HUD_MODE0;
    bool sel = h->bar_focus && h->item == i;
    cw_r2d_round_rect(r, 14, 0, on ? rgba(1.0f, 0.76f, 0.28f, 0.24f) : rgba(0.10f, 0.11f, 0.15f, 0.85f));
    cw_r2d_round_rect_lines(r, 14, sel ? 4 : on ? 2.5f : 1.5f, 0, sel ? GOLD : on ? rgba(1, 0.8f, 0.4f, 0.8f) : rgba(1, 1, 1, 0.16f));
    cw_color k = on ? GOLD : INK;
    pic(i, cw_v2(r.x + 36, r.y + r.h * 0.5f), 52, k);
    text(h->sans, ITEM_NAME[i], r.x + 68, r.y + 34, 22, k, CW_ALIGN_LEFT);
  }
  /* the tools */
  for (int i = HUD_FLAG; i <= HUD_MAP; i++) {
    cw_rect r = item_rect(i);
    bool sel = h->bar_focus && h->item == i;
    bool on = i == HUD_FLAG && h->placing;
    cw_r2d_round_rect(r, 14, 0, on ? rgba(1.0f, 0.76f, 0.28f, 0.24f) : rgba(0.10f, 0.11f, 0.15f, 0.85f));
    cw_r2d_round_rect_lines(r, 14, sel ? 4 : 1.5f, 0, sel ? GOLD : rgba(1, 1, 1, 0.16f));
    pic(i, cw_v2(r.x + r.w * 0.5f, r.y + 34), 50, i == HUD_FLAG ? GOLD : INK);
    text(h->sans, i == HUD_FLAG ? "Flag" : "Map", r.x + r.w * 0.5f, r.y + 62, 20, INK, CW_ALIGN_CENTER);
  }
  /* what the focus item is */
  if (h->bar_focus) {
    const char *name = h->item <= HUD_POWER5 ? "A power for a later world" : ITEM_NAME[h->item];
    const char *what = h->item <= HUD_POWER5 ? "not in this world yet"
                       : h->item == HUD_MODE0 ? "everyone finds flat ground to live on"
                       : h->item == HUD_MODE1 ? "walkers join into bigger bands, then settle"
                       : h->item == HUD_MODE2 ? "walkers seek out the rival's people"
                       : h->item == HUD_MODE3 ? "walkers go to the rally flag"
                       : h->item == HUD_FLAG  ? "place it: the next press plants it on the map"
                                              : "the whole world at a glance";
    cw_rect r = item_rect(h->item);
    float cx = r.x + r.w * 0.5f, tw = 380;
    cx = fminf(fmaxf(cx, 24 + tw * 0.5f), 1896 - tw * 0.5f);
    panel(cx - tw * 0.5f, BAR_Y - 110, tw, 92, 16);
    text(h->serif, name, cx, BAR_Y - 102, 32, GOLD, CW_ALIGN_CENTER);
    text(h->sans, what, cx, BAR_Y - 60, 22, INK, CW_ALIGN_CENTER);
  }
}

static void counts(const hud_state *h) {
  const gs_world *g = h->g;
  char b[64];
  panel(24, 24, 360, 150, 18);
  text(h->sans, "YOUR PEOPLE", 46, 36, 22, TEAM[0], CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "%d", g->pop[0]);
  text(h->serif, b, 46, 58, 54, INK, CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "%d settlements", g->settles[0]);
  text(h->sans, b, 200, 70, 22, QUIET, CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "%d walking", g->walkers[0]);
  text(h->sans, b, 200, 98, 22, QUIET, CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "RIVAL  %d", g->pop[1]);
  text(h->sans, b, 46, 134, 22, TEAM[1], CW_ALIGN_LEFT);
  /* the tiers, small houses: lit by how many stand */
  for (int t = 1; t <= GS_TIERS; t++) {
    cw_vec2 c = { 214 + (float)t * 30, 146 };
    cw_color k = g->tiers[0][t] ? GOLD : rgba(1, 1, 1, 0.22f);
    pic_house(c, 18 + (float)t * 2, k);
  }
}

static void hint(const hud_state *h) {
  if (h->overview) return;
  if (h->hint) {
    cw_vec2 sz = cw_prompt_text_size(h->sans, h->hint, -1, 28);
    float w = sz.x + 56, x = 960 - w * 0.5f, y = BAR_Y - (h->bar_focus ? 210 : 82);
    cw_r2d_round_rect(cw_rect_make(x, y, w, 56), 18, 0, rgba(0.05f, 0.06f, 0.09f, 0.74f));
    cw_prompt_text(h->sans, h->hint, -1, cw_v2(960, y + 13), 28, INK, CW_ALIGN_CENTER);
  }
  if (h->warn && h->warn_a > 0.01f) {
    float a = fminf(1, h->warn_a);
    cw_vec2 sz = cw_prompt_text_size(h->sans, h->warn, -1, 28);
    float w = sz.x + 56, x = 960 - w * 0.5f;
    cw_r2d_round_rect(cw_rect_make(x, 120, w, 56), 18, 0, rgba(0.30f, 0.10f, 0.05f, 0.75f * a));
    cw_prompt_text(h->sans, h->warn, -1, cw_v2(960, 133), 28, rgba(1, 0.85f, 0.7f, a), CW_ALIGN_CENTER);
  }
}

static void tooltip(const hud_state *h) {
  if (!h->tip1 || h->overview || h->bar_focus) return;
  float w1 = cw_font_measure(h->serif, h->tip1, &(cw_text_style){ .size = 26 }).width;
  float w2 = h->tip2 ? cw_font_measure(h->sans, h->tip2, &(cw_text_style){ .size = 20 }).width : 0;
  float w = fmaxf(w1, w2) + 36, hh = h->tip2 ? 80 : 52;
  float x = h->tip_x + 48, y = h->tip_y - hh - 10;
  if (x + w > 1896) x = h->tip_x - 48 - w;
  if (y < 190) y = h->tip_y + 30;
  cw_r2d_round_rect(cw_rect_make(x, y, w, hh), 12, 0, rgba(0.05f, 0.06f, 0.09f, 0.75f));
  text(h->serif, h->tip1, x + 18, y + 10, 26, INK, CW_ALIGN_LEFT);
  if (h->tip2) text(h->sans, h->tip2, x + 18, y + 46, 20, QUIET, CW_ALIGN_LEFT);
}

/* what the walkers near the cursor are doing, a small mark over each head */
static void intents(const hud_state *h) {
  if (h->overview) return;
  const gs_world *g = h->g;
  for (int i = 0; i < h->ui->nfocus; i++) {
    const gs_walker *w = &g->wk[h->ui->focus_walkers[i]];
    if (!w->alive) continue;
    float sx, sy;
    if (!gv_project(w->x, gv_ground(w->x, w->z) + 0.75f, w->z, &sx, &sy)) continue;
    cw_color k = w->state == GS_W_SETTLE ? rgba(0.5f, 1.0f, 0.55f, 0.95f)
                 : w->state == GS_W_FLAG || w->state == GS_W_LEAD ? GOLD
                 : w->state == GS_W_GATHER ? rgba(0.45f, 0.9f, 1.0f, 0.95f)
                 : w->state >= GS_W_HUNT ? rgba(1.0f, 0.4f, 0.3f, 0.95f) : rgba(0.85f, 0.85f, 0.9f, 0.9f);
    cw_vec2 c = { sx, sy - 14 };
    cw_r2d_circle(c, 15, 0, rgba(0.05f, 0.06f, 0.09f, 0.7f));
    if (w->state == GS_W_SETTLE) pic_house(c, 20, k);
    else if (w->state == GS_W_FLAG || w->state == GS_W_LEAD) pic_flag(c, 20, k);
    else if (w->state == GS_W_GATHER) pic_gather(c, 22, k);
    else if (w->state >= GS_W_HUNT) pic_fight(c, 20, k);
    else {
      cw_r2d_circle(cw_v2(c.x - 5, c.y), 2.5f, 0, k);
      cw_r2d_circle(cw_v2(c.x, c.y), 2.5f, 0, k);
      cw_r2d_circle(cw_v2(c.x + 5, c.y), 2.5f, 0, k);
    }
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
static void overview(const hud_state *h) {
  const gs_world *g = h->g;
  cw_r2d_rect(cw_rect_make(0, 0, 1920, 1080), rgba(0.02f, 0.03f, 0.06f, 0.72f));
  panel(MAP_X - 14, MAP_Y - 14, MAP_S + 28, MAP_S + 28, 18);
  cw_r2d_sprite(&(cw_sprite){ .texture = h->map, .pos = cw_v2(MAP_X, MAP_Y), .size = cw_v2(MAP_S, MAP_S) });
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
  if (g->flag_set[0]) pic_flag(map_pt((float)g->flag_x[0] + 0.5f, (float)g->flag_z[0] + 0.5f), 34, GOLD);
  /* where the view looks, a diamond turned with it, and the map's own cursor */
  cw_vec2 v = map_pt(h->ui->cam_x, h->ui->cam_z);
  float yw = 0.7853982f + (float)h->ui->quarter * 1.5707963f, rx = 24.0f / GS_W * MAP_S, rz = 17.0f / GS_W * MAP_S;
  cw_vec2 q[4];
  for (int i = 0; i < 4; i++) {
    float ax = (i == 0 || i == 3 ? -1 : 1) * rx, az = (i < 2 ? -1 : 1) * rz;
    q[i] = cw_v2(v.x + cosf(yw) * ax + sinf(yw) * az, v.y - sinf(yw) * ax + cosf(yw) * az);
  }
  cw_r2d_polyline(q, 4, 2.5f, true, rgba(1, 1, 1, 0.75f));
  cw_vec2 m = map_pt(h->map_x, h->map_z);
  cw_r2d_circle_lines(m, 12, 3, 0, GOLD);
  cw_r2d_line(cw_v2(m.x - 20, m.y), cw_v2(m.x - 8, m.y), 2, GOLD), cw_r2d_line(cw_v2(m.x + 8, m.y), cw_v2(m.x + 20, m.y), 2, GOLD);
  cw_r2d_line(cw_v2(m.x, m.y - 20), cw_v2(m.x, m.y - 8), 2, GOLD), cw_r2d_line(cw_v2(m.x, m.y + 8), cw_v2(m.x, m.y + 20), 2, GOLD);
  text(h->serif, "The world", 60, 90, 48, INK, CW_ALIGN_LEFT);
  static const char *const LINES[] = { "{raise} go there", "{map|lower} close" };
  for (int i = 0; i < 2; i++) cw_prompt_text(h->sans, LINES[i], -1, cw_v2(60, 170 + (float)i * 46), 28, INK, CW_ALIGN_LEFT);
  cw_r2d_circle(cw_v2(72, 300), 8, 0, TEAM[0]);
  text(h->sans, "your people", 92, 286, 24, INK, CW_ALIGN_LEFT);
  cw_r2d_circle(cw_v2(72, 336), 8, 0, TEAM[1]);
  text(h->sans, "the rival's people", 92, 322, 24, INK, CW_ALIGN_LEFT);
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

void hud_draw(const hud_state *h) {
  intents(h);
  if (h->overview) { overview(h); return; }
  counts(h);
  bar(h);
  hint(h);
  tooltip(h);
  /* the controls, small, at the top right, unless the player turned them off (Settings, Show controls); the hints stay */
  if (!cw_shell_prompts_shown()) return;
  static const char *const KEYS[] = { "{move_left|move_right|move_up|move_down} move", "{raise} raise  {lower} lower", "{bar} bar  {poi} next place", "{view_left|view_right} turn  {map} map" };
  for (int i = 0; i < 4; i++) cw_prompt_text(h->sans, KEYS[i], -1, cw_v2(1896, 30 + (float)i * 40), 24, rgba(0.9f, 0.9f, 0.92f, 0.85f), CW_ALIGN_RIGHT);
}
