/* What the powers look like (powers.h): the ground heaving and tearing, dust and falling rock, smoke, steam, ash and
 * flame, the lava, the marks on the ground that show where one will fall. view.c calls it; it draws over the same
 * shown ground. */
#ifndef GS_FX_H
#define GS_FX_H
#include "cartwheel/scene.h"
#include "sim.h"
#include "view.h"

void fx_init(cw_node root, t3_texture *noise, t3_geometry *rock, t3_material *rock_mat, t3_material *water);
void fx_reset(void);
/* before the land is drawn: the ground's own movement. Places where it moves now (tiles): returns how many */
typedef struct { float x, z, r; } fx_spot;
int fx_moving(const gs_world *g, fx_spot *out, int cap);
float fx_carve(const gs_world *g, float x, float z); /* how deep a tear goes there (metres; g NULL: the last world's) */
float fx_rocky(const gs_world *g, float x, float z); /* how much of the ground there is cooled lava, 0..1 */
float fx_cone(float x, float z);                    /* levels a firemount stands over the lattice's own cone there */
float fx_bore(const gs_world *g, int x, int z);     /* a tide's wave, crossing that tile now: 1 its crest, 0 gone by */
float fx_tide(const gs_world *g);                    /* how far a tide is in, 0..1 (the sea runs high) */
void fx_dust(float x, float z, float up, float size);
void fx_rubble(float x, float z, float up);
void fx_plank(float x, float z);
float fx_heave(float x, float z); /* metres, at a point (tiles); 0 where nothing moves */
/* a frame, after the land, the camera and the people: at is where the view looks (metres), r how far it sees (tiles) */
void fx_frame(const gs_world *g, const gv_ui *ui, const float at[3], float r, float yaw, float pitch, float dt);
/* the ground's paint (the reach texture's blue: scorched; alpha: a bog): GS_W x GS_W rgba. true: something changed */
bool fx_paint(const gs_world *g, uint8_t *px, bool first);
void fx_events(const gs_world *g);
/* a home that shows its trouble: how far it has sunk (metres); alight */
float fx_sink(const gs_settle *s, float tall);
/* one cloud or flame (view.c's falling homes) */
void fx_smoke(float x, float y, float z, float vy, float size, float life, float grey, float cover);
float fx_shaft(float *x, float *z); /* the light a champion is chosen in: how bright, and where */
void fx_house_fire(float x, float z, float hw, float tall, float rate, float dt); /* out of its roof and its windows */
float fx_boil(const gs_world *g, float x, float z); /* how the sea boils there as the Groundswell comes, 0..1 */
void fx_flame(float x, float y, float z, float size, float life);
int fx_count(void);
float fx_pall(void); /* how much of the picture smoke hides, 0..1 */
/* how much of the pad's rumble the ground makes at a point, 0..1 */
float fx_rumble(const gs_world *g, float x, float z);
#endif
