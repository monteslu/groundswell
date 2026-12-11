/* What is heard: the village's tune, its whistle falling silent as danger comes and the drums rising; birds and the
 * sea; the bell, the dogs, steel on steel, and earth moving. */
#ifndef GS_SOUND_H
#define GS_SOUND_H
#include <stdbool.h>
void gm_sound_init(void); /* after the shell's */
/* every rendered frame: how much trouble is in view (0..1), an alarm is fresh, blows are being struck, points of land
 * moved so far, homes lost to a storm so far, seconds */
void gm_sound(float mood, bool alarm, bool fight, int shaped, int taken, float dt);
/* the powers: how hard the ground shakes where the player looks (0..1), how far a tide is in, and a horn for one cast */
void gm_powers(float ground, float tide, bool cast, float dt);
#endif
