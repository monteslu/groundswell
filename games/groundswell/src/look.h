/* What a world looks like (gw_look): its light, its ground, its leaves, its water and what drifts in its air. The same
 * land, people and homes in every one; none costs more to draw than another (a few numbers into the same programs). */
#ifndef GS_LOOK_H
#define GS_LOOK_H
#include <stdbool.h>
#include "cartwheel/scene.h"

void gl_init(cw_node root);
void gl_set(int look, bool at_once); /* a gw_look: eased to, or there now */
void gl_frame(float dt);             /* every rendered frame, before the view's */
const float *gl_exposure(void);      /* the picture's, by colour */
const float *gl_water(void);         /* the shallows' colour, and how clear they are */
#endif
