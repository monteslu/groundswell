/* What powers.c needs of sim.c's insides. */
#ifndef GS_SIM_IN_H
#define GS_SIM_IN_H
#include "sim.h"
uint32_t gsi_rnd(gs_world *g);
float gsi_frnd(gs_world *g);
void gsi_event(gs_world *g, gs_evkind k, int x, int z, int a, int b, int c);
void gsi_mark_land(gs_world *g, int px, int pz);
void gsi_shed(gs_world *g, int px, int pz);
bool gsi_rim(int px, int pz);
void gsi_kill_walker(gs_world *g, int i);
/* a home lost: 0 its ground broke, 1 drowned, 2 quake, 3 swallowed by a bog, 4 burned. share: how much of its people get out */
void gsi_ruin(gs_world *g, int i, int why, float share);
void gsi_phase(gs_world *g, gs_phase p);
/* a world laid down by hand (worlds.c) is ready to play: the fields, the room and the reaches worked out */
void gsi_begin(gs_world *g);
void gsi_wake(gs_world *g, int cx, int cz);
#endif
