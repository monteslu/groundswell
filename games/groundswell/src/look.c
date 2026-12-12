/* The worlds' looks (look.h). */
#include "look.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "cartwheel/scene_file.h"
#include "cartwheel/surface.h"
#include "view.h"
#include "worlds.h"

typedef struct look {
  float sun[3], sun_e;             /* the low sun's light, or the moon's */
  float amb[3], amb_e, sky[3], ground[3], hemi; /* what fills the shade */
  float expo[3];                   /* the picture's exposure */
  float turf[4];                   /* the ground's own colour, and how much of it (0: the common green) */
  float snow, dry, mist;           /* how much lies on it */
  float shallow[3], deep[3], air[3], murk; /* the water, and the sky in it */
  float lamps;                     /* how lit the windows are */
  float meadow;                    /* the grass runs down to the water: no sand on the low ground above it */
  float hour, sky_e;               /* the sky's: the sun's place, and how bright (set at once, never eased) */
} look;
#define COAST_WATER .shallow = { 0.20f, 0.56f, 0.49f }, .deep = { 0.010f, 0.120f, 0.215f }, .air = { 1, 1, 1 }
#define DAY .sun = { 1.0f, 0.83f, 0.58f }, .sun_e = 5.0f, .amb = { 1.0f, 0.90f, 0.78f }, .amb_e = 0.42f, .sky = { 0.66f, 0.78f, 1.0f }, .ground = { 0.62f, 0.48f, 0.30f }, .hemi = 2.1f
static const look LOOK[GW_LOOKS] = {
  [GW_COAST] = { DAY, .expo = { 1, 1, 1 }, COAST_WATER, .hour = 14.7f, .sky_e = 4.5f },
  /* heather and thin grass, a clear cold light */
  [GW_HIGHLAND] = { .sun = { 1.0f, 0.90f, 0.74f }, .sun_e = 4.7f, .amb = { 0.86f, 0.92f, 1.0f }, .amb_e = 0.46f, .sky = { 0.62f, 0.78f, 1.0f }, .ground = { 0.50f, 0.46f, 0.36f }, .hemi = 2.2f, .expo = { 0.97f, 1.0f, 1.04f },
    .turf = { 0.225f, 0.190f, 0.098f, 0.70f }, .shallow = { 0.16f, 0.42f, 0.44f }, .deep = { 0.014f, 0.075f, 0.135f }, .air = { 0.92f, 0.97f, 1.05f }, .hour = 14.2f, .sky_e = 4.5f },
  /* deep green, and the light coming through it */
  [GW_WOODLAND] = { .sun = { 1.0f, 0.86f, 0.54f }, .sun_e = 5.0f, .amb = { 0.86f, 0.96f, 0.72f }, .amb_e = 0.42f, .sky = { 0.62f, 0.82f, 0.82f }, .ground = { 0.40f, 0.48f, 0.24f }, .hemi = 2.0f, .expo = { 0.98f, 1.02f, 0.94f },
    .turf = { 0.078f, 0.185f, 0.042f, 0.55f }, .mist = 0.10f, .shallow = { 0.16f, 0.46f, 0.36f }, .deep = { 0.010f, 0.095f, 0.120f }, .air = { 0.95f, 1.0f, 0.92f }, .hour = 14.9f, .sky_e = 4.2f },
  [GW_AUTUMN] = { .sun = { 1.0f, 0.76f, 0.44f }, .sun_e = 5.2f, .amb = { 1.0f, 0.86f, 0.70f }, .amb_e = 0.42f, .sky = { 0.72f, 0.76f, 0.92f }, .ground = { 0.66f, 0.44f, 0.24f }, .hemi = 2.0f, .expo = { 1.04f, 0.99f, 0.94f },
    .turf = { 0.270f, 0.205f, 0.060f, 0.62f }, .mist = 0.08f, .shallow = { 0.22f, 0.46f, 0.44f }, .deep = { 0.016f, 0.085f, 0.150f }, .air = { 1.05f, 0.97f, 0.90f }, .hour = 15.3f, .sky_e = 4.3f },
  /* snow on the ground and the roofs, a low pink sun, blue in the shade */
  [GW_SNOW] = { .sun = { 1.0f, 0.80f, 0.62f }, .sun_e = 3.5f, .amb = { 0.72f, 0.84f, 1.0f }, .amb_e = 0.34f, .sky = { 0.56f, 0.72f, 1.0f }, .ground = { 0.50f, 0.54f, 0.62f }, .hemi = 1.35f, .expo = { 0.90f, 0.95f, 1.03f },
    .turf = { 0.260f, 0.215f, 0.120f, 0.92f }, .snow = 1.0f, .shallow = { 0.24f, 0.44f, 0.48f }, .deep = { 0.016f, 0.060f, 0.105f }, .air = { 0.92f, 0.96f, 1.06f }, .hour = 15.3f, .sky_e = 3.6f },
  /* a grey wet morning, reeds and pools, mist on the low ground */
  [GW_MARSH] = { .sun = { 1.0f, 0.92f, 0.76f }, .sun_e = 3.3f, .amb = { 0.86f, 0.94f, 0.94f }, .amb_e = 0.58f, .sky = { 0.74f, 0.84f, 0.90f }, .ground = { 0.44f, 0.44f, 0.30f }, .hemi = 2.3f, .expo = { 0.97f, 1.01f, 0.98f },
    .turf = { 0.150f, 0.165f, 0.055f, 0.72f }, .mist = 0.75f, .shallow = { 0.075f, 0.066f, 0.024f }, .deep = { 0.026f, 0.024f, 0.011f }, .air = { 0.66f, 0.62f, 0.46f }, .murk = 0.9f, .hour = 14.2f, .sky_e = 3.8f },
  /* ochre and dust under a white sun */
  [GW_DRY] = { .sun = { 1.0f, 0.88f, 0.66f }, .sun_e = 5.6f, .amb = { 1.0f, 0.90f, 0.76f }, .amb_e = 0.44f, .sky = { 0.74f, 0.82f, 1.0f }, .ground = { 0.80f, 0.58f, 0.36f }, .hemi = 1.9f, .expo = { 1.02f, 0.97f, 0.90f },
    .turf = { 0.400f, 0.270f, 0.115f, 0.86f }, .dry = 1, .shallow = { 0.24f, 0.60f, 0.54f }, .deep = { 0.010f, 0.135f, 0.215f }, .air = { 1.06f, 1.0f, 0.94f }, .hour = 14.2f, .sky_e = 4.6f },
  /* the sun on the sea: rose and gold, the windows just lit */
  [GW_DUSK] = { .sun = { 1.0f, 0.55f, 0.30f }, .sun_e = 4.6f, .amb = { 0.86f, 0.74f, 0.98f }, .amb_e = 0.46f, .sky = { 0.62f, 0.58f, 0.98f }, .ground = { 0.58f, 0.38f, 0.40f }, .hemi = 1.75f, .expo = { 1.02f, 0.92f, 0.98f },
    .shallow = { 0.30f, 0.42f, 0.50f }, .deep = { 0.040f, 0.065f, 0.180f }, .air = { 1.40f, 0.86f, 0.92f }, .lamps = 0.65f, .hour = 16.0f, .sky_e = 3.4f },
  /* a full moon, and every window lit */
  [GW_NIGHT] = { .sun = { 0.56f, 0.70f, 1.0f }, .sun_e = 2.7f, .amb = { 0.50f, 0.62f, 1.0f }, .amb_e = 0.40f, .sky = { 0.40f, 0.54f, 1.0f }, .ground = { 0.22f, 0.26f, 0.40f }, .hemi = 1.15f, .expo = { 0.74f, 0.84f, 1.08f },
    .turf = { 0.085f, 0.180f, 0.070f, 0.40f }, .shallow = { 0.10f, 0.27f, 0.34f }, .deep = { 0.008f, 0.042f, 0.110f }, .air = { 0.42f, 0.56f, 0.82f }, .lamps = 1, .hour = 14.7f, .sky_e = 1.5f },
  /* a low green country by the sea: wet meadow and marsh grass under a soft sea light, the sea's water in its dykes */
  [GW_LOWLAND] = { .sun = { 1.0f, 0.90f, 0.70f }, .sun_e = 4.6f, .amb = { 0.92f, 0.97f, 0.94f }, .amb_e = 0.46f, .sky = { 0.66f, 0.80f, 0.96f }, .ground = { 0.40f, 0.48f, 0.28f }, .hemi = 2.1f, .expo = { 0.98f, 1.01f, 0.97f },
    .turf = { 0.092f, 0.205f, 0.046f, 0.50f }, .mist = 0.12f, .shallow = { 0.15f, 0.44f, 0.38f }, .deep = { 0.012f, 0.090f, 0.135f }, .air = { 0.96f, 1.0f, 0.98f }, .meadow = 1, .hour = 14.6f, .sky_e = 4.3f },
};
enum { EASED = (int)(offsetof(look, hour) / sizeof(float)) };

static struct { cw_node env, sky, sun; look now; int at; bool moving; } L;

static void lay(void) {
  const look *k = &L.now;
  if (cw_node_valid(L.sun)) cw_node_set(L.sun, "color", cw_val_color(k->sun[0], k->sun[1], k->sun[2], 1)), cw_node_set(L.sun, "energy", cw_val_float(k->sun_e));
  if (cw_node_valid(L.env)) {
    cw_node_set(L.env, "ambient_color", cw_val_color(k->amb[0], k->amb[1], k->amb[2], 1)), cw_node_set(L.env, "ambient_energy", cw_val_float(k->amb_e));
    cw_node_set(L.env, "sky_color", cw_val_color(k->sky[0], k->sky[1], k->sky[2], 1)), cw_node_set(L.env, "ground_color", cw_val_color(k->ground[0], k->ground[1], k->ground[2], 1));
    cw_node_set(L.env, "hemi_energy", cw_val_float(k->hemi));
  }
  float cover[4] = { k->snow, k->dry, k->mist, k->meadow }, air[4] = { k->air[0], k->air[1], k->air[2], k->mist * 0.4f }, dp[4] = { k->deep[0], k->deep[1], k->deep[2], 1 };
  cw_surface_set_global("gsland", "turf", k->turf, 4), cw_surface_set_global("gsland", "cover", cover, 4);
  cw_surface_set_global("gswater", "deep", dp, 4), cw_surface_set_global("gswater", "air", air, 4);
  cw_surface_set_global("gssway", "frost", &k->snow, 1), cw_surface_set_global("gsghost", "frost", &k->snow, 1);
  gv_season(L.at, k->lamps);
}
static void set_sky(void) {
  if (!cw_node_valid(L.sky)) return;
  cw_node_set(L.sky, "time_of_day", cw_val_float(LOOK[L.at].hour)), cw_node_set(L.sky, "sun_energy", cw_val_float(LOOK[L.at].sky_e));
}
void gl_init(cw_node root) {
  L.env = cw_node_get(root, "Main/Env"), L.sky = cw_node_get(root, "Main/Sky"), L.sun = cw_node_get(root, "Main/Sun");
  L.at = -1;
  gl_set(GW_COAST, true);
}
void gl_set(int at, bool at_once) {
  if (at < 0 || at >= GW_LOOKS) at = GW_COAST;
  if (at == L.at && (!at_once || !L.moving)) return;
  L.at = at, L.moving = true;
  set_sky();
  if (at_once) L.now = LOOK[at], L.moving = false, lay();
}
void gl_frame(float dt) {
  if (!L.moving) return;
  float *a = (float *)&L.now, k = 1 - expf(-dt * 3.0f), far = 0;
  const float *b = (const float *)&LOOK[L.at];
  for (int i = 0; i < EASED; i++) {
    far = fmaxf(far, fabsf(b[i] - a[i]));
    a[i] += (b[i] - a[i]) * k;
  }
  if (far < 0.004f) memcpy(a, b, sizeof(look)), L.moving = false;
  lay();
}
const float *gl_water(void) {
  static float w[4];
  w[0] = L.now.shallow[0], w[1] = L.now.shallow[1], w[2] = L.now.shallow[2], w[3] = 1 - L.now.murk;
  return w;
}
const float *gl_exposure(void) { return L.now.expo; }
