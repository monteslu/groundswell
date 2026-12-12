/* Groundswell's 3D view: the land (chunked heightfield meshes that swell and sink toward the rules' lattice), the
 * water over it and the open sea round the world, walkers, settlements by tier, trees, the rally flag, the cursor,
 * the settle preview, the walkers' paths and effects. World metres: a tile is a metre, a height level a little over half one. */
#ifndef GV_VIEW_H
#define GV_VIEW_H
#include <stdbool.h>
#include "cartwheel/scene.h"
#include "sim.h"

/* the render layer of what may be drawn depth-only before the picture (the land, what grows on it and the homes: the
 * big surfaces, whose pixels are dear); main.c says where that is so */
#define GV_DEPTH_FIRST 2u


typedef struct gv_ui {
  float cur_x, cur_z;    /* the cursor (tile units) */
  int pt_x, pt_z;        /* the lattice point A and B shape */
  float cam_x, cam_z;    /* where the view looks (tile units) */
  int quarter;           /* view quarter turns */
  float zoom;            /* the eye's distance against the normal view's */
  bool cursor;           /* the cursor shows (play, not the bar) */
  bool placing_flag;     /* the flag tool is picked: a ghost flag at the cursor */
  int shaping;           /* +1 raising, -1 lowering, 0 neither: the cursor's ring pulses */
  bool barred;           /* nothing may be shaped here */
  float guard;           /* 0..1: a home of the player's own would fall, and how long the button has been held on it */
  int doomed;            /* that home (index), or -1: it shows red */
  bool edge;             /* show the reach's edge though the cursor is not by it (a press was refused) */
  bool reach;            /* show how far the god reaches */
  bool zone, zone_tool;  /* a square of tiles shows round (zone_x, zone_z): a home's there, or the level tool's */
  int zone_x, zone_z, zone_h;
  bool hand, hand_shaping; /* the rival's hand, and that it is at work */
  float hand_x, hand_z;
  int power;             /* a power picked, to be cast at the cursor (gs_power), or -1 */
  bool power_ok;         /* it may be */
  bool omen;             /* the rival is gathering one: which, where, how far along (0..1) */
  int omen_power;
  float omen_x, omen_z, omen_k;
  int focus_walkers[16]; /* walkers whose ways show (near the cursor) */
  int nfocus;
} gv_ui;

void gv_init(cw_node root);
void gv_reset(void);
/* (after gv_reset) a stone for somebody lost in another world; fresh: some of theirs stand by it a while */
void gv_stone(float x, float z, bool fresh);
/* where the i-th stone stands now (the first ones are gv_stone's, in order): set again off fields and paths as they grow */
bool gv_stone_pos(int i, float *x, float *z);
/* (debug) of the first n stones, how many stand near the view, how many of those on ground that will not do, and how many would where they were first put */
void gv_stones_check(const gs_world *g, int n, int *near, int *bad, int *bad_was);
/* the season what grows is in (a gw_look), and how lit the windows are (0..1) */
void gv_season(int look, float lamps);
/* every rendered frame: alpha is the fraction of a tick since the last, dt seconds */
void gv_frame(const gs_world *g, const gv_ui *ui, float alpha, float dt);
/* the rules' events of a tick (sparkles, dust, splashes, rings) */
void gv_events(const gs_world *g);
/* a world point (tile units, metres up) on the canvas (1920 x 1080); false behind the camera */
bool gv_project(float x, float y, float z, float *sx, float *sy);
/* the tile under a canvas point (the eye's ray over the shown land); false off the world */
bool gv_pick(float sx, float sy, float *x, float *z);
/* the shown ground's height (metres) at a point in tile units */
float gv_ground(float x, float z);
/* the camera's yaw (radians, eased): the d-pad maps by it */
float gv_yaw(void);
/* the grounding check: how far the worst home, tree and walker's leg drawn now stands over the shown land (metres;
 * lift is added to each: the gate's control), and how many were checked */
void gv_startle(float x, float z); /* those near throw up their hands */
void gv_grounding(float lift, float *homes, float *trees, float *legs, float *deep, int *checked);
float gv_home(const gs_settle *s, bool half); /* a home's half width, or how tall it stands (metres) */
void gv_ring(float x, float y, float z, float r, float life, float cr, float cg, float cb); /* a ring that spreads and fades (tile units, metres up) */
float gv_focus(const gv_ui *ui, float dt);
/* the joints check: how far a leg's top is from its waist, an arm from its shoulder, at the worst (metres) of those
 * drawn; old: bend them at the feet from now on (the gate's control) */
void gv_joints(int old, float *hips, float *shoulders, int *checked);
void gv_poses(int on, float x, float z); /* every pose, held still (debug) */
void gv_scale(int which); /* people against buildings, trees and land (debug): 0, 1, 2 */
void gv_zoom(float z);                     /* the eye this much nearer (debug: 1 the game's own) */
void gv_trouble(bool *alarm, bool *fight); /* in view: a home has just taken fright; blows are being struck */
float gv_mood(void); /* how much trouble is in view, 0..1 (the picture cools with it) */
int gv_villagers(void);
void gv_woods(bool on); /* a wood everywhere */
void gv_part(const char *what, bool on); /* a part of the picture on or off, to see what it costs (tests) */ /* people at home shown out in their fields (the last frame) */
/* what the last frame drew: land and water chunks rebuilt, walkers, homes and trees shown */
void gv_counts(int *land_chunks, int *water_chunks, int *walkers, int *buildings, int *trees);
#endif
