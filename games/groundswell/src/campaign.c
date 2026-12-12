/* The campaign (campaign.h). */
#include <math.h>

#include "campaign.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/prompt.h"
#include "cartwheel/shell.h"
#include "view.h"

/* ── the families ────────────────────────────────────────────────────── */
static const char *const FAMILY[GC_FAMILIES] = { "Wren", "Alder", "Pike", "Hollis", "Tolliver", "Fairweather" };
enum { FOLK = 16 }; /* names a family */
static const char *const NAME[GC_FAMILIES][FOLK] = {
  { "Old Bram", "Nell", "Joss", "little Tib", "Ada", "Robin", "May", "Corin", "Tansy", "Ned", "Ivy", "Will", "Bess", "Hal", "Rose", "Sam" },
  { "Grandmother Alder", "Tom", "Wyn", "little Fern", "Jack", "Linnet", "Perry", "Dora", "Finn", "Maud", "Ash", "Cecily", "Rafe", "Hazel", "Jem", "Posy" },
  { "Old Garrick", "Sal", "Davy", "little Moss", "Peg", "Col", "Merry", "Brand", "Kit", "Effie", "Rory", "Tess", "Gil", "Marn", "Dell", "Bea" },
  { "Old Mother Hollis", "Simon", "Lark", "little Pip", "Giles", "Wilma", "Toby", "Agnes", "Reed", "Hettie", "Miles", "Clover", "Ralph", "Ruth", "Otto", "Minna" },
  { "Old Tolliver", "Jane", "Abel", "little Dot", "Ezra", "Nan", "Luke", "Sorrel", "Barney", "Alys", "Humphrey", "Kate", "Noll", "Edie", "Gwen", "Jonty" },
  { "Captain Fairweather", "Elsie", "Martin", "little Juno", "Hugh", "Pearl", "Colm", "Sandy", "Anchor Bill", "Coral", "Tide", "Marina", "Drew", "Shelly", "Gale", "Skip" },
};
static const char *many(int f) { /* "The Wrens" */
  static char b[4][40];
  static int k;
  k = (k + 1) & 3;
  size_t l = strlen(FAMILY[f]);
  snprintf(b[k], sizeof b[k], FAMILY[f][l - 1] == 's' ? "The %ses" : "The %ss", FAMILY[f]);
  return b[k];
}
/* somebody by their full name; an old one's is the whole of it */
static const char *who(int f, int n, bool cap) {
  static char b[4][48];
  static int k;
  k = (k + 1) & 3;
  if (n == 0) snprintf(b[k], sizeof b[k], "%s", NAME[f][0]);
  else snprintf(b[k], sizeof b[k], "%s %s", NAME[f][n % FOLK], FAMILY[f]);
  if (n == 0 && !strstr(b[k], FAMILY[f])) snprintf(b[k], sizeof b[k], "%s %s", NAME[f][0], FAMILY[f]);
  if (cap && b[k][0] >= 'a' && b[k][0] <= 'z') b[k][0] = (char)(b[k][0] - 32);
  return b[k];
}
static int living(uint16_t m) { int n = 0; while (m) n += m & 1, m >>= 1; return n; }

enum { HOW_RAID, HOW_WATER, HOW_QUAKE, HOW_BOG, HOW_FIRE, HOW_HILL, HOWS };
/* a world's rival by name ("Hask"), or NULL: it has none */
static const char *foe(int w) {
  static char b[32];
  snprintf(b, sizeof b, "%.*s", (int)strcspn(GW[w].foe, ","), GW[w].foe);
  return strstr(b, "no name") ? NULL : b;
}
static bool same_foe(int a, int b) { return !strncmp(GW[a].foe, GW[b].foe, strcspn(GW[a].foe, ",")); }

/* what is said of a world when it is won and nobody was lost */
static const char *const AFTER[GW_WORLDS] = {
  "That night they slept on land, and dreamed it was still moving.",
  "The children count the islands every morning, in case one has gone.",
  "Someone is building a wall by the river. Someone else is growing roses on it.",
  "They walked all the way round it, came back to where they began, and laughed.",
  "The road is quiet now. They have sown it with barley.",
  "They sing in two parts, and leave the second part for the far cliff.",
  "They left one tree standing in the square. It has a name.",
  "The first baby of the winter is called Snow. So are the next two.",
  "There was a nursery, high up in the citadel, with birds painted on the ceiling.",
  "They took down the lamps from the reeds. Nobody needs to be shown the way home.",
  "The sword hangs over a hearth. Nobody has asked to take it down.",
  "The ground is warm there. The children will not play on it.",
  "For days the little boats came in, still tied to their doors.",
  "There is only one light on the water now. It is ours.",
  "They set a lamp on the lake for each of theirs, too. It seemed right.",
  "When the snow went, there were two sets of footprints under it, side by side.",
  "It rained. They stood out in it until dark.",
  "The two roads have one name now. Nobody remembers who chose it.",
  "From the top of the tallest tree you can see it. There is smoke.",
  "Nobody cheered.",
};
/* of a world lost: by what took most of their homes; or by the hill, when hardly any were taken */
static const char *const LOST_TO[HOWS][2] = {
  { "They came in at every door at once. Most people got as far as the boats.", "There are strangers' lamps in the windows now. You can see them from here." },
  { "The low houses went first. From the hill you could see the roofs, then not.", "They pulled people into the boats through the upstairs windows." },
  { "There was a street there in the morning. By noon there were two halves of it.", "They left by the far side. Nobody could get across to fetch anything." },
  { "Nobody could find the path again. They had only just learned it.", "It took the houses slowly. There was time to carry out the chairs." },
  { "You could see the smoke from the boats until well after dark.", "Somebody saved the seed corn. Nobody saved anything else." },
  { "They could see from the bottom of the hill how many there were at the top.", "They were too few on the hill. They had known it going up." },
};
/* the same, as they come back to try again */
static const char *const AGAIN[HOWS] = {
  "Last time nobody saw them coming. There is a watch tonight.",
  "Last time the sea came in. They are asking for higher ground.",
  "Last time the ground opened. They tread more softly now.",
  "Last time it was the bog. They have all learned how to drain one.",
  "Last time it was the fire. There is a bucket by every door.",
  "Last time they were too few on the hill. They mean to be more.",
};
/* how a family's home was lost, as it happens: theirs, and (a raid's) whose people */
static const char *const FELL[HOW_HILL] = { "%s took %s home.", "The water took %s home.", "The ground opened under %s home.", "The bog took %s home.", "Fire took %s home." };
static const char *const LOST[5] = {
  "The boats put out in the dark. There was room for everyone who came.",
  "Somebody carried their front door down to the boat. Nobody asked why.",
  "They kept the lamps lit until the island was out of sight.",
  "The children were told it was a game, and not one of them believed it.",
  "They will remember the way back.",
};
static const char *const DIED[5] = {
  "%s stood in the doorway so that the others could run.",
  "%s put the children up on the roof, and went back down for the dog.",
  "%s held up the beam until everyone else was out.",
  "%s knew the path, and went first.",
  "%s went back in for the neighbours.",
};

/* ── the voyage ──────────────────────────────────────────────────────── */
static gc_save SAVED, *const S = &SAVED;
static void *BLOCK;
static struct {
  int world, map;
  /* this world's */
  int home[GC_FAMILIES];   /* the settlement each lives in, or -1 */
  int32_t born[GC_FAMILIES];
  int taken[GC_FAMILIES];  /* the home of theirs the rival has, or -1 */
  int by[HOWS];            /* their people's homes lost here, by what */
  int stood;               /* the homes they have */
  bool fought;             /* the last battle came */
  bool answered;
  bool fell[GC_FAMILIES];  /* it lost one here */
  gc_stone dead[GC_FAMILIES];
  int ndead, nborn, child_f, child_n;
  char said[128];
  bool say;
  const char *line;        /* the panel's */
  char line_b[160], line_c[160], open[160]; /* (and what is said as a world begins) */
  bool won, over, end_due;
  float stone[GC_STONES][2];
  int nstone, first_stone, fresh;
  int page;
  float page_t, card;
} C = { .world = -1 };

void gc_keep(void) { memcpy(BLOCK, S, sizeof *S); }
void gc_init(void *block) {
  gc_save *s = S;
  BLOCK = block;
  memcpy(s, block, sizeof *s);
  if (!s->begun) {
    memset(s, 0, sizeof *s);
    s->begun = 1;
    for (int f = 0; f < GC_FAMILIES; f++) s->alive[f] = 15, s->next[f] = 4;
  }
  C.map = s->at < GW_WORLDS ? s->at : 0;
}
int gc_world(void) { return C.world; }
bool gc_open(int w) { return w == 0 || (w > 0 && w < GW_WORLDS && (S->won[w] || S->won[w - 1])); }
void gc_none(void) { C.world = -1; }
void gc_grieve(int n) {
  for (int i = 0; i < n && S->nstones < GC_STONES; i++) {
    int f = i % GC_FAMILIES, p = i / GC_FAMILIES;
    S->alive[f] &= (uint16_t)~(1u << p);
    S->stone[S->nstones++] = (gc_stone){ (uint8_t)f, (uint8_t)p, (uint8_t)(i % 5), (uint8_t)(i % 5) };
  }
}
void gc_unlock(int n) {
  for (int i = 0; i < GW_WORLDS; i++) S->won[i] = i < n ? (S->won[i] ? S->won[i] : 1) : 0;
  C.map = n < GW_WORLDS ? n : GW_WORLDS - 1, S->at = (uint8_t)C.map;
}

/* the last of the stones that the rival of a world put there, in a world before it: its place, or -1 */
static int avenge(int w) {
  for (int i = S->nstones - 1; i >= 0; i--)
    if (S->stone[i].world < w && same_foe(S->stone[i].world, w)) return i;
  return -1;
}
/* ── a world ─────────────────────────────────────────────────────────── */
void gc_begin(gs_world *g, gs_god *rival, int w) {
  gw_make(g, w);
  gw_rival(rival, g, w);
  C.world = C.map = w;
  S->at = (uint8_t)w;
  for (int f = 0; f < GC_FAMILIES; f++) C.home[f] = C.taken[f] = -1, C.fell[f] = false;
  memset(C.by, 0, sizeof C.by), C.answered = C.fought = false, C.line_c[0] = 0;
  C.ndead = C.nborn = 0, C.say = C.over = C.won = C.end_due = false, C.line = NULL, C.card = 0;
  for (int i = 0, f = 0; i < g->nst && f < GC_FAMILIES; i++)
    if (g->st[i].alive && g->st[i].faction == 0) C.home[f] = i, C.born[f] = g->st[i].born, f++;
  /* the stones they brought: in rows on the nearest level ground by the first home. The last ones first */
  int n = S->nstones < 12 ? S->nstones : 12, sx = g->start_x[0], sz = g->start_z[0];
  C.nstone = 0, C.first_stone = S->nstones - n, C.fresh = 0;
  for (int r = 2; r <= 7 && C.nstone < n; r++)
    for (int q = 0; q < 8 * r && C.nstone < n; q++) {
      int side = q / (2 * r), k = q % (2 * r) - r, x = sx + (side == 0 ? r : side == 1 ? -r : k), z = sz + (side == 2 ? r : side == 3 ? -r : k);
      if (x < 3 || z < 3 || x > GS_W - 4 || z > GS_W - 4 || !gs_flat(g, x, z) || g->occ[z][x] || g->wood[z][x] || !gs_dry(g, x, z)) continue;
      for (int c = 0; c < 2 && C.nstone < n; c++) C.stone[C.nstone][0] = (float)x + 0.28f + 0.45f * (float)c, C.stone[C.nstone][1] = (float)z + 0.72f - 0.45f * (float)c, C.nstone++;
    }
  for (int i = 0; i < C.nstone; i++)
    if (S->stone[S->nstones - 1 - i].world == w - 1) C.fresh++;
  /* what has happened, as they come ashore: the last try here, the stones just carried, or whose rival this is */
  int by = avenge(w), carried = 0;
  for (int i = 0; i < S->nstones; i++) carried += S->stone[i].world == w - 1;
  C.open[0] = 0;
  if (S->won[w]) return;
  if (S->why[w]) snprintf(C.open, sizeof C.open, "%s", AGAIN[(S->why[w] - 1) % HOWS]);
  else if (carried == 1) snprintf(C.open, sizeof C.open, "The first thing ashore is a stone for %s.", who(S->stone[S->nstones - 1].family, S->stone[S->nstones - 1].who, false));
  else if (carried) snprintf(C.open, sizeof C.open, "The first things ashore are the stones. There are %d new ones.", carried);
  else if (by >= 0 && foe(w)) snprintf(C.open, sizeof C.open, "%s again. Nobody has forgotten %s.", foe(w), who(S->stone[by].family, S->stone[by].who, false));
}
int gc_stones(const gs_world *g, float (*xz)[2], int most, int *fresh) {
  (void)g;
  int n = C.world < 0 ? 0 : C.nstone < most ? C.nstone : most;
  for (int i = 0; i < n; i++) xz[i][0] = C.stone[i][0], xz[i][1] = C.stone[i][1];
  *fresh = C.fresh;
  return n;
}
void gc_stone_move(int i, float x, float z) {
  if (i >= 0 && i < C.nstone) C.stone[i][0] = x, C.stone[i][1] = z;
}
const char *gc_stone_at(float x, float z, const char **second) {
  static char b[96], b2[96];
  if (C.world < 0) return NULL;
  for (int i = 0; i < C.nstone; i++) {
    float dx = C.stone[i][0] - x, dz = C.stone[i][1] - z;
    if (dx * dx + dz * dz > 0.12f) continue;
    const gc_stone *t = &S->stone[S->nstones - 1 - i];
    snprintf(b, sizeof b, "For %s", who(t->family, t->who, false));
    snprintf(b2, sizeof b2, "who stayed behind on %s", GW[t->world].name);
    *second = b2;
    return b;
  }
  return NULL;
}
const char *gc_home(const gs_world *g, int i) {
  if (C.world < 0 || i < 0 || g->st[i].faction) return NULL;
  for (int f = 0; f < GC_FAMILIES; f++)
    if (C.home[f] == i && g->st[i].alive && g->st[i].born == C.born[f]) return many(f);
  return NULL;
}
static void fallen(const gs_world *g, int f, int how) {
  char b[96];
  C.home[f] = -1;
  if (how < 0) snprintf(b, sizeof b, "%s have lost their home.", many(f));
  else {
    char theirs[48], raid[48];
    snprintf(theirs, sizeof theirs, "t%s'", many(f) + 1);
    if (foe(C.world)) snprintf(raid, sizeof raid, "%s's people", foe(C.world));
    else snprintf(raid, sizeof raid, "Strangers");
    if (how == HOW_RAID) snprintf(b, sizeof b, FELL[0], raid, theirs);
    else snprintf(b, sizeof b, FELL[how], theirs);
  }
  if (how < 0 || C.fell[f] || living(S->alive[f]) < 2) {
    snprintf(C.said, sizeof C.said, "%s", b), C.say = true;
    return;
  }
  /* one of them does not get out: any but, if it can be helped, a child */
  int pick = -1;
  for (int k = 0; k < 40 && pick < 0; k++) {
    int n = (int)((g->seed * 31 + g->tick * 7 + (uint32_t)(f * 13 + k * 5)) % FOLK);
    if ((S->alive[f] >> n & 1) && (n != 3 || k > 20)) pick = n;
  }
  if (pick < 0) return;
  C.fell[f] = true;
  C.dead[C.ndead++] = (gc_stone){ (uint8_t)f, (uint8_t)pick, (uint8_t)C.world, (uint8_t)how };
  snprintf(C.said, sizeof C.said, "%s %s did not get out.", b, who(f, pick, true)), C.say = true;
}
void gc_tick(const gs_world *g) {
  if (C.world < 0 || C.over) return;
  if (g->phase < GS_CLASH) C.stood = g->settles[0];
  else if (g->phase == GS_CLASH) C.fought = true;
  for (int i = 0; i < g->nev; i++) {
    const gs_event *e = &g->ev[i];
    if (e->kind == GS_EV_SETTLE && e->b == 0) {
      for (int f = 0; f < GC_FAMILIES; f++)
        if (C.home[f] < 0) { C.home[f] = e->a, C.born[f] = g->st[e->a].born; break; }
    } else if (e->kind == GS_EV_TAKEN && e->b == 0 && g->phase < GS_CLASH) {
      /* a home of theirs taken back; or the first of the rival's, after somebody was lost */
      int f = 0;
      while (f < GC_FAMILIES && C.taken[f] != e->a) f++;
      if (f < GC_FAMILIES) {
        C.taken[f] = -1;
        if (C.home[f] < 0) C.home[f] = e->a, C.born[f] = g->st[e->a].born;
        snprintf(C.said, sizeof C.said, "%s have their home back.", many(f)), C.say = true;
      } else if (C.ndead && !C.answered) {
        snprintf(C.said, sizeof C.said, "You have taken one of %s%s homes. Somebody says %s's name.", foe(C.world) ? foe(C.world) : "their", foe(C.world) ? "'s" : "", NAME[C.dead[0].family][C.dead[0].who]), C.say = true;
        C.answered = true;
      }
    } else if ((e->kind == GS_EV_RUIN || e->kind == GS_EV_TAKEN) && e->c == 0 && g->phase < GS_CLASH) {
      if (e->kind == GS_EV_TAKEN) C.by[HOW_RAID]++;
      else if (e->b > 0 && e->b < HOW_HILL) C.by[e->b]++;
      for (int f = 0; f < GC_FAMILIES; f++)
        if (C.home[f] == e->a) { C.taken[f] = e->kind == GS_EV_TAKEN ? e->a : -1, fallen(g, f, e->kind == GS_EV_TAKEN ? HOW_RAID : e->b == 0 ? -1 : e->b); break; }
    }
  }
}
const char *gc_said(void) {
  if (!C.say) return NULL;
  C.say = false;
  return C.said;
}
void gc_over(const gs_world *g) {
  int w = C.world;
  if (w < 0 || C.over) return;
  C.over = true, C.won = g->winner == 0;
  C.nborn = 0;
  if (!C.won) {
    if (S->lost[w] < 255) S->lost[w]++;
    int most = 0, all = 0;
    for (int k = 0; k < HOW_HILL; k++) most = C.by[k] > C.by[most] ? k : most, all += C.by[k];
    if (g->pop[1] > 0 && C.fought && C.by[most] * 4 < 3 * C.stood) most = HOW_HILL; /* (most of their homes stood: it was lost on the hill) */
    S->why[w] = (uint8_t)(all || most == HOW_HILL ? 1 + most : 0);
    C.line = !all && most != HOW_HILL ? LOST[(S->lost[w] + w) % 5] : LOST_TO[most][S->lost[w] & 1];
    if (C.ndead) snprintf(C.line_c, sizeof C.line_c, "%s would not leave without %s.", many(C.dead[0].family), who(C.dead[0].family, C.dead[0].who, false));
    return;
  }
  bool first = !S->won[w];
  int s = (int)(g->tick / GS_TPS);
  if (S->won[w] < 255) S->won[w]++;
  if (first || s < S->best[w]) S->best[w] = (uint16_t)s;
  S->lived[w] = (uint16_t)(g->pop[0] > 65535 ? 65535 : g->pop[0]);
  C.end_due = first && w == GW_WORLDS - 1;
  C.line = AFTER[w];
  S->why[w] = 0;
  int by = first ? avenge(w) : -1;
  if (by >= 0 && foe(w)) snprintf(C.line_c, sizeof C.line_c, "Nobody said so, but this was for %s.", who(S->stone[by].family, S->stone[by].who, false));
  if (!first) return; /* (what it cost, it cost the first time) */
  for (int i = 0; i < C.ndead; i++) {
    gc_stone d = C.dead[i];
    S->alive[d.family] &= (uint16_t)~(1u << d.who);
    if (S->nstones < GC_STONES) S->stone[S->nstones++] = d;
  }
  if (C.ndead) snprintf(C.line_b, sizeof C.line_b, DIED[C.dead[0].how % 5], who(C.dead[0].family, C.dead[0].who, true)), C.line = C.line_b;
  /* a child, to a family whose home stood */
  for (int k = 0; k < GC_FAMILIES && !C.nborn; k++) {
    int f = (w + k) % GC_FAMILIES;
    if (C.home[f] < 0 || C.fell[f] || S->next[f] >= FOLK || living(S->alive[f]) >= 7) continue;
    C.child_f = f, C.child_n = S->next[f], C.nborn = 1;
    S->alive[f] |= (uint16_t)(1u << S->next[f]), S->next[f]++;
  }
  if (w + 1 < GW_WORLDS) C.map = w + 1, S->at = (uint8_t)C.map;
}

/* ── drawing ─────────────────────────────────────────────────────────── */
static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color INK = { 0.97f, 0.95f, 0.90f, 1 }, QUIET = { 0.74f, 0.75f, 0.77f, 1 }, GOLD = { 1.0f, 0.80f, 0.35f, 1 }, BLUE = { 0.45f, 0.68f, 1.0f, 1 }, RED = { 1.0f, 0.45f, 0.35f, 1 };
static cw_color fade(cw_color c, float a) { return rgba(c.r, c.g, c.b, c.a * a); }
static float text(cw_font f, const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .shadow_color = rgba(0, 0, 0, 0.75f * c.a), .shadow_offset = cw_v2(0, size * 0.04f), .shadow_softness = size * 0.06f };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  if (al == CW_ALIGN_CENTER) x -= m.width * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= m.width;
  cw_r2d_text(f, s, cw_v2(x, y), &st);
  return m.width;
}
/* a line in the middle of a panel: one too long for it goes on two, at the end of a sentence, or is set smaller. What it took, downward */
static float lines(cw_font f, const char *s, float y, float size, float most, cw_color c) {
  const char *stop = strstr(s, ". ");
  float w = cw_font_measure(f, s, &(cw_text_style){ .size = size }).width;
  if (!stop && w > most) size *= most / w;
  if (!stop || w <= most) { text(f, s, 960, y, size, c, CW_ALIGN_CENTER); return size * 1.4f; }
  char b[160];
  snprintf(b, sizeof b, "%.*s", (int)(stop - s) + 1, s);
  text(f, b, 960, y, size, c, CW_ALIGN_CENTER), text(f, stop + 2, 960, y + size * 1.25f, size, c, CW_ALIGN_CENTER);
  return size * 2.65f;
}
static void panel(float x, float y, float w, float h, float r) {
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), r, 0, rgba(0.05f, 0.06f, 0.09f, 0.78f));
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, h), r, 1.5f, 0, rgba(1, 0.92f, 0.75f, 0.16f));
}
static void house(cw_vec2 c, float s, cw_color k) {
  cw_r2d_rect(cw_rect_make(c.x - s * 0.32f, c.y - s * 0.05f, s * 0.64f, s * 0.42f), k);
  cw_vec2 roof[3] = { { c.x - s * 0.44f, c.y - s * 0.05f }, { c.x, c.y - s * 0.42f }, { c.x + s * 0.44f, c.y - s * 0.05f } };
  cw_r2d_polygon(roof, 3, k);
}
static void stone(cw_vec2 c, float s, cw_color k) { /* a small round-topped stone */
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.26f, c.y - s * 0.42f, s * 0.52f, s * 0.70f), s * 0.24f, 0, k);
  cw_r2d_rect(cw_rect_make(c.x - s * 0.26f, c.y - s * 0.05f, s * 0.52f, s * 0.40f), k);
}
static void person(cw_vec2 c, float s, cw_color k) {
  cw_r2d_circle(cw_v2(c.x, c.y - s * 0.28f), s * 0.15f, 0, k);
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.17f, c.y - s * 0.10f, s * 0.34f, s * 0.50f), s * 0.14f, 0, k);
}

void gc_names(const gs_world *g, cw_font sans, float x, float z) {
  if (C.world < 0) return;
  for (int f = 0; f < GC_FAMILIES; f++) {
    int i = C.home[f];
    if (i < 0 || !gc_home(g, i)) continue;
    const gs_settle *s = &g->st[i];
    float hx = (float)s->tx + 0.5f, hz = (float)s->tz + 0.5f, d = sqrtf((hx - x) * (hx - x) + (hz - z) * (hz - z)), a = fminf(1, (7.5f - d) * 0.5f), sx, sy;
    if (a <= 0 || !gv_project(hx, gv_ground(hx, hz) + gv_home(s, false) + 1.5f, hz, &sx, &sy) || sy < 150 || sy > 900) continue;
    const char *n = many(f);
    float w = cw_font_measure(sans, n, &(cw_text_style){ .size = 24 }).width + 30;
    cw_r2d_round_rect(cw_rect_make(sx - w * 0.5f, sy - 19, w, 38), 14, 0, rgba(0.05f, 0.07f, 0.13f, 0.62f * a));
    text(sans, n, sx, sy - 15, 24, fade(rgba(0.80f, 0.88f, 1.0f, 1), a), CW_ALIGN_CENTER);
  }
}

/* ── the map ─────────────────────────────────────────────────────────── */
void gc_map(gs_world *g) {
  uint8_t st[GW_WORLDS];
  for (int i = 0; i < GW_WORLDS; i++) st[i] = S->won[i] ? 2 : gc_open(i) ? 1 : 0;
  C.world = -1;
  gw_chart(g, st);
}
int gc_map_at(void) { return C.map; }
void gc_map_set(int w) { C.map = w; }
bool gc_map_move(int dx, int dy) {
  int best = -1;
  float bs = 1e9f;
  for (int i = 0; i < GW_WORLDS; i++) {
    if (i == C.map || !gc_open(i)) continue;
    float x = (float)(GW_AT[i][0] - GW_AT[C.map][0]), z = (float)(GW_AT[i][1] - GW_AT[C.map][1]);
    float a = (x - z) * 0.7071f, b = -(x + z) * 0.7071f, on = a * (float)dx + b * (float)-dy, off = fabsf(a * (float)dy) + fabsf(b * (float)dx);
    if (on < 6) continue;
    float sc = on + off * 1.6f;
    if (sc < bs) bs = sc, best = i;
  }
  if (best < 0) { /* nothing that way: along the road */
    int n = C.map + (dx > 0 || dy < 0 ? 1 : -1);
    if (n < 0 || n >= GW_WORLDS || !gc_open(n)) return false;
    best = n;
  }
  C.map = best;
  C.card = 0;
  return true;
}
static bool spot(float x, float z, float *sx, float *sy) { return gv_project(x, fmaxf(gv_ground(x, z), GS_SEA * 0.78f), z, sx, sy); }
void gc_map_draw(cw_font serif, cw_font sans, float dt) {
  char b[160];
  float sx, sy;
  C.card = fminf(1, C.card + dt * 3);
  static float t;
  t += dt;
  /* the sea road, as far as it is known */
  for (int i = 0; i + 1 < GW_WORLDS; i++) {
    bool known = gc_open(i + 1);
    for (int k = 1; k < 12; k++) {
      float u = (float)k / 12, x = (float)GW_AT[i][0] + (float)(GW_AT[i + 1][0] - GW_AT[i][0]) * u + 0.5f, z = (float)GW_AT[i][1] + (float)(GW_AT[i + 1][1] - GW_AT[i][1]) * u + 0.5f;
      if (gv_ground(x, z) > 0.2f || !spot(x, z, &sx, &sy) || sx < 0 || sx > 1920 || sy < 0 || sy > 1080) continue;
      cw_r2d_circle(cw_v2(sx, sy), known ? 4.5f : 3, 0, known ? rgba(1, 0.93f, 0.75f, 0.85f) : rgba(1, 1, 1, 0.28f));
    }
  }
  for (int i = 0; i < GW_WORLDS; i++) {
    float x = (float)GW_AT[i][0] + 0.5f, z = (float)GW_AT[i][1] + 0.5f;
    if (!gv_project(x + 8.5f, GS_SEA * 0.78f, z + 8.5f, &sx, &sy) || sx < -100 || sx > 2020 || sy < 60 || sy > 780 || (sx < 480 && sy < 360)) continue; /* (at the island's foot) */
    bool open = gc_open(i), won = S->won[i], on = i == C.map;
    if (!open) {
      cw_r2d_circle(cw_v2(sx, sy + 30), 20, 0, rgba(0.05f, 0.06f, 0.09f, 0.55f));
      snprintf(b, sizeof b, "%d", i + 1);
      text(sans, b, sx, sy + 17, 24, rgba(1, 1, 1, 0.5f), CW_ALIGN_CENTER);
      continue;
    }
    float size = on ? 38 : 26, w = cw_font_measure(serif, GW[i].name, &(cw_text_style){ .size = size }).width + (won ? 78 : 48);
    cw_r2d_round_rect(cw_rect_make(sx - w * 0.5f, sy, w, size + 22), 16, 0, rgba(0.05f, 0.06f, 0.09f, on ? 0.88f : 0.62f));
    if (on) cw_r2d_round_rect_lines(cw_rect_make(sx - w * 0.5f, sy, w, size + 22), 16, 3, 0, fade(GOLD, 0.75f + 0.25f * sinf(t * 2.6f)));
    if (won) house(cw_v2(sx - w * 0.5f + 34, sy + size * 0.5f + 11), size, BLUE);
    text(serif, GW[i].name, sx + (won ? 18 : 0), sy + 9, size, on ? GOLD : won ? INK : rgba(1, 0.86f, 0.7f, 1), CW_ALIGN_CENTER);
  }
  /* who is on the voyage */
  int people = 0, won = 0;
  for (int f = 0; f < GC_FAMILIES; f++) people += living(S->alive[f]);
  for (int i = 0; i < GW_WORLDS; i++) won += S->won[i] > 0;
  panel(24, 24, 430, 330, 20);
  text(serif, "The voyage", 50, 38, 44, GOLD, CW_ALIGN_LEFT);
  snprintf(b, sizeof b, won == 1 ? "%d people, one world" : won ? "%d people, %d worlds" : "%d people, looking for a home", people, won);
  text(sans, b, 50, 92, 24, QUIET, CW_ALIGN_LEFT);
  for (int f = 0; f < GC_FAMILIES; f++) {
    float y = 132 + (float)f * 35;
    text(sans, many(f) + 4, 50, y, 25, INK, CW_ALIGN_LEFT);
    int n = living(S->alive[f]), d = 0;
    for (int k = 0; k < S->nstones; k++) d += S->stone[k].family == f;
    float px = 218;
    for (int k = 0; k < n; k++, px += 24) person(cw_v2(px, y + 17), 34, BLUE);
    for (int k = 0; k < d && px < 440; k++, px += 22) stone(cw_v2(px, y + 17), 30, rgba(0.66f, 0.66f, 0.66f, 1));
  }
  /* the world under the cursor */
  const gw_world *w = &GW[C.map];
  float a = C.card;
  panel(360, 828, 1200, 228, 24);
  snprintf(b, sizeof b, "World %d of %d", C.map + 1, GW_WORLDS);
  text(sans, b, 392, 846, 22, fade(QUIET, a), CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "Rival: %.*s", (int)strcspn(w->foe, ","), w->foe);
  text(sans, b, 1528, 846, 24, fade(RED, a), CW_ALIGN_RIGHT);
  text(serif, w->name, 960, 838, 52, fade(GOLD, a), CW_ALIGN_CENTER);
  text(sans, w->story, 960, 904, 32, fade(INK, a), CW_ALIGN_CENTER);
  int here = 0;
  const char *name = "";
  for (int k = 0; k < S->nstones; k++)
    if (S->stone[k].world == C.map) here++, name = who(S->stone[k].family, S->stone[k].who, true);
  if (S->won[C.map]) {
    int s = S->best[C.map];
    if (here == 1) snprintf(b, sizeof b, "Home to %d of your people. %s is buried here.", S->lived[C.map], name);
    else if (here) snprintf(b, sizeof b, "Home to %d of your people. %d of the families are buried here.", S->lived[C.map], here);
    else snprintf(b, sizeof b, "Home to %d of your people. Won in %d:%02d.", S->lived[C.map], s / 60, s % 60);
    text(sans, b, 960, 950, 26, fade(BLUE, a), CW_ALIGN_CENTER);
  } else if (w->brings) text(sans, w->brings, 960, 950, 26, fade(QUIET, a), CW_ALIGN_CENTER);
  cw_prompt_text(sans, "{move_left|move_right|move_up|move_down} choose     {raise} go ashore     {bar} a single match", 0, cw_v2(960, 1000), 30, INK, CW_ALIGN_CENTER);
}

/* ── the panels ──────────────────────────────────────────────────────── */
void gc_panel(const gs_world *g, cw_font serif, cw_font sans, bool over) {
  char b[160];
  const gw_world *w = &GW[C.world];
  cw_r2d_rect(cw_rect_make(0, 0, 1920, 1080), rgba(0.02f, 0.02f, 0.04f, over ? 0.45f : 0.30f));
  if (!over) {
    panel(400, 270, 1120, 500, 28);
    snprintf(b, sizeof b, "World %d of %d", C.world + 1, GW_WORLDS);
    text(sans, b, 960, 294, 26, QUIET, CW_ALIGN_CENTER);
    text(serif, w->name, 960, 322, 92, GOLD, CW_ALIGN_CENTER);
    text(sans, C.open[0] ? C.open : w->story, 960, 436, 34, INK, CW_ALIGN_CENTER);
    cw_r2d_rect(cw_rect_make(760, 500, 400, 1.5f), rgba(1, 1, 1, 0.16f));
    text(sans, w->brings ? w->brings : w->foe, 960, 526, 30, w->brings ? INK : RED, CW_ALIGN_CENTER);
    if (w->powers >> GS_P_CALL & 1) snprintf(b, sizeof b, "Leave the rival no people, or grow the stronger and cast The Call: the last battle comes.");
    else if (w->tools) snprintf(b, sizeof b, "Leave the rival no people, or be the stronger when its god calls the last battle.");
    else snprintf(b, sizeof b, "Grow more people than the rival before its god calls the last battle.");
    text(sans, b, 960, 578, 28, QUIET, CW_ALIGN_CENTER);
    cw_prompt_text(sans, "{raise} begin     {lower} back to the map", 0, cw_v2(960, 668), 44, INK, CW_ALIGN_CENTER);
    return;
  }
  panel(380, 190, 1160, 690, 28);
  text(serif, C.won ? "The world is yours" : "Your people are gone", 960, 216, 88, C.won ? GOLD : RED, CW_ALIGN_CENTER);
  text(sans, w->name, 960, 318, 30, QUIET, CW_ALIGN_CENTER);
  if (C.won) snprintf(b, sizeof b, g->pop[0] == 1 ? "One of your people lived." : "%d of your people lived.", g->pop[0]);
  else snprintf(b, sizeof b, "The other people have the world to themselves.");
  text(sans, b, 960, 374, 38, INK, CW_ALIGN_CENTER);
  int s = (int)(g->tick / GS_TPS);
  snprintf(b, sizeof b, "%d:%02d     you took %d of its homes, it took %d of yours", s / 60, s % 60, g->taken_by[0], g->taken_by[1]);
  text(sans, b, 960, 432, 28, QUIET, CW_ALIGN_CENTER);
  cw_r2d_rect(cw_rect_make(760, 496, 400, 1.5f), rgba(1, 1, 1, 0.16f));
  float y = 524;
  if (C.line) y += lines(sans, C.line, y, 38, 1080, rgba(1, 0.92f, 0.78f, 1)) + 14;
  if (C.line_c[0]) text(sans, C.line_c, 960, y, 30, QUIET, CW_ALIGN_CENTER), y += 44;
  for (int i = 1; i < C.ndead && C.won && i < 3; i++, y += 40) {
    snprintf(b, sizeof b, DIED[C.dead[i].how % 5], who(C.dead[i].family, C.dead[i].who, true));
    text(sans, b, 960, y, 28, QUIET, CW_ALIGN_CENTER);
  }
  if (C.won && C.nborn) {
    snprintf(b, sizeof b, "%s have a new baby: %s.", many(C.child_f), NAME[C.child_f][C.child_n]);
    text(sans, b, 960, y, 28, BLUE, CW_ALIGN_CENTER);
  }
  cw_prompt_text(sans, C.won ? "{raise} sail on" : "{raise} try again     {lower} the map", 0, cw_v2(960, 796), 44, INK, CW_ALIGN_CENTER);
}

/* ── the end ─────────────────────────────────────────────────────────── */
static const char *const END[][2] = {
  { "Nobody cheered.", "It was their own hearths they had come back to, and somebody else's bread in the ovens." },
  { "Near dark, a girl came down to the shore with a lamp.", "She was about six. She had walked past all of the soldiers, to see who they were." },
  { "She had the Wrens' eyes.", "Not everyone had found a place in the boats, that night. There had only been four." },
  { "They had kept every grave. They had kept every name.", "They had put a lamp in the window every evening for all those years, in case." },
  { "So another place was laid at the table, and then another,", "and then they carried the tables out of doors, because there were so many." },
  { "Nobody asked the sky for land again.", "There was enough. There had always been enough." },
};
enum { END_N = (int)(sizeof END / sizeof END[0]) };
bool gc_end_due(void) { return C.end_due; }
void gc_end_begin(void) { C.end_due = false, C.page = 0, C.page_t = 0, S->ended = 1; }
bool gc_end_next(void) {
  if (C.page_t < 1.2f) return true; /* (a press too soon) */
  C.page++, C.page_t = 0;
  return C.page < END_N + 1;
}
void gc_end_draw(cw_font serif, cw_font sans, float dt) {
  C.page_t += dt;
  float a = fminf(1, C.page_t * 0.8f), a2 = fmaxf(0, fminf(1, (C.page_t - 1.3f) * 0.8f)), a3 = fmaxf(0, fminf(1, C.page_t - 2.6f));
  if (C.page < END_N) {
    cw_r2d_rect(cw_rect_make(0, 760, 1920, 320), rgba(0.02f, 0.02f, 0.04f, 0.66f));
    text(serif, END[C.page][0], 960, 800, 52, fade(GOLD, a), CW_ALIGN_CENTER);
    text(sans, END[C.page][1], 960, 884, 34, fade(INK, a2), CW_ALIGN_CENTER);
    if (a3 > 0) cw_prompt_text(sans, "{raise}", 0, cw_v2(960, 970), 44, fade(INK, a3), CW_ALIGN_CENTER);
    return;
  }
  char b[160];
  panel(460, 120, 1000, 840, 28);
  text(serif, "Home", 960, 150, 110, fade(GOLD, a), CW_ALIGN_CENTER);
  int people = 0;
  for (int f = 0; f < GC_FAMILIES; f++) {
    float y = 310 + (float)f * 78;
    text(serif, many(f), 540, y, 40, fade(INK, a2), CW_ALIGN_LEFT);
    int n = living(S->alive[f]), d = 0;
    people += n;
    for (int k = 0; k < S->nstones; k++) d += S->stone[k].family == f;
    float px = 930;
    for (int k = 0; k < n; k++, px += 36) person(cw_v2(px, y + 26), 52, fade(BLUE, a2));
    for (int k = 0; k < d && px < 1430; k++, px += 32) stone(cw_v2(px, y + 26), 44, rgba(0.66f, 0.66f, 0.66f, a2));
  }
  snprintf(b, sizeof b, S->nstones == 0 ? "Everyone who set out, and %d born on the way." : S->nstones == 1 ? "%d people, and one who is remembered." : "%d people, and %d who are remembered.", S->nstones ? people : people - 24, S->nstones);
  text(sans, b, 960, 800, 34, fade(INK, a2), CW_ALIGN_CENTER);
  if (a3 > 0) cw_prompt_text(sans, "{raise} the map", 0, cw_v2(960, 876), 44, fade(INK, a3), CW_ALIGN_CENTER);
}
