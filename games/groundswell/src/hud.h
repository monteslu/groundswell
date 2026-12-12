/* Groundswell's screen furniture, over the 3D view: the bottom bar (the mana and the powers it will buy, the
 * follower modes, the tools), the people's counts, the hint, the tooltip by the cursor, the intent marks over the
 * walkers near it, and the small map in the corner. Canvas pixels, 1920 x 1080. */
#ifndef GS_HUD_H
#define GS_HUD_H
#include <stdbool.h>
#include "cartwheel/render2d.h"
#include "cartwheel/input.h"
#include "battle.h"
#include "god.h"
#include "sim.h"
#include "view.h"

/* the bar's items, left to right; a power dark until the mana reaches its price */
enum {
  HUD_POWER0, HUD_POWER1, HUD_POWER2, HUD_POWER3, HUD_POWER4, HUD_POWER5,
  HUD_MODE0, HUD_MODE1, HUD_MODE2, HUD_MODE3,
  HUD_FLAG, HUD_LEVEL, HUD_MAP,
  HUD_ITEMS
};

typedef struct hud_state {
  const gs_world *g;
  const gv_ui *ui;
  cw_font serif, sans;
  bool bar_focus, placing, levelling;
  bool mini, mini_focus;       /* the small map shows; the focus is on it (it grows, and its cursor shows) */
  bool campaign;               /* a world of the campaign: its panels are campaign.c's */
  bool round, over;            /* the panel a match begins with; the one it ends with */
  int level;                   /* the rival picked */
  const gs_god *rival;         /* NULL: none */
  const char *banner, *banner2; /* what has just begun, in large letters */
  float banner_a;              /* seconds it has left */
  float guard;                 /* 0..1: how long the button has been held on a home that would fall */
  bool point;                  /* an arrow points the way to the rival */
  cw_action acts[4];           /* raise, lower, bar, next place: the face buttons' */
  int item;                    /* the bar's item (bar_focus) */
  float map_x, map_z;          /* the small map's cursor (tiles) */
  const char *hint;            /* prompt text, or NULL */
  bool hint_warn;
  int power;                   /* the power being aimed, or -1 */
  const char *act_name[2];     /* what A and B do now, when not raise and lower */
  float warn_a;                /* 0..1: the warning line's fade */
  const char *warn;
  const char *tip1, *tip2;     /* the cursor's tooltip */
  float tip_x, tip_y;
  float dt;
} hud_state;

/* a bar item the player has in this world */
bool hud_has(const gs_world *g, int item);
void hud_draw(const hud_state *h);
/* on the round panel: 0..2 a rival, 3 begin; -1 elsewhere */
int hud_round_at(float x, float y);
/* the item a canvas point is on (a tap), or -1 */
int hud_item_at(float x, float y);
/* the small map's picture kept up with the world: a few rows of it a frame (quarter: the view's quarter turns, which it
 * lies by) */
void hud_mini_update(const gs_world *g, int quarter);
/* a canvas point on the small map as it was last drawn, in tiles; false off it, or when it is not shown */
bool hud_mini_at(float x, float y, float *tx, float *tz);
#endif
