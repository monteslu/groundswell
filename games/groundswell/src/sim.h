/* Groundswell's rules: no engine calls, deterministic, one tick at a time (GS_TPS a second).
 *
 *   the land      a lattice of GS_P x GS_P points, each an integer height level; neighbours (diagonals too) differ by
 *                 at most one level, so raising a point lifts a hill round it and lowering one digs a pit. Level 0 is
 *                 under the sea (the sea stands at GS_SEA, half a level); GS_HMIN..GS_HMAX.
 *   the water     a depth per tile (GS_W x GS_W), moved by virtual pipes between neighbours, the open sea all round
 *                 the world: dig a channel from the shore and the sea runs into it; raise the ground under a pond
 *                 and the pond runs off downhill.
 *   walkers       followers out in the world: each carries some people (str). They obey the god's one global mode
 *                 and pick their own way there; what each is doing and where it is going is in its state and path.
 *   settlements   a walker that reaches a flat, dry tile with room settles there. The flat tiles round it (5 x 5,
 *                 at its own height, not taken by a nearer settlement) are its fields; the more fields, the bigger
 *                 the tier and the more people it holds. A full settlement sends out a walker.
 *   mana          every person adds to the god's mana; shaping the land spends it, a level a point.
 *   the flag      one rally flag; in the go-to-flag mode every walker heads for it, and the first to reach it leads.
 *   factions      0 is the player's people, 1 a rival people (this build: no rival god yet, the rival's people
 *                 settle on their own). Walkers of two factions that meet fight. */
#ifndef GS_SIM_H
#define GS_SIM_H
#include <stdbool.h>
#include <stdint.h>

#define GS_W 128          /* tiles a side */
#define GS_P (GS_W + 1)   /* lattice points a side */
#define GS_TPS 60
#define GS_HMIN (-3)
#define GS_HMAX 14
#define GS_SEA 0.5f       /* the sea's surface, in levels */
#define GS_WET 0.08f      /* a tile wetter than this (depth, levels) is water to a walker */
#define GS_MAX_WALKERS 1200
#define GS_MAX_SETTLE 640
#define GS_PATH 48
#define GS_MANA_MAX 1000.0f
#define GS_COST_LEVEL 2.0f /* mana a point a level */
#define GS_FACTIONS 2
#define GS_TIERS 5
#define GS_CHUNK 16       /* tiles a side of a dirty chunk (the view rebuilds a chunk at a time) */
#define GS_CHUNKS (GS_W / GS_CHUNK)
#define GS_MAX_EV 64

typedef enum { GS_MODE_SETTLE, GS_MODE_GATHER, GS_MODE_FIGHT, GS_MODE_FLAG, GS_MODE_COUNT } gs_mode;

typedef enum {
  GS_W_IDLE,     /* deciding */
  GS_W_SETTLE,   /* walking to a tile to settle (target) */
  GS_W_WANDER,   /* no room nearby: walking on to look further */
  GS_W_FLAG,     /* walking to the rally flag */
  GS_W_LEAD,     /* the leader, waiting at the flag */
  GS_W_GATHER,   /* walking to join another walker */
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
  int16_t tx, tz;          /* target tile */
  int16_t foe;             /* the walker or settlement fought (index) */
  uint8_t path_n, path_i;
  uint16_t path[GS_PATH];  /* tiles z * GS_W + x, the way to the target */
  int32_t timer, wet_t, born;
  uint32_t id;
} gs_walker;

typedef struct gs_settle {
  int16_t tx, tz;
  uint8_t faction, tier, alive, h;
  int16_t pop, fields;
  float grow;              /* fraction of the next person */
  int32_t born, tier_t;    /* the tick it was founded, the tick its tier last changed */
  int32_t siege;           /* ticks under siege */
} gs_settle;

typedef enum {
  GS_EV_NONE,
  GS_EV_SHAPE,    /* a point raised or lowered (x, z the point, a: +1 / -1, b: points moved) */
  GS_EV_NOMANA,   /* a shape refused for want of mana */
  GS_EV_SETTLE,   /* a settlement founded (a: index) */
  GS_EV_TIER,     /* a settlement's tier changed (a: index, b: new tier, c: old tier) */
  GS_EV_RELEASE,  /* a full settlement sent out a walker (a: settlement, b: walker) */
  GS_EV_RUIN,     /* a settlement lost (a: index, b: 0 land, 1 water, 2 conquest) */
  GS_EV_DROWN,    /* a walker drowned (x, z) */
  GS_EV_BATTLE,   /* a battle began (x, z) */
  GS_EV_FALL,     /* a walker died in battle (x, z, a: faction) */
  GS_EV_LEADER,   /* a walker became the leader (a: walker) */
  GS_EV_FLOOD,    /* water reached a tile that was dry land a moment ago (x, z) */
} gs_evkind;

typedef struct gs_event { uint8_t kind; int16_t x, z; int32_t a, b, c; } gs_event;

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
  gs_walker wk[GS_MAX_WALKERS];
  gs_settle st[GS_MAX_SETTLE];
  int nwk, nst;                 /* high-water marks of the arrays */
  int alive_walkers, free_hint;
  uint32_t next_id;
  /* the god */
  float mana[GS_FACTIONS];
  gs_mode mode[GS_FACTIONS];
  bool flag_set[GS_FACTIONS];
  int16_t flag_x[GS_FACTIONS], flag_z[GS_FACTIONS]; /* the flag's tile */
  int32_t leader[GS_FACTIONS];  /* walker index or -1 */
  uint16_t flag_dist[GS_W][GS_W]; /* steps to the player's flag over dry land (0xffff unreachable) */
  bool flag_field_dirty;
  /* counts (refreshed every tick) */
  int pop[GS_FACTIONS], walkers[GS_FACTIONS], settles[GS_FACTIONS], tiers[GS_FACTIONS][GS_TIERS + 1];
  int battles, shaped_points, settled_total, released_total, drowned_total, fallen_total, tier_ups;
  /* change tracking for the view: the land and the water by chunk */
  uint32_t land_ver, water_ver, settle_ver;
  uint8_t land_dirty[GS_CHUNKS][GS_CHUNKS], water_dirty[GS_CHUNKS][GS_CHUNKS];
  bool claims_dirty;
  gs_event ev[GS_MAX_EV];
  int nev;
} gs_world;

void gs_new(gs_world *g, uint32_t seed);
void gs_tick(gs_world *g);
/* raise (dir +1) or lower (-1) one lattice point for a faction, spending mana: the points moved (the hill or pit
 * round it included), 0 when it cannot move (at the top or bottom, the world's rim), -1 for want of mana */
int gs_shape(gs_world *g, int faction, int px, int pz, int dir);
/* what shaping a point would cost (the points it would move) */
int gs_shape_cost(const gs_world *g, int px, int pz, int dir);
void gs_set_mode(gs_world *g, int faction, gs_mode m);
void gs_set_flag(gs_world *g, int faction, int tx, int tz);
/* the ground of a tile (the mean of its corners, levels), and whether it is flat (four equal corners) and dry */
float gs_ground(const gs_world *g, int tx, int tz);
bool gs_flat(const gs_world *g, int tx, int tz);
bool gs_dry(const gs_world *g, int tx, int tz);
/* how many fields a settlement on this tile would have now, and the tier that gives (0: it cannot settle here) */
int gs_site(const gs_world *g, int tx, int tz, int faction, int *fields);
int gs_tier_of(int fields);
int gs_capacity(int tier);
uint32_t gs_hash(const gs_world *g);
/* debug: shape the land directly (no mana, no cascade checks beyond the slope rule) */
void gs_set_height(gs_world *g, int px, int pz, int h);
int gs_spawn_walker(gs_world *g, int faction, float x, float z, int str);
int gs_found(gs_world *g, int faction, int tx, int tz, int pop);

extern const char *const GS_TIER_NAME[GS_TIERS + 1];
extern const char *const GS_MODE_NAME[GS_MODE_COUNT];
#endif
