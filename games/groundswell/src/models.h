/* Groundswell's shapes, built in code from a few solids with a colour a vertex (an instance's colour multiplies it):
 * the people, the homes tier by tier, the trees, the flags and the rival's hand. Every one stands on y 0; metres. */
#ifndef GS_MODELS_H
#define GS_MODELS_H
#include "three.h"

/* a person, a metre tall and lean (fit is the rule for every figure), looking along +z. The tunic takes the people's colour, the head and the bare arms the skin's */
t3_geometry *gm_tunic(void);
t3_geometry *gm_sash(void); /* over a tunic of plain cloth: the people's colour */
t3_geometry *gm_head(void);
t3_geometry *gm_hair(int kind); /* 0 short, 1 long, 2 a bun: an instance's colour; 3 a straw hat */
t3_geometry *gm_arm(void); /* hangs from the shoulder, at the origin */
t3_geometry *gm_leg(void); /* hangs from the hip, at the origin */
t3_geometry *gm_spear(void);
t3_geometry *gm_hoe(void);   /* gripped at the origin */
t3_geometry *gm_sheaf(void); /* carried: stands on y 0 */
t3_geometry *gm_pack(void);  /* on a person's back (the person's own space) */
#define GM_HIP 0.44f
#define GM_HIP_X 0.052f
#define GM_SHOULDER 0.69f
#define GM_SHOULDER_X 0.158f
/* a home, its walls and roofs (thatch, tile, slate); and its trim, in its people's colour (white here). Tiers 1 to 5. gm_home_top: how high its flagpole stands from; gm_home_half: half its width (its yard) */
t3_geometry *gm_home(int tier);
t3_geometry *gm_home_trim(int tier);
float gm_home_top(int tier);
float gm_home_half(int tier);
/* the parts' feet, for the grounding check: corners (x, z) of what stands on the ground; the count */
int gm_home_feet(int tier, float out[][2], int cap);
t3_geometry *gm_tree(int kind); /* 0 a broadleaf, 1 a fir, 2 a birch, 3 a boulder, 4 scrub: trunk and crown in one */
t3_geometry *gm_flowers(void);
t3_geometry *gm_wing(void); /* a gull's, out along x */
t3_geometry *gm_gull(void);
t3_geometry *gm_boat(void); /* its water line at y 0, its bow along +z */
t3_geometry *gm_bucket(void);
t3_geometry *gm_pole(void);     /* a metre tall */
t3_geometry *gm_cloth(void);    /* a flag's cloth, a metre long along x from its pole, 0.6 tall about y 0 */
t3_geometry *gm_hand(void);     /* an open hand, palm down, its middle at y 0 */
#endif
