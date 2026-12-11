/* The last battle (battle.c), as the rest of the game sees it. */
#ifndef GS_BATTLE_H
#define GS_BATTLE_H
#include "sim.h"
#define GS_HIGH 0.24f      /* how much harder a band strikes for each level it stands above who it strikes (and softer below) */
#define GS_FLAG_R 6.0f     /* tiles: near its own flag a band strikes harder, */
#define GS_FLAG_K 1.15f    /* so much */
#define GS_ABREAST 15      /* a host's front rank, where there is room for it */
/* the people stand at a flag planted for this battle */
bool gs_holds(const gs_world *g, int f);
/* how hard a strikes at b: 1 on the same level */
float gs_blow(const gs_world *g, const gs_walker *a, const gs_walker *b);
int gs_muster_left(const gs_world *g);
/* the rules' (sim.c, powers.c) */
void gsi_battle_begin(gs_world *g);
void gsi_battle_tick(gs_world *g);
void gsi_battle_walker(gs_world *g, int i);
void gsi_battle_torn(gs_world *g, const gs_act *a);
#endif
