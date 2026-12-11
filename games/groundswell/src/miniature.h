/* The miniature: the game photographed like a model on a table, sharp in a wide band across the screen at the
 * cursor's depth and softly out of focus above and below it. A pass of the engine's post chain (its HDR picture,
 * before the bloom and the tone curve, so the HUD is never blurred): the picture at half size, gathered on a disc
 * whose size is each pixel's own blur, smoothed once more, and laid over the sharp one. */
#ifndef GS_MINIATURE_H
#define GS_MINIATURE_H
#include <stdbool.h>
#include "cartwheel/pipeline.h"

void gm_miniature_init(cw_pipeline *p);
/* every rendered frame: on or off (it fades), the distance from the eye that is sharp (metres), how strong against
 * the normal view's, seconds */
void gm_miniature(bool on, float focus, float size, float wide, float dt); /* wide 0..1: how much more of the screen's height is sharp */
#endif
