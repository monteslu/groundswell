/* Groundswell's 3D view: the land (chunked heightfield meshes that swell and sink toward the rules' lattice), the
 * water over it and the open sea round the world, walkers, settlements by tier, trees, the rally flag, the cursor,
 * the settle preview, the walkers' paths and effects. World metres: a tile is a metre, a height level GV_UNIT. */
#ifndef GV_VIEW_H
#define GV_VIEW_H
#include <stdbool.h>
#include "cartwheel/scene.h"
#include "sim.h"

#define GV_UNIT 0.55f /* metres a height level */

typedef struct gv_ui {
  float cur_x, cur_z;    /* the cursor (tile units) */
  int pt_x, pt_z;        /* the lattice point A and B shape */
  float cam_x, cam_z;    /* where the view looks (tile units) */
  int quarter;           /* view quarter turns */
  bool cursor;           /* the cursor shows (play, not the bar) */
  bool placing_flag;     /* the flag tool is picked: a ghost flag at the cursor */
  int shaping;           /* +1 raising, -1 lowering, 0 neither: the cursor's ring pulses */
  int focus_walkers[16]; /* walkers whose ways show (near the cursor) */
  int nfocus;
} gv_ui;

void gv_init(cw_node root);
void gv_reset(void);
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
/* the grounding check: how far the worst tent, wall, tower, tree and walker's leg drawn now stands over the shown land
 * (metres; above 0 floats), lift added to each (the gate's control) */
void gv_grounding(float lift, float *tents, float *walls, float *towers, float *trees, float *legs, int *checked);
/* debug: chunks rebuilt last frame, instances drawn */
void gv_counts(int *land_chunks, int *water_chunks, int *walkers, int *buildings, int *trees);
#endif
