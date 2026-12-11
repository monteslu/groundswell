/* The sounds (sound.h); all made by assets-src/sounds.py. */
#include "sound.h"

#include <math.h>

#include "cartwheel/audio.h"
#include "cartwheel/shell.h"

static struct {
  cw_sound bell, bark, clash[3], horn, earth, door;
  cw_voice base, lead, dread, birds, sea;
  float calm, hush, t_bell, t_clash, t_earth, t_bark;
  float tide, t_ground;
  int rings, shaped, taken, n;
  bool alarm, on;
} S;

static cw_voice loop(const char *path, cw_bus bus) {
  cw_sound s = cw_sound_load(path, &(cw_sound_desc){ .mode = CW_SOUND_SAMPLE, .loop = true });
  return cw_audio_play(s, &(cw_play_desc){ .volume = 0.001f, .loop = true, .bus = bus, .priority = 10 });
}
static void hit(cw_sound s, float volume, float pitch) { cw_audio_play(s, &(cw_play_desc){ .volume = volume, .pitch = pitch, .bus = cw_shell_sfx_bus() }); }
void gm_sound_init(void) {
  cw_bus music = cw_shell_music_bus(), sfx = cw_shell_sfx_bus();
  S.base = loop("sound/tune_base.ogg", music), S.lead = loop("sound/tune_lead.ogg", music), S.dread = loop("sound/tune_dread.ogg", music);
  S.birds = loop("sound/birds.ogg", sfx), S.sea = loop("sound/sea.ogg", sfx);
  const cw_sound_desc d = { .mode = CW_SOUND_SAMPLE, .max_voices = 3 };
  S.bell = cw_sound_load("sound/bell.ogg", &d), S.bark = cw_sound_load("sound/bark.ogg", &d), S.horn = cw_sound_load("sound/horn.ogg", &d);
  S.earth = cw_sound_load("sound/earth.ogg", &d), S.door = cw_sound_load("sound/door.ogg", &d);
  for (int i = 0; i < 3; i++) {
    const char *const C[3] = { "sound/clash0.ogg", "sound/clash1.ogg", "sound/clash2.ogg" };
    S.clash[i] = cw_sound_load(C[i], &d);
  }
  S.calm = 1, S.on = true;
}
void gm_sound(float mood, bool alarm, bool fight, int shaped, int taken, float dt) {
  if (!S.on) return;
  /* the whistle and the birds stop at once, and are slow to come back; after a home falls, nothing plays for a while */
  if (taken > S.taken) S.hush = 9, hit(S.door, 0.8f, 0.8f);
  S.taken = taken, S.hush = fmaxf(0, S.hush - dt);
  float want = mood > 0.15f || S.hush > 0 ? 0 : 1;
  S.calm += (want - S.calm) * fminf(1, dt * (want < S.calm ? 1.6f : 0.22f));
  float quiet = S.hush > 0 && !fight ? 0 : 1;
  static float q = 1;
  q += (quiet - q) * fminf(1, dt * 0.8f);
  cw_voice_set_volume(S.base, 0.60f * q * (1 - 0.55f * mood)), cw_voice_set_volume(S.lead, 0.62f * S.calm), cw_voice_set_volume(S.dread, 0.75f * mood * q);
  cw_voice_set_volume(S.birds, 0.40f * S.calm), cw_voice_set_volume(S.sea, 0.22f + 0.75f * S.tide);
  /* the alarm: a horn far off, the dogs, the bell */
  if (alarm && !S.alarm) S.rings = 9, S.t_bell = 0.5f, S.t_bark = 0.35f, hit(S.horn, 0.35f, 1);
  S.alarm = alarm;
  if (S.rings > 0 && (S.t_bell -= dt) < 0) S.t_bell = 0.82f, S.rings--, hit(S.bell, 0.45f, 1);
  if (S.rings > 5 && (S.t_bark -= dt) < 0) S.t_bark = 0.42f + 0.2f * (float)(S.n++ % 3), hit(S.bark, 0.40f, 1 + 0.05f * (float)(S.n % 4));
  if (fight && (S.t_clash -= dt) < 0) S.n = (S.n * 5 + 3) & 1023, S.t_clash = 0.16f + 0.05f * (float)(S.n % 7), hit(S.clash[S.n % 3], 0.20f + 0.04f * (float)(S.n % 4), 0.88f + 0.06f * (float)(S.n % 5));
  if ((S.t_earth -= dt) < 0 && shaped > S.shaped) S.t_earth = 0.13f, S.n++, hit(S.earth, 0.55f, 0.85f + 0.08f * (float)(S.n % 4));
  S.shaped = shaped;
}
void gm_powers(float ground, float tide, bool cast, float dt) {
  if (!S.on) return;
  S.tide += (tide - S.tide) * fminf(1, dt * 1.5f);
  if (cast) hit(S.horn, 0.5f, 0.7f);
  if (ground > 0.04f && (S.t_ground -= dt) < 0) S.n++, S.t_ground = 0.16f + 0.04f * (float)(S.n % 5), hit(S.earth, fminf(1, 0.9f * ground), 0.34f + 0.05f * (float)(S.n % 4));
}
