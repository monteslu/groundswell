/* Groundswell's shapes, built in code from a few solids with a colour a vertex (an instance's colour multiplies it):
 * the people, the homes tier by tier, the trees, the flags and the rival's hand. Every one stands on y 0; metres. */
#ifndef GS_MODELS_H
#define GS_MODELS_H
#include "three.h"

/* a person, a metre tall and lean (fit is the rule for every figure), looking along +z. The tunic takes the people's colour, the head and the bare arms the skin's */
extern bool gm_crowd;  /* with gm_coarse: a head whose face is whole, in half the facets */
extern bool gm_coarse; /* the next models built have fewer facets (people seen from afar) */
extern bool gm_far;    /* with gm_coarse: fewer again (people in the wide view) */
t3_geometry *gm_tunic(void);
t3_geometry *gm_sash(void); /* over a tunic of plain cloth: the people's colour */
t3_geometry *gm_head(void);
t3_geometry *gm_hair(int kind); /* 0 short, 1 long, 2 a bun, 4 short and a beard: an instance's colour; 3 a straw hat */
t3_geometry *gm_gown(void);
t3_geometry *gm_sleeve(void); /* the tunic's, over the upper arm: hangs from the shoulder, at the origin, to the elbow */
t3_geometry *gm_arm(void); /* the forearm and the hand, from the elbow, at the origin */
t3_geometry *gm_leg(void); /* hangs from the hip, at the origin, to the knee */
t3_geometry *gm_shin(void); /* from the knee, at the origin */
t3_geometry *gm_spear(void);
t3_geometry *gm_armour(void); /* a champion's, worn by a person one tall */
t3_geometry *gm_cape(void);
t3_geometry *gm_blade(void); /* its great sword, gripped at the origin */
t3_geometry *gm_hoe(void);   /* gripped at the origin */
t3_geometry *gm_sheaf(void); /* carried: stands on y 0 */
t3_geometry *gm_pack(void);  /* on a person's back (the person's own space) */
#define GM_HIP 0.44f
#define GM_KNEE 0.215f /* below the hip */
#define GM_SOLE 0.232f /* and the sole below the knee; the boot, fore and aft */
#define GM_TOE 0.086f
#define GM_HEEL (-0.038f)
#define GM_HIP_X 0.047f
#define GM_SHOULDER 0.69f
#define GM_ELBOW 0.138f /* below the shoulder */
#define GM_PALM 0.157f  /* and the palm below the elbow */
#define GM_SHOULDER_X 0.121f
#define GM_CHIN 0.775f
/* a home's model (view.c loads it): how high its flagpole stands from; half its width (its yard). Tiers 1 to 5 */
float gm_home_top(int tier);
float gm_home_half(int tier);
/* the parts' feet, for the grounding check: corners (x, z) of what stands on the ground; the count */
int gm_home_feet(int tier, float out[][2], int cap);
/* what grows, on the foliage's picture: seed, another of the kind */
enum { GM_OAK, GM_BIRCH, GM_APPLE, GM_SPRUCE, GM_PINE, GM_WILLOW, GM_BUSH, GM_TUFT, GM_LONG, GM_FERN, GM_STUMP, GM_WHEAT, GM_VEG, GM_FENCE, GM_HEDGE, GM_KINDS };
t3_geometry *gm_tree(int kind, int seed);
t3_geometry *gm_rock(void);
t3_geometry *gm_flowers(void);
t3_geometry *gm_wing(void); /* a gull's, out along x */
t3_geometry *gm_gull(void);
t3_geometry *gm_boat(void); /* its water line at y 0, its bow along +z */
t3_geometry *gm_bucket(void);
t3_geometry *gm_dog(void); /* the beasts stand on y 0 beside a person one tall, looking along +z */
t3_geometry *gm_sheep(void);
t3_geometry *gm_hen(void);
t3_geometry *gm_tail(void);    /* the dog's, hung from where it grows (GM_TAIL) */
#define GM_TAIL_Y 0.27f
#define GM_TAIL_Z -0.17f
t3_geometry *gm_washing(void);
t3_geometry *gm_wash(void); /* the clothes on its line: their y 0 is at GM_LINE over the ground */
#define GM_LINE 0.765f
t3_geometry *gm_stick(void);
t3_geometry *gm_bell(void);     /* hung from the origin */
t3_geometry *gm_bellpost(void); /* a post with an arm, its bell hung at GM_BELL */
#define GM_BELL_X 0.20f
#define GM_BELL_Y 0.98f
t3_geometry *gm_doorway(void);  /* a door's dark opening, its foot at the origin, looking along +z */
t3_geometry *gm_fork(void);  /* a pitchfork, gripped at the origin */
t3_geometry *gm_ladder(void); /* stands on y 0, its head leaning back along -z */
t3_geometry *gm_planks(void); /* a stack of them, along x */
t3_geometry *gm_patch(void);  /* new boards on a roof, flat on y 0, 0.4 m */
t3_geometry *gm_grave(void); /* a stone, flowers at its foot */
t3_geometry *gm_pole(void);     /* a metre tall */
t3_geometry *gm_cloth(void);    /* a flag's cloth, a metre long along x from its pole, 0.6 tall about y 0 */
t3_geometry *gm_hand(void);     /* an open hand, palm down, its middle at y 0 */
#endif
