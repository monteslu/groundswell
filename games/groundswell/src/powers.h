/* The six powers: what a god's mana buys besides shaping the land. Their prices mark the mana bar, cheapest first, and
 * both gods pay them and live by the same rules.
 *
 *   Landbreak   the ground tears open along a line and drops, and the land about it is left broken. Homes whose
 *               ground goes fall; most of their people walk out. Its answer: level the ground again.
 *   Mire        a bog: whoever walks into it sinks, and homes in it go under slowly. Its answer: shape the ground or
 *               drain it (the Level tool), tile by tile; it dries out by itself in the end.
 *   Champion    the leader (or the strongest band, or the biggest home's people) goes out a champion, burning the
 *               rival's homes one after another until it falls. Its answer: cut the way with water, bog it, or meet
 *               it with everybody.
 *   Firemount   a mountain heaves up and pours out lava, which runs downhill by the land as it lies, burns what it
 *               reaches, and cools to rock. Its answer: raise ground in the way; clear the rock afterward.
 *   Great Tide  the sea itself rises over all the lowest land in the world, yours and theirs, and drains away; the fields
 *               of the homes it took lie under wreckage till they are cleared. Its
 *               answer: live a level up, or ring the low homes with raised ground.
 *   The Call    the Groundswell: a minute on the hill rises and everyone fights for it. It comes no other way.
 *
 * Every one gives warning (its omen) before it strikes, people run from what they see coming, and a people with
 * hardly anything left cannot be struck at all (GS_NO_MERCY): a match ends by fighting. */
#ifndef GS_POWERS_H
#define GS_POWERS_H
#include "sim.h"

extern const char *const GS_POWER_NAME[GS_POWERS];
extern const char *const GS_POWER_SAYS[GS_POWERS];
extern const float GS_POWER_PRICE[GS_POWERS];
extern const float GS_POWER_R[GS_POWERS];      /* how far round its place it reaches (tiles; 0: it has no place) */
extern const int32_t GS_POWER_OMEN[GS_POWERS]; /* ticks of warning */
#define GS_MERCY 3                             /* homes: a people with no more is not struck (and a champion goes home) */
/* the parts of each, in ticks after the omen */
#define GS_QUAKE_T (3 * GS_TPS + 30)
#define GS_MIRE_T (80 * GS_TPS)
#define GS_MOUNT_T (7 * GS_TPS)                /* the mountain rises so long */
#define GS_POUR_T (16 * GS_TPS)                /* then the lava pours so long */
#define GS_TIDE_RISE (9 * GS_TPS)
#define GS_TIDE_HOLD (13 * GS_TPS)
#define GS_TIDE_FALL (12 * GS_TPS)
#define GS_TIDE_H 1.58f                        /* the sea's height at the full of it, levels */

/* whether it may be cast there: > 0, or GS_NO_MANA, GS_NO_MERCY, GS_NO_WAY (the champion: no dry way to the rival),
 * GS_NO_PLACE (too near the world's rim), GS_NO_TIME (the match has moved past it, or one like it is under way) */
int gs_power_test(const gs_world *g, int f, int power, float x, float z);
int gs_cast(gs_world *g, int f, int power, float x, float z);
/* what of the other people's stands in its area: homes, and the people in them (own: the caster's) */
void gs_power_hits(const gs_world *g, int f, int power, float x, float z, int *homes, int *people, int *own);
/* how far an act is along: ticks since its omen ended (below 0: the omen) */
int32_t gs_act_age(const gs_world *g, const gs_act *a);
/* the line a landbreak tears along: how far along it a point is, and how far off it (its jags counted) */
void gs_tear(const gs_act *a, float x, float z, float *along, float *off);
/* how far off (tiles) the nearest of a firemount's rivers runs: the gullies its lava comes down by */
float gs_river(const gs_act *a, float x, float z);
/* a thing to run from near a point: the act, or NULL */
const gs_act *gs_threat(const gs_world *g, float x, float z);
/* the rules' tick of it all (sim.c) */
void gs_powers_tick(gs_world *g);
#endif
