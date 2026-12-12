/* The campaign's worlds (worlds.h). */
#include "worlds.h"
#include "powers.h"
#include "sim_in.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define Q (1 << GS_P_QUAKE)
#define MI (1 << GS_P_MIRE)
#define CH (1 << GS_P_HERO)
#define FM (1 << GS_P_MOUNT)
#define TD (1 << GS_P_TIDE)
#define CL (1 << GS_P_CALL)
#define ALL (GW_FLAG | GW_MODES)


const gw_world GW[GW_WORLDS] = {
  { .name = "Landfall", .story = "Six families, four boats, and the first dry land in a month.", .brings = "Raise and lower the land. Your people settle where it is level.", .foe = "Drowse, an old god, slow to wake",
    .shape = GW_ISLES, .look = GW_COAST, .level = GS_GENTLE, .manner = GW_SLEEPER, .seed = 11, .mana = 160, .wood = 1 },
  { .name = "The Skerries", .story = "Little islands, like crumbs on a cloth. Somebody has to join them up.", .brings = "Raise land out of the sea, and your people will cross it.", .foe = "Drowse, an old god, slow to wake",
    .shape = GW_STONES, .look = GW_DUSK, .level = GS_GENTLE, .manner = GW_SLEEPER, .seed = 5, .homes = { 1, 0 }, .mana = 220, .pace = 1.2f, .wood = 0.8f },
  { .name = "Long Valley", .story = "The first place anyone has called ours out loud.", .brings = "The rally flag, and what your people should do: Settle, Gather, Fight.", .foe = "Orla, who tends her fields and waits",
    .shape = GW_VALLEY, .look = GW_HIGHLAND, .level = GS_GENTLE, .manner = GW_SLEEPER, .seed = 3, .tools = ALL, .mana = 160, .wood = 0.8f },
  { .name = "The Ring", .story = "The children say it is a wedding ring the sea was given.", .brings = "Two ways round. Choose which one to watch.", .foe = "Orla, who tends her fields and waits",
    .shape = GW_RING, .look = GW_WOODLAND, .level = GS_GENTLE, .manner = GW_FARMER, .seed = 9, .tools = ALL, .mana = 140, .wood = 1 },
  { .name = "Narrow Neck", .story = "One road in. We sleep with our boots on.", .brings = "Raiders come by the neck. Meet them there, or let the sea through it.", .foe = "Hask, a hungry god, who sends raiders",
    .shape = GW_NECK, .look = GW_AUTUMN, .level = GS_GENTLE, .manner = GW_RAIDER, .seed = 21, .tools = ALL, .homes = { 1, 0 }, .mana = 140, .pace = 1.5f, .wood = 1 },
  { .name = "Broken Cliffs", .story = "You can hear them sing on the next cliff over, at night.", .brings = "Hardly a level field. Every one is worth keeping.", .foe = "Hask, a hungry god, who sends raiders",
    .shape = GW_CLIFFS, .look = GW_HIGHLAND, .level = GS_GENTLE, .manner = GW_RAIDER, .seed = 14, .tools = ALL, .homes = { 3, 0 }, .mana = 160, .pace = 2.3f, .wood = 0.7f },
  { .name = "Deepwood", .story = "The trees were here first, and they mean to stay.", .brings = "Wild ground feeds nobody. Clear it with the Level tool.", .foe = "Orla, who tends her fields and waits",
    .shape = GW_WOODS, .look = GW_WOODLAND, .level = GS_FAIR, .manner = GW_FARMER, .seed = 8, .tools = ALL, .homes = { 2, 1 }, .mana = 180, .pace = 3.4f, .wood = 2 },
  { .name = "White Shore", .story = "Nobody had seen snow before. Nobody had been so cold, either.", .brings = "Short days, small islands, and raiders on all sides.", .foe = "Hask, a hungry god, who sends raiders",
    .shape = GW_STONES, .look = GW_SNOW, .level = GS_FAIR, .manner = GW_RAIDER, .seed = 31, .tools = ALL, .homes = { 2, 1 }, .mana = 180, .wood = 0.9f },
  { .name = "Table Rock", .story = "They built their city up there so that nobody could touch it.", .brings = "The Landbreak: it tears the ground open.", .foe = "Orla, high on her rock",
    .shape = GW_TABLE, .look = GW_DRY, .level = GS_FAIR, .manner = GW_FARMER, .seed = 17, .tools = ALL, .powers = Q, .homes = { 2, 2 }, .mana = 160, .pace = 1.07f, .wood = 0.35f },
  { .name = "Sallow Fen", .story = "Walk where the reeds are. Teach the little ones that first.", .brings = "The Mire: it swallows whoever walks in.", .foe = "Hask, a hungry god, who sends raiders",
    .shape = GW_FEN, .look = GW_MARSH, .level = GS_FAIR, .manner = GW_RAIDER, .seed = 12, .tools = ALL, .powers = Q | MI, .theirs = Q, .homes = { 1, 4 }, .mana = 320, .pace = 0.85f, .wood = 1 },
  { .name = "Hearthmoor", .story = "One of us has asked to carry the sword. One of us always does.", .brings = "The Champion: your leader goes out alone to burn their homes.", .foe = "Orla, who tends her fields and waits",
    .shape = GW_MOOR, .look = GW_AUTUMN, .level = GS_FAIR, .manner = GW_FARMER, .seed = 23, .tools = ALL, .powers = Q | MI | CH, .theirs = Q | MI, .homes = { 2, 4 }, .mana = 480, .pace = 0.5f, .wood = 0.8f },
  { .name = "The Kettle", .story = "Warm ground, and good soil. It smells of eggs.", .brings = "The Firemount: lava runs downhill, and they live at the bottom.", .foe = "Wrack, who saves everything for the storm",
    .shape = GW_BOWL, .look = GW_DUSK, .level = GS_FAIR, .manner = GW_FARMER, .seed = 6, .tools = ALL, .powers = Q | MI | CH | FM, .theirs = Q | MI, .homes = { 2, 4 }, .mana = 640, .pace = 0.6f, .wood = 0.8f },
  { .name = "Low Country", .story = "They keep their boats tied to their doors. We should have asked why.", .brings = "The Great Tide: the sea takes all the lowest land there is.", .foe = "Wrack, who saves everything for the storm",
    .shape = GW_FLATS, .look = GW_LOWLAND, .level = GS_FAIR, .manner = GW_FARMER, .seed = 19, .tools = ALL, .powers = Q | MI | CH | FM | TD, .theirs = Q | MI, .homes = { 5, 3 }, .mana = 960, .pace = 1.7f, .wood = 0.7f },
  { .name = "Far Lights", .story = "Their windows are the only other light in the world.", .brings = "The Call: the Groundswell comes when you say.", .foe = "Wrack, who saves everything for the storm",
    .shape = GW_FAR, .look = GW_NIGHT, .level = GS_FAIR, .manner = GW_FARMER, .seed = 27, .tools = ALL, .powers = Q | MI | CH | FM | TD | CL, .theirs = Q | MI, .homes = { 5, 0 }, .mana = 330, .pace = 2.2f, .wood = 0.8f },
  { .name = "Lantern Lakes", .story = "The Wrens set a lamp on the water for everyone we have lost.", .brings = NULL, .foe = "Vane, who forgets nothing",
    .shape = GW_LAKES, .look = GW_NIGHT, .level = GS_FAIR, .manner = GW_GRUDGE, .seed = 4, .tools = ALL, .powers = 0x3f, .theirs = Q | MI | CH, .homes = { 5, 0 }, .mana = 160, .pace = 1.21f, .wood = 0.9f },
  { .name = "Winter Wall", .story = "Two passes over the mountain, and smoke on the other side.", .brings = NULL, .foe = "Hask, hungrier in the snow",
    .shape = GW_SPINE, .look = GW_SNOW, .level = GS_FAIR, .manner = GW_RAIDER, .seed = 16, .tools = ALL, .powers = 0x3f, .theirs = Q | MI | CH, .homes = { 2, 3 }, .mana = 160, .pace = 0.68f, .wood = 0.8f },
  { .name = "The Dry Steps", .story = "It has not rained. The old ones tell the children what rain was.", .brings = NULL, .foe = "Wrack, who saves everything for the storm",
    .shape = GW_CLIFFS, .look = GW_DRY, .level = GS_FAIR, .manner = GW_STORM, .seed = 41, .tools = ALL, .powers = 0x3f, .theirs = Q | MI | CH, .homes = { 5, 1 }, .mana = 160, .pace = 4.9f, .wood = 0.3f },
  { .name = "Two Roads", .story = "We stopped counting leaves the year we started counting stones.", .brings = NULL, .foe = "Vane, who forgets nothing",
    .shape = GW_ROADS, .look = GW_AUTUMN, .level = GS_FAIR, .manner = GW_PLAIN, .seed = 33, .tools = ALL, .powers = 0x3f, .theirs = 0x3f, .homes = { 3, 2 }, .mana = 160, .pace = 0.72f, .wood = 1 },
  { .name = "The Last Wood", .story = "From the top of the tallest tree you can see the old country.", .brings = NULL, .foe = "Vane, who forgets nothing",
    .shape = GW_WOODS, .look = GW_DUSK, .level = GS_FAIR, .manner = GW_PLAIN, .seed = 52, .tools = ALL, .powers = 0x3f, .theirs = Q | MI | CH | FM, .homes = { 5, 1 }, .mana = 220, .pace = 1.9f, .wood = 1.5f },
  { .name = "The Old Country", .story = "The sea gave it back. But there is smoke from our chimneys.", .brings = NULL, .foe = "A god with no name",
    .shape = GW_OLD, .look = GW_COAST, .level = GS_FIERCE, .manner = GW_PLAIN, .seed = 77, .tools = ALL, .powers = 0x3f, .theirs = 0x3f, .homes = { 5, 2 }, .mana = 240, .pace = 2.1f, .wood = 1 },
};

/* ── the land ────────────────────────────────────────────────────────── */
static float hashf(uint32_t seed, int x, int z) {
  uint32_t h = seed ^ ((uint32_t)x * 73856093u) ^ ((uint32_t)z * 19349663u);
  h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
  return (float)(h & 0xffff) / 65535.0f;
}
static float vnoise(uint32_t seed, float x, float z) {
  int ix = (int)floorf(x), iz = (int)floorf(z);
  float fx = x - (float)ix, fz = z - (float)iz;
  fx = fx * fx * (3 - 2 * fx), fz = fz * fz * (3 - 2 * fz);
  float a = hashf(seed, ix, iz), b = hashf(seed, ix + 1, iz), c = hashf(seed, ix, iz + 1), d = hashf(seed, ix + 1, iz + 1);
  return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}
static float fbm(uint32_t seed, float x, float z) {
  float s = 0, amp = 0.5f, f = 1;
  for (int o = 0; o < 4; o++) s += amp * vnoise(seed + (uint32_t)o * 1013u, x * f, z * f), amp *= 0.5f, f *= 2.03f;
  return s;
}
/* (the same on both sides of the world, turned half round: neither people is dealt the better land) */
static float even(uint32_t seed, float u, float v, float k) { return (fbm(seed, 500 + u * k, 500 + v * k) + fbm(seed, 500 - u * k, 500 - v * k) - 1.0f) * 0.75f + 0.5f; }
static float odd(uint32_t seed, float u, float v, float k) { return fbm(seed, 500 + u * k, 500 + v * k) - fbm(seed, 500 - u * k, 500 - v * k); }
static float oval(float u, float v, float cx, float cz, float rx, float rz) {
  float a = (u - cx) / rx, b = (v - cz) / rz;
  return (1.0f - sqrtf(a * a + b * b)) * fminf(rx, rz);
}
static float clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

/* islands with the sea kept between any two of them: how far inside the nearest's shore */
static float isles(const float (*is)[3], int n, float u, float v, float gap) {
  float k1 = -99, k2 = -99;
  for (int i = 0; i < n * 2; i++) {
    const float *q = is[i / 2];
    float s = i & 1 ? -1.0f : 1.0f, k = oval(u, v, q[0] * s, q[1] * s, q[2], q[2]);
    if (q[0] == 0 && q[1] == 0 && (i & 1)) continue;
    if (k > k1) k2 = k1, k1 = k;
    else if (k > k2) k2 = k;
  }
  return fminf(k1, (k1 - k2) * 0.5f - gap);
}
static const float STONES[][3] = { { -72, 8, 23 }, { -40, -24, 17 }, { -38, 34, 16 }, { -4, -56, 17 }, { -78, -50, 18 }, { -72, 64, 17 }, { -44, -84, 17 }, { -34, 88, 16 }, { 0, 0, 13 }, { -18, 18, 10 } };

/* where the player's people land (from the world's middle; the rival's on the other side) */
static void landing(int shape, float *u, float *v) {
  *u = -64, *v = 0;
  if (shape == GW_STONES) *u = -72, *v = 8;
  if (shape == GW_RING) *u = -76;
  if (shape == GW_NECK || shape == GW_ROADS) *u = -56;
  if (shape == GW_FAR) *u = -80, *v = -66;
  if (shape == GW_FLATS) *u = -54;
  if (shape == GW_OLD) *u = -70, *v = 18;
}

/* a point's height, before it is made whole levels */
static float height(const gw_world *w, float u0, float v0) {
  uint32_t seed = w->seed * 7919u;
  float u = u0 + odd(seed ^ 0x99u, u0, v0, 0.05f) * 13.0f, v = v0 + odd(seed ^ 0xabu, u0, v0, 0.05f) * 13.0f;
  float n = even(seed, u0, v0, 0.04f), hills = even(seed ^ 0x5151u, u0, v0, 0.085f), rough = even(seed ^ 0x7177u, u0, v0, 0.3f);
  float in = -99, rug = 12, rise = 1, add = 0; /* how hilly, how high inland, and what the shape heaps on it */
  float lu, lv;
  landing(w->shape, &lu, &lv);
  float dl = sqrtf((u - lu) * (u - lu) + (v - lv) * (v - lv)), dr = sqrtf((u + lu) * (u + lu) + (v + lv) * (v + lv)), ds = fminf(dl, dr);
  switch (w->shape) {
  case GW_STONES: in = isles(STONES, (int)(sizeof STONES / sizeof STONES[0]), u, v, 2.6f), rug = 9, rise = 0.6f; break;
  case GW_VALLEY: {
    in = oval(u, v, 0, 0, 108, 78), rug = 9, rise = 0.25f;
    add = 8.0f * clamp01((fabsf(v) - 30.0f) / 26.0f);
    float r = fabsf(u - 12.0f * sinf(v * 0.05f)), ford = fminf(fabsf(v - 24), fabsf(v + 24));
    if (r < 9 && ford > 4) add = add * clamp01((r - 3) / 6) - 4.5f * clamp01((6.5f - r) / 3.5f);
    break;
  }
  case GW_RING: in = 20.0f - fabsf(sqrtf(u * u + v * v * 1.2f) - 78.0f), rug = 9, rise = 0.7f; break;
  case GW_NECK:
  case GW_ROADS: {
    in = fmaxf(oval(u, v, -62, 0, 42, w->shape == GW_ROADS ? 64 : 52), oval(u, v, 62, 0, 42, w->shape == GW_ROADS ? 64 : 52));
    float off = w->shape == GW_ROADS ? fminf(fabsf(v - 36 - 5 * sinf(u * 0.07f)), fabsf(v + 36 - 5 * sinf(u * 0.07f))) : fabsf(v - 6 * sinf(u * 0.08f));
    if (fabsf(u) < 40 && 3.8f - off > in) in = 3.8f - off, rug = 2;
    break;
  }
  case GW_CLIFFS: {
    in = oval(u, v, 0, 0, 104, 80), rug = 8, rise = 0.1f;
    float q = clamp01((n - 0.36f) * 3.6f) * 3.99f;
    add = floorf(q) * 3.0f;
    float rift = fabsf(even(seed ^ 0x4242u, u0, v0, 0.026f) - 0.5f);
    if (rift < 0.020f && ds > 14) in = fminf(in, (rift - 0.012f) * 300);
    break;
  }
  case GW_WOODS: in = oval(u, v, 0, 0, 108, 86), rug = 7, rise = 0.6f; break;
  case GW_TABLE:
    in = oval(u, v, 0, 0, 100, 70), rug = 15, rise = 0.8f;
    if (ds < 22) rug = 1.5f, add = 7.0f * clamp01((22 - ds) / 8);
    add += 5.0f * clamp01((15 - fminf(sqrtf(u * u + (v - 48) * (v - 48)), sqrtf(u * u + (v + 48) * (v + 48)))) / 6);
    break;
  case GW_FEN:
    in = oval(u, v, 0, 0, 112, 86), rug = 5, rise = 0.1f;
    if (hills < 0.46f && ds > 9) add = -2.6f;
    break;
  case GW_MOOR: in = oval(u, v, 0, 0, 106, 80), rug = 13, rise = 1; break;
  case GW_BOWL: {
    in = fmaxf(oval(u, v, -64, 0, 27, 29), oval(u, v, 62, 0, 44, 44)), rug = 9, rise = 0.5f;
    if (u < 0) break;
    float side = u < 0 ? 1.0f : -1.0f, gapv = fabsf(v * side - lv), toward = side * u - lu; /* the gap looks to the middle */
    if (ds < 46) rug = 8, rise = 0.2f, add = ds < 19 ? 0 : ds < 30 ? (ds - 19) * 0.65f : 7.2f - (ds - 30) * 0.45f;
    if (ds < 46 && toward > 0 && gapv < 8) add *= clamp01((gapv - 3) / 5);
    break;
  }
  case GW_FLATS: in = fmaxf(oval(u, v, -57, 0, 30, 36), oval(u, v, 56, 0, 31, 41)), rug = u < 0 ? 9 : 3, rise = u < 0 ? 0.8f : 0, add = u < 0 ? 1.2f : -1.1f; break;
  case GW_FAR: in = fmaxf(oval(u, v, -78, -64, 27, 27), oval(u, v, 78, 64, 46, 46)), rug = u < 0 ? 10 : 8; break;
  case GW_LAKES: {
    in = oval(u, v, 0, 0, 112, 88), rug = 8, rise = 0.6f;
    float lake = even(seed ^ 0x2222u, u0, v0, 0.036f);
    if (lake < 0.44f && ds > 13) add = -fminf(5.5f, (0.44f - lake) * 80);
    break;
  }
  case GW_SPINE: {
    in = oval(u, v, 0, 0, 114, 84), rug = 8, rise = 0.6f;
    float off = fabsf(u - 7 * sinf(v * 0.06f)), pass = fminf(fabsf(v - 32), fabsf(v + 32));
    add = fmaxf(0, 10.0f - off * 0.62f) * clamp01((pass - 3) / 7);
    break;
  }
  case GW_OLD: {
    in = oval(u, v, 0, 0, 108, 84), rug = 12, rise = 1;
    float r = fabsf(v - 16.0f * sinf(u * 0.04f));
    if (fabsf(u) < 92 && r < 8) add = -3.8f * clamp01((6 - r) / 3);
    break;
  }
  default: break;
  }
  if (in < 0) return fmaxf(-3, in * 0.55f + 0.3f);
  float land = clamp01(in / 12.0f), near = clamp01((ds - 3) / 5); /* (gentle where they land) */
  float hgt = 0.75f + land * 1.6f + land * rise * fmaxf(0, (n - 0.40f) * 10.0f) + (hills - 0.47f) * rug * (0.3f + 0.7f * land) * (0.4f + 0.6f * near) + (rough - 0.5f) * (rug > 4 ? 1.4f : 0.7f) + add * fminf(1, in / 5);
  if (in > 1.5f && (add > -0.5f || w->shape == GW_FLATS) && hgt < 0.7f) hgt = 0.7f;
  return hgt > 11 ? 11 : hgt;
}
static void set(gs_world *g, int x, int z, float hgt) {
  int h = (int)floorf(hgt + 0.5f);
  g->h[z][x] = (int8_t)(h < GS_HMIN ? GS_HMIN : h > 11 ? 11 : h);
}
static void pad(gs_world *g, int tx, int tz, int r, int h) {
  for (int z = tz - r; z <= tz + r + 1; z++)
    for (int x = tx - r; x <= tx + r + 1; x++)
      if (x > 1 && z > 1 && x < GS_P - 2 && z < GS_P - 2) g->h[z][x] = (int8_t)h;
}
static void rim(gs_world *g) {
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++) {
      int a = x < z ? x : z, b = GS_P - 1 - (x > z ? x : z), e = a < b ? a : b;
      if (e < 4 && g->h[z][x] > -2) g->h[z][x] = -2;
    }
}
/* nobody in it, and the land about to be laid */
static void clear(gs_world *g) {
  memset(g->wk, 0, sizeof g->wk), memset(g->st, 0, sizeof g->st), memset(g->occ, 0, sizeof g->occ), memset(g->claim, 0, sizeof g->claim);
  g->nwk = g->nst = g->alive_walkers = g->free_hint = g->settled_total = g->nev = 0;
}
/* the land is laid: its slopes, its still sea */
static void laid(gs_world *g) {
  rim(g);
  gs_enforce_slopes(g);
  for (int z = 0; z < GS_W; z++)
    for (int x = 0; x < GS_W; x++) g->wet_was[z][x] = g->w[z][x] >= GS_WET;
}
static void woods(gs_world *g, uint32_t seed, float share) {
  for (int z = 1; z < GS_W - 1; z++)
    for (int x = 1; x < GS_W - 1; x++) {
      int mx = x, mz = z;
      if (z * GS_W + x > (GS_W - 1 - z) * GS_W + (GS_W - 1 - x)) mx = GS_W - 1 - x, mz = GS_W - 1 - z;
      float thick = (vnoise(seed ^ 0xb00bu, (float)mx * 0.10f, (float)mz * 0.10f) > 0.47f ? 0.75f : 0.5f) * share;
      g->wood[z][x] = hashf(seed ^ 0x700du, mx, mz) < thick;
    }
}

/* the power a world is the first to have, or -1 */
int gw_brings(int i) {
  uint8_t now = GW[i].brings ? GW[i].powers & (uint8_t)~(i ? GW[i - 1].powers : 0) : 0;
  for (int q = GS_POWERS - 1; q >= 0; q--)
    if (now >> q & 1) return q;
  return -1;
}
void gw_make(gs_world *g, int i) {
  const gw_world *w = &GW[i];
  gs_new(g, w->seed);
  int sx[2], sz[2];
  if (w->shape != GW_ISLES) {
    clear(g);
    for (int z = 0; z < GS_P; z++)
      for (int x = 0; x < GS_P; x++) set(g, x, z, height(w, (float)x - GS_MID, (float)z - GS_MID));
    float u, v;
    landing(w->shape, &u, &v);
    for (int f = 0; f < GS_FACTIONS; f++) {
      float s = f ? -1.0f : 1.0f;
      sx[f] = GS_MID + (int)(u * s) - f, sz[f] = GS_MID + (int)(v * s) - f;
      if (w->shape == GW_FLATS && f) { /* (as low as the rest of it) */ }
    }
  } else
    for (int f = 0; f < GS_FACTIONS; f++) sx[f] = g->start_x[f], sz[f] = g->start_z[f];
  /* the ground of the homes they start with: the first, and the others about it */
  int hx[2][8], hz[2][8], n[2] = { 0 };
  if (w->shape != GW_ISLES || w->homes[0] || w->homes[1]) clear(g);
  for (int f = 0; f < GS_FACTIONS; f++) {
    int h = w->shape == GW_TABLE ? 8 : w->shape == GW_FLATS && f ? 1 : w->shape == GW_FEN ? 2 : 3;
    g->start_x[f] = (int16_t)sx[f], g->start_z[f] = (int16_t)sz[f];
    hx[f][0] = sx[f], hz[f][0] = sz[f], n[f] = 1;
    pad(g, sx[f], sz[f], w->homes[f] || w->shape != GW_ISLES ? 2 : 1, h);
    for (int k = 0; k < 12 && n[f] <= w->homes[f]; k++) {
      float a = (float)k * 1.0472f + (f ? 3.1416f : 0) + 0.4f, r = k < 6 ? 6.6f : 11.0f;
      int x = sx[f] + (int)lroundf(cosf(a) * r), z = sz[f] + (int)lroundf(sinf(a) * r);
      if (g->h[z][x] < 1 || g->h[z][x] > h + 4) continue;
      bool near = false;
      for (int q = 0; q < n[f]; q++) near = near || (abs(hx[f][q] - x) < GS_ROOM + 1 && abs(hz[f][q] - z) < GS_ROOM + 1);
      if (near) continue;
      pad(g, x, z, 1, g->h[z][x] < h ? g->h[z][x] : h);
      hx[f][n[f]] = x, hz[f][n[f]++] = z;
    }
  }
  woods(g, w->seed, w->wood);
  for (int f = 0; f < GS_FACTIONS; f++)
    for (int q = 0; q < n[f]; q++)
      for (int z = hz[f][q] - 2; z <= hz[f][q] + 2; z++)
        for (int x = hx[f][q] - 2; x <= hx[f][q] + 2; x++)
          if (q == 0 || (abs(x - hx[f][q]) < 2 && abs(z - hz[f][q]) < 2)) g->wood[z][x] = 0;
  laid(g);
  if (g->nst == 0)
    for (int f = 0; f < GS_FACTIONS; f++) {
      for (int q = 0; q < n[f]; q++) gs_found(g, f, hx[f][q], hz[f][q], q ? 3 : 4);
      for (int k = 0; k < 4; k++) gs_spawn_walker(g, f, (float)sx[f] - 0.5f + (float)(k % 2) * 2.0f, (float)sz[f] - 0.5f + (float)(k / 2) * 2.0f, 1);
    }
  g->nev = 0;
  g->tools = w->tools, g->allow[0] = w->powers, g->allow[1] = w->theirs | 1 << GS_P_CALL; /* (every rival can call the last battle: it comes no other way) */
  g->brings = (uint8_t)(gw_brings(i) + 1);
  g->mana[0] = (float)w->mana;
  gsi_begin(g);
}

void gw_rival(gs_god *d, const gs_world *g, int i) {
  const gw_world *w = &GW[i];
  gs_god_init(d, g, 1, (gs_level)w->level);
  gs_manner *m = &d->m;
  if (w->level == GS_FAIR) m->rest = 138; /* (a world's own pace is set against this) */
  /* its Call: a world is shorter than a match of its level, so it waits less long before it calls the last battle
   * whatever the odds; and the rival calls it in every world, whatever powers it has there */
  m->patience = w->level == GS_GENTLE ? 540 : w->level == GS_FAIR ? 640 : 780;
  m->call_from = m->call_from * 4 / 5, m->grace = 90;
  switch (w->manner) {
  case GW_SLEEPER: m->speed = 6, m->press = 34, m->rest = 620, m->look = 1, m->bridge = m->war = 1 << 24, m->odds = 9, m->call_odds = 99, m->patience = 330 + 90 * i, m->grace = 0; break; /* (it calls when it wakes, later in each of its worlds) */
  case GW_FARMER: m->bridge += 120, m->war += 180, m->odds += 0.3f, m->peace += 60, m->call_from += 120, m->call_odds += 0.2f; break;
  case GW_RAIDER: m->bridge = m->bridge * 2 / 3, m->war = m->war / 2, m->odds = 0.8f, m->fight = 35, m->peace = 75, m->rallies = false, m->call_from -= 60; break;
  case GW_STORM: m->from -= 60, m->gap = m->gap * 9 / 10, m->war += 60, m->thrift = 75; break;
  case GW_GRUDGE: m->grudge = true; break;
  default: break;
  }
  if (w->pace > 0) m->speed /= w->pace, m->press = (int)((float)m->press * w->pace), m->rest = (int)((float)m->rest * w->pace);
  d->rest_until = m->rest;
}

/* ── the map ─────────────────────────────────────────────────────────── */
/* a voyage, winding up the screen from its foot */
const int16_t GW_AT[GW_WORLDS][2] = { { 152, 209 }, { 169, 185 }, { 191, 175 }, { 209, 147 }, { 183, 130 }, { 161, 142 }, { 149, 165 }, { 123, 181 }, { 102, 157 }, { 115, 134 }, { 138, 123 }, { 157, 97 }, { 129, 75 }, { 117, 94 }, { 89, 109 }, { 74, 134 }, { 48, 101 }, { 68, 89 }, { 83, 63 }, { 99, 44 } };
void gw_chart(gs_world *g, const uint8_t *state) {
  gs_new(g, 1);
  clear(g);
  for (int z = 0; z < GS_P; z++)
    for (int x = 0; x < GS_P; x++) {
      float best = -99;
      int at = 0;
      float wx = (float)x + (fbm(71, (float)x * 0.11f, (float)z * 0.11f) - 0.47f) * 9.0f, wz = (float)z + (fbm(72, (float)x * 0.11f, (float)z * 0.11f) - 0.47f) * 9.0f;
      for (int i = 0; i < GW_WORLDS; i++) {
        float dx = wx - (float)GW_AT[i][0], dz = wz - (float)GW_AT[i][1], in = 9.0f + (float)(i * 7 % 3) - sqrtf(dx * dx + dz * dz);
        if (in > best) best = in, at = i;
      }
      uint8_t look = GW[at].look == GW_LOWLAND ? GW_MARSH : GW[at].look; /* (the low country's land is laid as a marsh's) */
      float top = look == GW_HIGHLAND || look == GW_SNOW ? 1.0f : look == GW_MARSH ? 0.15f : 0.55f;
      set(g, x, z, best < 0 ? fmaxf(-3, best * 0.6f + 0.3f) : 0.8f + best * top * 0.75f + (fbm(73, (float)x * 0.2f, (float)z * 0.2f) - 0.47f) * (look == GW_MARSH ? 2.0f : 5.0f));
    }
  for (int i = 0; i < GW_WORLDS; i++) pad(g, GW_AT[i][0], GW_AT[i][1], 2, 2);
  laid(g);
  for (int z = 1; z < GS_W - 1; z++)
    for (int x = 1; x < GS_W - 1; x++) g->wood[z][x] = hashf(74, x, z) < 0.8f;
  for (int i = 0; i < GW_WORLDS; i++) {
    int x = GW_AT[i][0], z = GW_AT[i][1];
    if (!state[i]) continue;
    for (int b = -2; b <= 2; b++)
      for (int a = -2; a <= 2; a++) g->wood[z + b][x + a] = 0;
    if (state[i] == 2) { /* won: the player's people live there */
      gs_found(g, 0, x, z, 12);
      for (int k = 0; k < 24; k++) { /* and a little home or two beside, where the ground is flat */
        int q = x - 7 + (k * 5) % 15, e = z - 7 + (k * 11) % 15, far = abs(q - x) > abs(e - z) ? abs(q - x) : abs(e - z);
        if (far < 5 || far > 7 || !gs_flat(g, q, e) || g->h[e][q] < 1) continue;
        for (int b = -1; b <= 1; b++)
          for (int a = -1; a <= 1; a++) g->wood[e + b][q + a] = 0;
        if (gs_found(g, 0, q, e, 3) >= 0) break;
      }
    } else gs_found(g, 1, x, z, 12);
  }
  for (int f = 0; f < GS_FACTIONS; f++) g->start_x[f] = GW_AT[0][0], g->start_z[f] = GW_AT[0][1];
  g->nev = 0, g->phase = GS_OVER, g->winner = -1;
  gsi_begin(g);
}
