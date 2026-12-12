/* Groundswell's rules: no engine calls, deterministic, one tick at a time (GS_TPS a second).
 *
 *   the land      a lattice of GS_P x GS_P points, each an integer height level; neighbours (diagonals too) differ by
 *                 at most one level, so raising a point lifts a hill round it and lowering one digs a pit. Level 0 is
 *                 under the sea (the sea stands at GS_SEA, half a level); GS_HMIN..GS_HMAX. The two peoples start on
 *                 islands with the sea between them.
 *   the reach     a god shapes the land only where its own people are near (gs_reach): a home reaches a fair way, a
 *                 walker a little, and the ground of a home of theirs that fell for two minutes after (GS_FELL_S),
 *                 so that it can be made level for them again. It never shapes the other people's homes and fields, and its own homes only when
 *                 told twice (gs_shape with force).
 *   the water     a depth per tile (GS_W x GS_W), moved by virtual pipes between neighbours, the open sea all round
 *                 the world: dig a channel from the shore and the sea runs into it; raise the ground under a pond
 *                 and the pond runs off downhill.
 *   walkers       followers out in the world: each carries some people (str). They obey the god's one global mode
 *                 and pick their own way there; what each is doing and where it is going is in its state and path. A
 *                 walker too long without a home grows weary, and loses people one by one.
 *   settlements   a walker that reaches a flat, dry tile with fields beside it and no home near settles there. The
 *                 flat, cleared tiles round it (5 x 5, at its own height, not a nearer settlement's) are its fields; the
 *                 more fields, the bigger the tier and the more people it holds. A full settlement sends out a walker
 *                 when there is room somewhere for it to walk to. A home stormed changes hands.
 *   the ways      distance fields over the whole world (gs_flow: to the flag, to the nearest enemy, to the nearest
 *                 room), each rebuilt a slice a tick, so a walker finds its way however far it is.
 *   mana          every person adds to the god's mana; shaping the land spends it, a level a point (land raised out
 *                 of the sea twice that).
 *   the flag      each god's rally flag; in the rally mode every walker heads for it, and the first to reach it leads.
 *   the powers    powers.h: what a god's mana buys besides the land
 *   the end       a people with nobody left has lost. A match cannot last for ever: late in it the Groundswell comes.
 *                 A hill heaves up out of the sea in the middle of the world with a causeway to each people, the
 *                 homes empty, and everyone marches to it and fights until one people is left.
 *   factions      0 is the player's people, 1 the rival's; the rules make no difference between them. */
#ifndef GS_SIM_H
#define GS_SIM_H
#include <stdbool.h>
#include <stdint.h>

#define GS_W 256          /* tiles a side */
#define GS_FELL_S 120     /* seconds a god still reaches where a home of its people fell: the ground can be made level for them again */
#define GS_P (GS_W + 1)   /* lattice points a side */
#define GS_TPS 60
#define GS_HMIN (-3)
#define GS_HMAX 14
#define GS_SEA 0.5f       /* the sea's surface, in levels */
#define GS_WET 0.08f      /* a tile wetter than this (depth, levels) is water to a walker */
#define GS_MAX_WALKERS 1200
#define GS_MAX_SETTLE 640
#define GS_PATH 48
#define GS_MATCH 1       /* the rival god plays, and the Groundswell ends the match (0: neither, to look at the land) */
#define GS_MANA_MAX 1000.0f
#define GS_COST_LEVEL 1.0f /* mana a point a level */
#define GS_FACTIONS 2
#define GS_SPEED (1.45f / GS_TPS) /* a walker's, tiles a tick */
#define GS_MANA_CLASH 2.0f /* mana a second in the last battle, the same for both */
#define GS_TIERS 5
#define GS_CHUNK 16       /* tiles a side of a dirty chunk (the view rebuilds a chunk at a time) */
#define GS_CHUNKS (GS_W / GS_CHUNK)
#define GS_MAX_EV 96
#define GS_ROOM 4          /* tiles between two homes, at least */
#define GS_MIN_FIELDS 4    /* a home needs this many fields to be founded */
#define GS_FAR 0xffff      /* a flow field's "no way there" */
/* the Groundswell, in seconds: it comes only when a god casts The Call. A minute after the Call the hill rises, and it
 * rises for so long before everyone marches */
#define GS_CALL_T 60
#define GS_RISE_T 25
#define GS_MID (GS_W / 2) /* where it rises */

typedef enum { GS_PLAYING, GS_OMEN, GS_RISING, GS_CLASH, GS_OVER } gs_phase;
/* what gs_shape answers when it moved nothing */
enum { GS_NO_MOVE = 0, GS_NO_MANA = -1, GS_NO_REACH = -2, GS_NO_THEIRS = -3, GS_NO_OWN = -4, GS_NO_MERCY = -5, GS_NO_WAY = -6, GS_NO_PLACE = -7, GS_NO_TIME = -8, GS_NO_POWER = -9 };
typedef enum { GS_P_QUAKE, GS_P_MIRE, GS_P_HERO, GS_P_MOUNT, GS_P_TIDE, GS_P_CALL, GS_POWERS } gs_power;
/* what the player may do in a world (gs_world.tools): all of it, but in the campaign's first ones */
#define GS_TOOL_FLAG 1
#define GS_TOOL_MODES 2
#define GS_TOOL_ALL 3
#define GS_ACTS 8
typedef struct gs_act {  /* a power at work */
  uint8_t on, power, f;
  int16_t x, z, base;    /* where; the ground's height there when it was cast */
  int32_t t;             /* the tick it was cast */
  float ang;             /* a landbreak's line */
  uint32_t seed;
} gs_act;
typedef enum { GS_FLOW_FLAG, GS_FLOW_FOE, GS_FLOW_SITE, GS_FLOWS } gs_flow;

typedef enum { GS_MODE_SETTLE, GS_MODE_GATHER, GS_MODE_FIGHT, GS_MODE_FLAG, GS_MODE_COUNT } gs_mode;

typedef enum {
  GS_W_IDLE,     /* deciding */
  GS_W_SETTLE,   /* walking to a tile to settle (target) */
  GS_W_WANDER,   /* no room nearby: walking on to look further */
  GS_W_FLAG,     /* walking to the rally flag */
  GS_W_LEAD,     /* the leader, waiting at the flag */
  GS_W_GATHER,   /* walking to join another walker */
  GS_W_FLEE,     /* running from what is coming */
  GS_W_HUNT,     /* walking to an enemy */
  GS_W_BATTLE,   /* fighting an enemy walker */
  GS_W_SIEGE,    /* fighting an enemy settlement */
  GS_W_STATES
} gs_wstate;

typedef struct gs_walker {
  float x, z, px, pz;      /* tile units (tile i spans i..i+1), and the position a tick ago */
  float face;              /* heading, radians */
  int16_t str;             /* people carried */
  uint8_t faction, state, alive, leader;
  uint8_t hero;            /* the champion */
  uint8_t sink;            /* ticks in a bog */
  int16_t tx, tz;          /* target tile */
  int16_t foe;             /* the walker or settlement fought (index) */
  uint8_t path_n, path_i;
  uint16_t path[GS_PATH];  /* tiles z * GS_W + x, the way to the target */
  int32_t timer, wet_t, born;
  int32_t out;             /* ticks since it last had a home (weariness) */
  uint32_t id;
  int16_t rank;            /* the last battle: the rank it stands in (0: the front), -1 on its way there */
  float sx, sz;            /* and its place */
} gs_walker;

typedef struct gs_settle {
  int16_t tx, tz;
  uint8_t faction, tier, alive, h;
  int16_t pop, fields;
  float grow;              /* fraction of the next person */
  int32_t born, tier_t;    /* the tick it was founded, the tick its tier last changed */
  int32_t siege;           /* ticks under siege */
  int16_t sink, burn;      /* ticks in a bog; ticks alight */
  int32_t fell;            /* not alive: the tick it fell (0: never one, or taken by the other people) */
} gs_settle;

typedef enum {
  GS_EV_NONE,
  GS_EV_SHAPE,    /* a point raised or lowered (x, z the point, a: +1 / -1, b: points moved) */
  GS_EV_CLEAR,    /* wild ground cleared (x, z) */
  GS_EV_NOMANA,   /* a shape refused for want of mana */
  GS_EV_SETTLE,   /* a settlement founded (a: index) */
  GS_EV_TIER,     /* a settlement's tier changed (a: index, b: new tier, c: old tier) */
  GS_EV_RELEASE,  /* a full settlement sent out a walker (a: settlement, b: walker) */
  GS_EV_RUIN,     /* a settlement lost (a: index, b: 0 land, 1 water, 2 quake, 3 bog, 4 fire, c: whose) */
  GS_EV_TAKEN,    /* a settlement stormed, and taken (a: index, b: whose now, c: whose before) */
  GS_EV_DROWN,    /* a walker drowned (x, z) */
  GS_EV_BATTLE,   /* a battle began (x, z) */
  GS_EV_FALL,     /* a walker died in battle (x, z, a: faction) */
  GS_EV_LEADER,   /* a walker became the leader (a: walker) */
  GS_EV_WEARY,    /* a walker lost the last of its people to weariness (x, z, a: faction) */
  GS_EV_PHASE,    /* the match moved on (a: the gs_phase) */
  GS_EV_FLOOD,    /* water reached a tile that was dry land a moment ago (x, z) */
  GS_EV_CAST,     /* a power cast (x, z, a: which, b: whose) */
  GS_EV_STRIKE,   /* its omen is over (x, z, a: which, b: whose) */
  GS_EV_SWALLOW,  /* a band went under in a bog (x, z, a: faction) */
  GS_EV_SCORCH,   /* a band lost to lava (x, z, a: faction) */
  GS_EV_STEAM,    /* lava met water (x, z) */
  GS_EV_HERO,     /* a champion set out (x, z, a: walker, b: whose) */
  GS_EV_DIE,      /* some of a band fell in the last battle (x, z, a: faction, b: walker, c: how many) */
} gs_evkind;

typedef struct gs_event { uint8_t kind; int16_t x, z; int32_t a, b, c; } gs_event;

/* a people's host in the last battle (battle.c): the middle of its front rank, and which way it faces */
typedef struct gs_host {
  float x, z, dx, dz;
  int n, str, contact;     /* its bands there, the people in them, and the bands that are fighting */
  bool charge;             /* it goes to meet them */
  float room, press;       /* the dry ground across its front (tiles), and how hard its people strike for the crush there (1: all they can) */
} gs_host;

typedef struct gs_world {
  uint32_t seed, rng, tick;
  int8_t h[GS_P][GS_P];
  float w[GS_W][GS_W];          /* water depth, levels */
  float f[GS_W][GS_W][4];       /* outflow +x, -x, +z, -z */
  float vx[GS_W][GS_W], vz[GS_W][GS_W]; /* water velocity (for the ripples and foam) */
  float gr[GS_W][GS_W];         /* each tile's ground (gs_ground), kept as the land changes */
  uint8_t wake[GS_CHUNKS][GS_CHUNKS]; /* the water's awake chunks */
  uint16_t calm[GS_CHUNKS][GS_CHUNKS];
  int16_t occ[GS_W][GS_W];      /* settlement index + 1 standing on the tile */
  int16_t claim[GS_W][GS_W];    /* settlement index + 1 whose field the tile is */
  uint8_t wet_was[GS_W][GS_W];
  uint8_t wood[GS_W][GS_W];     /* level ground still wild (trees, scrub, stones): no field until a god shapes or clears it */
  /* the powers */
  gs_act act[GS_ACTS];
  uint8_t mire[GS_W][GS_W];     /* bog: seconds left of it */
  uint8_t rock[GS_W][GS_W];     /* ground no field till it is cleared: 1 rubble, 2 cooled lava */
  float lava[GS_W][GS_W], heat[GS_W][GS_W]; /* its depth (levels) and how hot it is, 0..1 */
  uint8_t fire[GS_W][GS_W];     /* woods alight: the fire left in them, tenths of a second (high: it spreads) */
  uint16_t bore[GS_W][GS_W];    /* a tide's wave: ticks into it that it came by (0: not yet) */
  float sea, sea_was;           /* the sea's height (GS_SEA but for a tide), and a tick ago */
  int32_t rise_s;               /* when the Groundswell rises (seconds; 0: nobody has called it) */
  int8_t caller;                /* who called it (-1: nobody) */
  int32_t cast_t[GS_FACTIONS][GS_POWERS]; /* the tick each was last cast (0: never) */
  int casts[GS_FACTIONS][GS_POWERS], struck[GS_FACTIONS][GS_POWERS]; /* how often, and the homes it took */
  int swallowed_total, scorched_total, burned_total;
  gs_walker wk[GS_MAX_WALKERS];
  gs_settle st[GS_MAX_SETTLE];
  int nwk, nst;                 /* high-water marks of the arrays */
  int alive_walkers, free_hint;
  uint32_t next_id;
  /* the god */
  uint8_t brings;                  /* the power this world is about: 1 + which, 0 none (the hints speak of it) */
  uint8_t allow[GS_FACTIONS], tools; /* a bit a power each may cast; GS_TOOL_... (gs_new: everything; worlds.c takes some away) */
  float mana[GS_FACTIONS];
  gs_mode mode[GS_FACTIONS];
  bool flag_set[GS_FACTIONS];
  int16_t flag_x[GS_FACTIONS], flag_z[GS_FACTIONS]; /* the flag's tile */
  int32_t leader[GS_FACTIONS];  /* walker index or -1 */
  uint8_t reach[GS_FACTIONS][GS_W][GS_W]; /* how far inside a god's reach a tile is: 128 and over inside */
  int fell_s;              /* how long a god still reaches the ground of a home of its people that fell (seconds; gs_new: GS_FELL_S) */
  int8_t site[GS_W][GS_W];        /* fields a home founded on the tile would have, -1 where none can be (a slice a tick) */
  uint16_t flow[GS_FACTIONS][GS_FLOWS][GS_W][GS_W]; /* steps to the flag, an enemy, room (GS_FAR: no way) */
  int foe_steps[GS_FACTIONS];     /* steps from the people's nearest home to an enemy over dry land (GS_FAR: none) */
  struct { int f, k, qh, qt; bool on, wet; uint16_t d[GS_W][GS_W], q[GS_W * GS_W]; } fb; /* the field being built */
  int rooms;                      /* tiles a home could be founded on */
  int fb_next;                    /* and the one after (faction * GS_FLOWS + field) */
  /* the match */
  uint8_t phase;                  /* gs_phase */
  int32_t phase_t;                /* the tick it began */
  gs_host host[GS_FACTIONS];      /* the last battle */
  int clash_all;                  /* the people who came to it */
  int32_t rising_t, met_t;        /* the ticks the hill began to rise, and the hosts met (0: not yet) */
  int32_t flag_t[GS_FACTIONS];    /* the tick each flag was planted */
  uint8_t order[GS_FACTIONS];     /* what each was last told in it (a gs_mode) */
  float high;                     /* how far above the rival's the player's people in the fight stand (levels) */
  int32_t winner;                 /* GS_OVER: the people left */
  int8_t rise[GS_P][GS_P];        /* the Groundswell's land, once it rises */
  int16_t start_x[GS_FACTIONS], start_z[GS_FACTIONS];
  int32_t peak[GS_FACTIONS];      /* the most people each has had */
  /* counts (refreshed every tick) */
  int pop[GS_FACTIONS], walkers[GS_FACTIONS], settles[GS_FACTIONS], tiers[GS_FACTIONS][GS_TIERS + 1];
  int battles, shaped_points, shaped_by[GS_FACTIONS], taken_by[GS_FACTIONS], weary_total, full[GS_FACTIONS], settled_total, released_total, drowned_total, fallen_total, tier_ups;
  /* change tracking for the view: the land and the water by chunk */
  uint32_t land_ver, water_ver, settle_ver;
  uint8_t land_dirty[GS_CHUNKS][GS_CHUNKS], water_dirty[GS_CHUNKS][GS_CHUNKS];
  bool claims_dirty;
  gs_event ev[GS_MAX_EV];
  int nev;
} gs_world;

void gs_new(gs_world *g, uint32_t seed);
void gs_tick(gs_world *g); /* (its events, and those of the shaping since the last, wait in ev: set nev 0 when they are read) */
/* raise (dir +1) or lower (-1) one lattice point for a faction (or dir 0: clear the wild ground of the tile px, pz), spending mana: the points moved (the hill or pit
 * round it included), or why it cannot (GS_NO_...: at the top, the bottom or the rim; no mana; no people of its own
 * near; the rival's fields; a home of its own that would fall, unless force) */
int gs_shape(gs_world *g, int faction, int px, int pz, int dir, bool force);
/* the home of the faction's own that the last gs_shape, refused with GS_NO_OWN, would have pulled down (index) */
int gs_shape_falls(void);
/* the same, touching nothing: what it would answer, and its price */
int gs_shape_test(const gs_world *g, int faction, int px, int pz, int dir, float *cost);
/* the next point to shape so the square of tiles round (tx, tz), r tiles each way, comes to height h: the nearest to
 * (nx, nz) that the faction may shape with no home falling. false: nothing (left) to do; *blocked counts points off
 * that height it may not touch. When the ground is level its wild tiles are next (dir 0). up_only: the points below it alone */
bool gs_level_next(const gs_world *g, int faction, int tx, int tz, int r, int h, bool up_only, float nx, float nz, int *px, int *pz, int *dir, int *blocked);
/* a god may shape at a lattice point */
bool gs_reach(const gs_world *g, int faction, int px, int pz);
void gs_set_mode(gs_world *g, int faction, gs_mode m);
void gs_set_flag(gs_world *g, int faction, int tx, int tz);
/* the ground of a tile (the mean of its corners, levels), and whether it is flat (four equal corners) and dry */
float gs_ground(const gs_world *g, int tx, int tz);
bool gs_flat(const gs_world *g, int tx, int tz);
bool gs_dry(const gs_world *g, int tx, int tz);
/* how many fields a settlement on this tile would have now, and the tier that gives (0: it cannot settle here) */
int gs_site(const gs_world *g, int tx, int tz, int *fields);
int gs_tier_of(int fields);
/* a home is full and its people have nowhere to walk to: it wants room */
bool gs_wants_room(const gs_world *g, int i);
float gs_mana_rate(int people); /* mana a second */
/* seconds to the Groundswell's rising (0 once it rises, and while nobody has called it) */
int gs_seconds_left(const gs_world *g);
/* The Call: the Groundswell rises in GS_CALL_T seconds (the power casts it; a test calls it straight) */
void gs_call(gs_world *g, int faction);
int gs_capacity(int tier);
uint32_t gs_hash(const gs_world *g);
/* debug: shape the land directly (no mana, no cascade checks beyond the slope rule) */
void gs_set_height(gs_world *g, int px, int pz, int h);
int gs_spawn_walker(gs_world *g, int faction, float x, float z, int str);
void gs_stage_clash(gs_world *g, int n0, int n1, int str); /* a test's scene: the last battle, the bands already at the hill */
void gs_showcase(gs_world *g, int cx, int cz, bool few); /* a test's scene: a town by the shore (few: three homes of it) */
void gs_enforce_slopes(gs_world *g); /* after the heights are written by hand: the slope rule, and the sea where it lies still */
int gs_found(gs_world *g, int faction, int tx, int tz, int pop);

extern const char *const GS_TIER_NAME[GS_TIERS + 1];
extern const char *const GS_MODE_NAME[GS_MODE_COUNT];
#endif
