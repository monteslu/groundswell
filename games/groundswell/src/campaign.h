/* The campaign (campaign.c): the voyage of six families over the twenty worlds of worlds.c. What has been won, what it
 * cost, who is left, kept in the cart's save; the map of it; the panels a world begins and ends with; the ending.
 * main.c runs it: it asks for a world (gc_begin), hands over the rules' events, and draws what it is told to. */
#ifndef GS_CAMPAIGN_H
#define GS_CAMPAIGN_H
#include <stdbool.h>
#include "cartwheel/base.h"
#include "cartwheel/render2d.h"
#include "god.h"
#include "sim.h"
#include "worlds.h"

enum { GC_FAMILIES = 6, GC_STONES = 60 };
typedef struct gc_stone { uint8_t family, who, world, how; } gc_stone; /* somebody who did not come: how is GC_... */
/* (it only ever grows at its end: cartwheel/shell.h) */
typedef struct gc_save {
  uint8_t won[GW_WORLDS], lost[GW_WORLDS]; /* times */
  uint16_t best[GW_WORLDS], lived[GW_WORLDS]; /* the quickest win (seconds), how many lived at the last */
  uint16_t alive[GC_FAMILIES];  /* a bit a person */
  uint8_t next[GC_FAMILIES];    /* the next child's number */
  uint8_t begun, at, ended, nstones;
  gc_stone stone[GC_STONES];
  uint8_t why[GW_WORLDS];       /* how each was last lost: 1 + GC_..., 0 it has not been */
} gc_save;

void gc_init(void *block);          /* the save's block (zeros: a new voyage); it is written only by gc_keep */
void gc_keep(void);                /* what has come of it all into the block (the shell's commit follows at once: a block changed and not committed is thrown away as damaged) */
int gc_world(void);                /* the world being played, or -1: a single match, or the map */
bool gc_open(int w);               /* it may be played */
/* ── a world ── */
void gc_begin(gs_world *g, gs_god *rival, int w);
void gc_none(void);                /* a single match: none of this */
void gc_tick(const gs_world *g);   /* after every tick, its events still in it */
const char *gc_said(void);         /* something to say of a family, or NULL (each once) */
/* a home's people ("The Wrens"), or NULL; the stone at a place (tiles), in two lines, or NULL */
const char *gc_home(const gs_world *g, int settle);
const char *gc_stone_at(float x, float z, const char **second);
void gc_stone_move(int i, float x, float z); /* where the view set the i-th stone again (off fields and paths) */
int gc_stones(const gs_world *g, float (*xz)[2], int most, int *fresh); /* where the stones stand that they brought with them; the first so many are the last world's */
void gc_over(const gs_world *g);   /* the match has ended (once): what it cost; the save is ready to be written */
/* the families' names, over those of their homes that are near the cursor (tiles) */
void gc_names(const gs_world *g, cw_font sans, float x, float z);
/* ── the map ── */
void gc_map(gs_world *g);          /* its land */
bool gc_map_move(int dx, int dy);  /* a step over it, the screen's way: whether it moved */
int gc_map_at(void);
void gc_map_set(int w);
void gc_map_draw(cw_font serif, cw_font sans, float dt);
/* the panel a world begins with (over false) and ends with */
void gc_panel(const gs_world *g, cw_font serif, cw_font sans, bool over);
/* ── the end of it all ── */
bool gc_end_due(void);             /* the last world has just been won */
void gc_end_begin(void);
bool gc_end_next(void);            /* the next page; false: it is over */
void gc_end_draw(cw_font serif, cw_font sans, float dt);
void gc_grieve(int n);             /* debug: n of them lost */
void gc_unlock(int n);             /* debug: the first n worlds won */
#endif
