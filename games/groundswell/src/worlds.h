/* The campaign's worlds (worlds.c): the table of them, and the land each is played on. Rules only, no engine calls: the
 * same worlds are built by the game and by groundswell_soak (tests/groundswell-campaign.mjs plays them all).
 *
 * A world is a shape of land (gw_shape), a seed, a look (what the view paints it as: campaign.c, look.c), a rival (one
 * of the three levels of god.c, bent by a manner: who it is), the powers each side has, the things the player may do in
 * it (gs_world.tools), what each side starts with, and when its Groundswell comes. */
#ifndef GS_WORLDS_H
#define GS_WORLDS_H
#include "god.h"
#include "sim.h"

typedef enum {
  GW_ISLES,    /* two islands and lesser ones round them: gs_new's own land */
  GW_STONES,   /* many small islands, a few strides of sea between each and the next */
  GW_VALLEY,   /* one long valley between hills, a river across it, two fords */
  GW_RING,     /* a ring of land about a lagoon: two ways round */
  GW_NECK,     /* two islands and one narrow neck of land between them */
  GW_CLIFFS,   /* tables of land at every height, banks between, split by arms of the sea */
  GW_WOODS,    /* one land, all of it under trees */
  GW_TABLE,    /* each people on a high table of rock over low country */
  GW_FEN,      /* low wet ground and pools everywhere */
  GW_MOOR,     /* one rolling land */
  GW_BOWL,     /* the rival in an island's bowl of hills with a gap in it, the player on a small island of their own */
  GW_FLATS,    /* the rival's wide island low to the sea, the player's small one high */
  GW_FAR,      /* two islands at the two ends of the world, the player's the small one */
  GW_LAKES,    /* one land full of lakes */
  GW_SPINE,    /* a mountain wall down the middle, two passes over it */
  GW_ROADS,    /* two islands, two necks of land between them */
  GW_OLD,      /* the old country: hills, woods, a river, all of it */
  GW_CHART,    /* the campaign's map: a small island a world */
  GW_SHAPES
} gw_shape;

typedef enum { GW_COAST, GW_HIGHLAND, GW_WOODLAND, GW_AUTUMN, GW_SNOW, GW_MARSH, GW_DRY, GW_DUSK, GW_NIGHT, GW_LOWLAND, GW_LOOKS } gw_look;

/* who the rival is: a level's hand, bent */
typedef enum {
  GW_PLAIN,    /* the level as it is */
  GW_SLEEPER,  /* wakes late, works slowly, harms nobody */
  GW_FARMER,   /* a level's own hand, that comes for nobody till late */
  GW_RAIDER,   /* comes early and often, in small bands */
  GW_STORM,    /* saves its mana for great works */
  GW_GRUDGE,   /* leaves you be until you strike it */
  GW_MANNERS
} gw_manner;

/* gs_world.tools */
#define GW_FLAG GS_TOOL_FLAG
#define GW_MODES GS_TOOL_MODES

typedef struct gw_world {
  const char *name;
  const char *story;     /* a line on the map */
  const char *brings;    /* what is new in it, or NULL */
  const char *foe;       /* who the rival is: a line */
  uint8_t shape, look, level, manner;
  uint32_t seed;
  uint8_t tools;
  uint8_t powers, theirs; /* a bit a power */
  int rise;              /* seconds to the Groundswell */
  uint8_t homes[2];      /* homes each starts with, besides the first */
  int mana;              /* the player's, at the start */
  float pace;            /* the rival's hand: 1 its level's own, more is slower (0: 1) */
  float wood;            /* how much of it is wild: 1 the common share */
} gw_world;

#define GW_WORLDS 20
extern const gw_world GW[GW_WORLDS];

/* the power world i brings (gs_power), or -1 */
int gw_brings(int i);
/* build world i (its land, its peoples, what its gods may do) */
void gw_make(gs_world *g, int i);
/* the rival's hand, in world i (gs_god_init, and its manner) */
void gw_rival(gs_god *d, const gs_world *g, int i);
/* the campaign's map: an island a world (its middle, tiles: GW_AT). state: 0 not yet open, 1 open, 2 won */
void gw_chart(gs_world *g, const uint8_t *state);
extern const int16_t GW_AT[GW_WORLDS][2];
#endif
