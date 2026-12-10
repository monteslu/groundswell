/* The newcomer bot (groundswell_auto, the soak and the gates): plays as the hints teach. It flattens the ground round
 * its people's settlements, one lattice point at a time, so they grow a tier, and moves on to the next when a
 * settlement's whole square is level. It reads only what the screen shows: the land, the settlements, the mana. */
#ifndef GS_BOT_H
#define GS_BOT_H
#include <stdbool.h>
#include "sim.h"

typedef struct gs_bot {
  int proj;          /* the settlement it is levelling round (-1: none) */
  int px, pz, dir;   /* the point it is shaping and which way */
  int done;          /* squares finished */
} gs_bot;

void gs_bot_init(gs_bot *b);
/* the next point to shape (nearest to where the cursor is) and which way; false when there is nothing to do or the
 * mana is short (it waits) */
bool gs_bot_next(gs_bot *b, const gs_world *g, int cur_px, int cur_pz, int *px, int *pz, int *dir);
#endif
