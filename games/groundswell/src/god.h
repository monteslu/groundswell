/* A god that is not the player: the rival, and the bots that stand in for a player in the tests. It plays by the
 * player's rules through the same calls (gs_shape, gs_set_mode, gs_set_flag), from the same mana; it is told nothing a
 * player cannot see and gets nothing for free. It has a hand, which must travel to the ground it shapes, and one
 * project at a time, which the game shows (intent). How good it is comes only from how fast the hand moves and works,
 * how long it rests between projects, how much it looks at before it picks one, and when it thinks of the sea and of
 * war (GOD in god.c):
 * The last battle comes only when a god casts The Call: a rival calls it when it is the stronger by a margin, and when a
 * match has gone on long with neither people able to finish the other.
 *   gentle   a slow hand, long rests, the nearest thing to do; crosses the sea late and rarely fights; calls late
 *   fair     a person's pace; crosses the sea in the middle of a match, fights when it is the stronger
 *   fierce   a quick hand that hardly rests and picks well; crosses early, gathers its people before it strikes
 *   newcomer the tests' player: the hints on the screen and nothing else (gs_god.hint)
 *   skilled  the tests' other player: a practised hand, that picks well, gathers its people and knows its powers */
#ifndef GS_GOD_H
#define GS_GOD_H
#include "sim.h"

typedef enum { GS_GENTLE, GS_FAIR, GS_FIERCE, GS_LEVELS, GS_NEWCOMER = GS_LEVELS, GS_SKILLED, GS_HANDS } gs_level;
extern const char *const GS_LEVEL_NAME[GS_LEVELS];
extern const char *const GS_LEVEL_SAYS[GS_LEVELS];

/* how a hand fights the last battle */
typedef struct gs_fight { int rest; /* ticks between two thoughts of the land (0: it does nothing) */ float high; /* how far above them it wants its people (levels) */ int levels; /* how far it raises the ground at a time */ bool flag; /* it plants the flag on the hill */ bool casts; } gs_fight;
typedef enum { GS_INTENT_REST, GS_INTENT_LEVEL, GS_INTENT_ROOM, GS_INTENT_BRIDGE, GS_INTENT_SAVE, GS_INTENT_RALLY, GS_INTENT_WAR, GS_INTENT_DEFEND, GS_INTENT_WATCH, GS_INTENT_POWER, GS_INTENTS } gs_intent;
extern const char *const GS_INTENT_SAYS[GS_INTENTS];

typedef struct gs_order {
  enum { GS_DO_NOTHING, GS_DO_SHAPE, GS_DO_MODE, GS_DO_FLAG, GS_DO_POWER } kind;
  int px, pz, dir; /* shape: the point, up or down */
  gs_mode mode;
  int fx, fz;      /* flag: the tile */
  int power;       /* a power, at (px, pz) */
} gs_order;

/* a hand's ways: its level's (god.c), which a world of the campaign may bend (worlds.c) */
typedef struct gs_manner {
  float speed;                  /* tiles a second */
  int press, rest, look;        /* ticks between two presses; ticks it rests after a project; places it looks at before it picks one */
  int bridge, war;              /* the seconds at which it thinks of the sea, and of war */
  float odds;                   /* how much stronger it wants to be */
  int fight, peace;             /* seconds it fights, and keeps the peace */
  bool rallies, grudge;         /* gathers its people first; makes no war on who has done it no harm */
  uint8_t has;                  /* its powers: which, */
  int from, gap, gather, thrift; /* from when (seconds), how long between, ticks its hand gathers one over the place, the share of its mana it puts by for one */
  int call_from, patience, grace; /* The Call: from when (seconds) it calls the last battle if it is the stronger, when it calls it whatever the odds (0: never), and how much longer it waits when it is well behind */
  float call_odds;              /* how much stronger it wants to be to call it */
  bool call_held;               /* a test's: it puts mana by for the Call as ever, but the test calls it (soak --share) */
} gs_manner;

typedef struct gs_god {
  gs_manner m;
  int f, level;
  float x, z, px, pz;  /* the hand (tile units), and a tick ago */
  int shaping;         /* +1, -1 while it works the land (fades over a few ticks) */
  int shaping_t;
  gs_intent intent;
  int hint, hint_power; /* newcomer: the hint on the screen (gs_hint), and the power it speaks of */
  uint32_t rng;
  int32_t rest_until, proj_t, think_t, bridge_t, war_t;
  int proj, tx, tz, r, h; /* the project: 0 none, 1 a home's ground, 2 new room, 3 the bridge */
  int war;             /* 0 peace, 1 rally, 2 fight */
  int want_mode, want_flag, fx, fz;
  int press;           /* ticks to its next press */
  int done, bridged;   /* projects finished, bridge steps */
  int pw, pw_want;     /* the power it is about to cast, or -1; the one it is putting mana by for, */
  int32_t want_t;      /* since when, */
  float want_m;        /* and what it began with */
  float pw_x, pw_z;    /* where */
  int32_t pw_t, pw_at; /* ticks its hand has gathered over the place; the second it thinks of one next */
  int32_t bt; int bx, bz, bdir, bh; /* the last battle: when it thinks of the land next; the point it is at */
  bool bflag;
  int32_t tried[GS_MAX_SETTLE]; /* the tick a home's ground was last worked */
} gs_god;

void gs_god_init(gs_god *d, const gs_world *g, int faction, gs_level level);
/* what it would do next, its hand at (hx, hz). false: nothing now */
bool gs_god_plan(gs_god *d, const gs_world *g, float hx, float hz, gs_order *o);
/* how far along the gathering of a power is, 0..1 (its hand over the place, for all to see) */
float gs_god_gathers(const gs_god *d);
/* a tick of its hand: plans, travels, does (after gs_tick) */
void gs_god_tick(gs_god *d, gs_world *g);

/* ── the hints: what a newcomer needs next, in the order the game teaches it ── */
typedef enum { GS_HINT_NONE, GS_HINT_SHAPE, GS_HINT_FLATTEN, GS_HINT_ROOM, GS_HINT_FLAG, GS_HINT_SETTLE, GS_HINT_BRIDGE, GS_HINT_FIGHT, GS_HINT_FEW, GS_HINT_OMEN, GS_HINT_CLASH, GS_HINT_POWER, GS_HINT_DRAIN, GS_HINT_SAVE, GS_HINT_CALL, GS_HINTS } gs_hint;
typedef struct gs_hints {
  int stage;
  int32_t t;         /* the tick the stage began */
  int32_t fight_t;   /* the tick the player went to war */
  int power;         /* GS_HINT_POWER: the one the player can now pay for; GS_HINT_SAVE: the one to save for */
  uint8_t taught;    /* a bit a power: already shown */
  int teach;         /* the one being shown once (power_t: since when); power is only what the hint says */
  int32_t power_t;   /* since when */
  int drain;         /* GS_HINT_DRAIN: the home */
} gs_hints;
gs_hint gs_hints_next(gs_hints *h, const gs_world *g);
#endif
