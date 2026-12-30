/**
 *    Name:         scene.c
 *    Description:  See scene.h. All is in the player's axes, that the road is placed in (track.h): x to the right, y down and z ahead.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#include "scene.h"

#include <string.h>

#include <janus.h>
#include <mic3d.h>
#include <mic3d/model_draw.h>

#include "art.h"
#include "chase.h"
#include "must.h"
#include "track.h"

/* The eye, behind the players and looking a bit down. The picture's 160 dots to a side are the tangent of half of the angle: FOCAL dots at a
 * distance of one. */
#define VIEW_ANGLE	73.0578
#define FOCAL		216
#define EYE_UP		2.3
#define EYE_BACK	4.6
#define EYE_SINE	0.139173	/* of 8 degrees */
#define EYE_COSINE	0.990268
#define EYE_FOLLOWS	FIX16(0.62)	/* of how far to a side Sonic is */
#define EYE_AWAY	FIX16((EYE_BACK * EYE_COSINE) + (EYE_UP * EYE_SINE))	/* the players' feet from the eye */
#define NEAR_LEVEL	8		/* 216 / 2^9 units */
#define FAR_LEVEL	0		/* 216 units: the road's end is at 65 */
#define SORT_LISTS	512
#define FURTHEST	FIX16(200.0)

/* The road: 4 pieces of two squares each across, a lane with lights at each side, and the walls under them. */
#define ROAD_ACROSS	4
#define ROAD_FACES	(ROAD_ACROSS + 4)
#define ROAD_POINTS	(ROAD_ACROSS + 1 + 4)
#define ROAD_EDGE	FIX16(3.35)
#define ROAD_DEEP	FIX16(0.7)
#define MESH_SEGMENTS	6		/* 48 faces, what the two CPUs share whole */
#define ROAD_SEGMENTS	(TRACK_NODES - 1)
#define ROAD_MESHES	((ROAD_SEGMENTS + MESH_SEGMENTS - 1) / MESH_SEGMENTS)
#define ROAD_CLEAR	5		/* segments with no fog */
#define ROAD_SMALL	7		/* from this one on a piece is smaller than its picture */

/* How much nearer than it is what stands on the road is sorted: over the squares under it. */
#define OVER_ROAD	FIX16(1.3)
#define OVER_SHADOW	FIX16(0.9)
#define HUD_DEPTH	FIX16(-1.0)

/* CMDCTRL, CMDPMOD and CMDCOLR (ST-013-R3 chapter 6): sprites with no end codes, 16 colours of a bank and the first one transparent; polygons;
 * and an RGB code. */
#define CTRL_SPRITE	0x0000
#define CTRL_SCALED	0x0A01		/* by its centre */
#define CTRL_POLYGON	0x0004
#define PMOD_SPRITE	0x0080
#define PMOD_OPAQUE	0x00C0
#define PMOD_MESH	0x0100
#define PMOD_SHRINK	0x1000		/* the high speed shrink: of what is made smaller, one dot of two is read */

/* RUNNERS.BIN, that maker/models.cpp writes: each frame's points are on the screen already, in 1/16 of a dot from the middle of the
 * sprite. */
#define RUNNERS_SIGNATURE	0x5332524E	/* "S2RN" */
#define RUNNERS_CHARACTERS	2
#define RUN_FRAMES		9
#define BALL_FRAMES		4
#define RUNNER_POINTS		448
#define RUNNER_FEET		19		/* dots under the middle */
#define RUNNER_SHIFT		16		/* 4 of the points' and 12 of the size's */

typedef struct runner_frame {
	uint32_t points, faces;		/* their places in the file */
	uint16_t points_count, faces_count;
} runner_frame_t;

typedef struct runner_file {
	uint32_t signature, size;
	runner_frame_t frames[RUNNERS_CHARACTERS][RUN_FRAMES + BALL_FRAMES];
} runner_file_t;

typedef struct runner_face {
	uint16_t points[4];		/* in bytes, of an array of 32 bits */
	uint16_t colour;
} runner_face_t;

/* What is drawn after the list is posted: a picture, or a runner. */
typedef struct thing {
	vdp1_cmdt_t *cmdt;
	const runner_frame_t *runner;
	fix16_t size;
	uint8_t picture, colours;
	bool shadow;
} thing_t;

static workarea_mic3d_depth_values_t _depth_values;
static workarea_mic3d_screen_points_t _screen_points;
static workarea_mic3d_sort_singles_t _sort_singles;
static workarea_mic3d_cmdts_t _cmdts;
static workarea_mic3d_render_matrices_t _render_matrices;
static workarea_mic3d_light_matrices_t _light_matrices;
static workarea_mic3d_colors_t _colors;
static workarea_mic3d_work_t _work;
static workarea_mic3d_t _workarea = {
	.depth_values = &_depth_values, .screen_points = &_screen_points, .sort_singles = &_sort_singles, .cmdts = &_cmdts,
	.render_matrices = &_render_matrices, .light_matrices = &_light_matrices, .colors = &_colors, .work = &_work
};
static sort_list_t _sort_lists[SORT_LISTS];

static texture_t _textures[2];
static uint32_t _characters;		/* where the pictures are in the VDP1's memory, in 8 bytes */
static fix16_vec3_t _road_points[TRACK_NODES * ROAD_POINTS];
static polygon_t _road_polygons[ROAD_SEGMENTS * ROAD_FACES];
static attribute_t _road_attributes[ROAD_SEGMENTS * ROAD_FACES];
static mesh_t _road[ROAD_MESHES];
static fix16_mat43_t _still, _raider_world;
static render_mesh_instance_t _instances[ROAD_MESHES + 1];

static const runner_file_t *_runners;
static uint32_t _places[RUNNER_POINTS];

static thing_t _things[SCENE_THINGS];
static fix16_vec3_t _things_points[SCENE_THINGS];
static model_point_t _things_places[SCENE_THINGS];
static uint32_t _things_count;
static fix16_mat43_t _view;
static model_t _things_model = { .points = _things_points };
static const model_view_t _things_view = {
	.matrix = &_view, .projection = MODEL_PROJECTION_PERSPECTIVE, .distance = FIX16((double)FOCAL), .placed = _things_places
};

/* ---- The raider ---- */

#define POINT(x_, y_, z_)	{ .x = FIX16(1.7 * (x_)), .y = FIX16(1.7 * (y_)), .z = FIX16(1.7 * (z_)) }
static const fix16_vec3_t _raider_points[] = {
	/* The hull's back and front rings, */
	POINT(-0.55, 0.0, -0.6), POINT(-0.35, -0.3, -0.6), POINT(0.35, -0.3, -0.6), POINT(0.55, 0.0, -0.6), POINT(0.35, 0.28, -0.6), POINT(-0.35, 0.28, -0.6),
	POINT(-0.3, 0.05, 1.1), POINT(-0.18, -0.1, 1.1), POINT(0.18, -0.1, 1.1), POINT(0.3, 0.05, 1.1), POINT(0.18, 0.18, 1.1), POINT(-0.18, 0.18, 1.1),
	/* the cabin, */
	POINT(-0.28, -0.29, -0.35), POINT(0.28, -0.29, -0.35), POINT(0.22, -0.22, 0.45), POINT(-0.22, -0.22, 0.45),
	POINT(-0.16, -0.62, -0.18), POINT(0.16, -0.62, -0.18), POINT(0.12, -0.56, 0.18), POINT(-0.12, -0.56, 0.18),
	/* the wings, */
	POINT(-0.5, 0.0, -0.55), POINT(-1.2, -0.34, -0.85), POINT(-1.2, -0.2, -0.35), POINT(-0.42, 0.06, 0.4),
	POINT(0.5, 0.0, -0.55), POINT(1.2, -0.34, -0.85), POINT(1.2, -0.2, -0.35), POINT(0.42, 0.06, 0.4),
	/* and the engines' mouths. */
	POINT(-0.42, -0.14, -0.62), POINT(-0.1, -0.14, -0.62), POINT(-0.1, 0.16, -0.62), POINT(-0.42, 0.16, -0.62),
	POINT(0.1, -0.14, -0.62), POINT(0.42, -0.14, -0.62), POINT(0.42, 0.16, -0.62), POINT(0.1, 0.16, -0.62)
};
#define RAIDER_FACES	19
static const struct {
	uint8_t points[4];
	uint8_t red, green, blue;
} _raider_faces[RAIDER_FACES] = {
	{ { 0, 1, 2, 3 }, 24, 5, 7 }, { { 0, 3, 4, 5 }, 15, 3, 6 },
	{ { 0, 1, 7, 6 }, 19, 3, 6 }, { { 1, 2, 8, 7 }, 28, 8, 8 }, { { 2, 3, 9, 8 }, 21, 4, 7 }, { { 3, 4, 10, 9 }, 12, 2, 6 },
	{ { 4, 5, 11, 10 }, 8, 2, 6 }, { { 5, 0, 6, 11 }, 11, 2, 6 }, { { 6, 7, 8, 9 }, 24, 20, 10 }, { { 6, 9, 10, 11 }, 18, 14, 8 },
	{ { 12, 13, 17, 16 }, 6, 16, 22 }, { { 12, 15, 19, 16 }, 5, 12, 19 }, { { 13, 14, 18, 17 }, 7, 18, 25 }, { { 14, 15, 19, 18 }, 4, 10, 16 },
	{ { 16, 17, 18, 19 }, 18, 27, 31 }, { { 20, 21, 22, 23 }, 27, 22, 8 }, { { 24, 25, 26, 27 }, 29, 24, 10 },
	{ { 28, 29, 30, 31 }, 3, 3, 6 }, { { 32, 33, 34, 35 }, 3, 3, 6 }
};
#define RAIDER_UP	FIX16(1.15)
#define RAIDER_BOB	FIX16(0.14)
#define RAIDER_FLAME	FIX16(0.62)
static polygon_t _raider_polygons[RAIDER_FACES];
/* Its own colours, and the ones of when it is hit. */
static attribute_t _raider_attributes[2][RAIDER_FACES];
static mesh_t _raider[2];

/* ---- Once ---- */

static void
_polygon_make(polygon_t *polygon, bool texture, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	memset(polygon, 0, sizeof(*polygon));
	polygon->flags.sort_type = SORT_TYPE_CENTER;
	polygon->flags.plane_type = PLANE_TYPE_DOUBLE;
	polygon->flags.use_texture = texture;
	polygon->indices.p[0] = (uint16_t)a;
	polygon->indices.p[1] = (uint16_t)b;
	polygon->indices.p[2] = (uint16_t)c;
	polygon->indices.p[3] = (uint16_t)d;
}

static void
_attribute_make(attribute_t *attribute, bool texture, uint16_t colour)
{
	memset(attribute, 0, sizeof(*attribute));
	attribute->control.link_type = LINK_TYPE_JUMP_ASSIGN;
	attribute->control.command = texture ? COMMAND_TYPE_DISTORTED_SPRITE : COMMAND_TYPE_POLYGON;
	attribute->draw_mode.raw = PMOD_OPAQUE;
	attribute->palette_data.raw = colour;
}

static void
_road_make(void)
{
	for (uint32_t s = 0; s < ROAD_SEGMENTS; s++) {
		const uint32_t mesh = s / MESH_SEGMENTS, a = (s % MESH_SEGMENTS) * ROAD_POINTS, b = a + ROAD_POINTS;
		polygon_t * const polygons = &_road_polygons[s * ROAD_FACES];
		attribute_t * const attributes = &_road_attributes[s * ROAD_FACES];
		uint32_t shade = (s < ROAD_CLEAR) ? 0 : (((s - ROAD_CLEAR) * ART_ROAD_SHADES) / (ROAD_SEGMENTS - ROAD_CLEAR));

		for (uint32_t i = 0; i < ROAD_ACROSS; i++) {
			_polygon_make(&polygons[i], true, b + i, b + i + 1, a + i + 1, a + i);
			_attribute_make(&attributes[i], true, (uint16_t)((COLOURS_ROAD + shade) * 16));
			attributes[i].texture_slot = 0;
			attributes[i].draw_mode.raw |= (s >= ROAD_SMALL) ? PMOD_SHRINK : 0;
		}
		for (uint32_t side = 0; side < 2; side++) {
			const uint32_t in = (side == 0) ? 0 : ROAD_ACROSS, out = ROAD_ACROSS + 1 + side, under = out + 2;

			_polygon_make(&polygons[ROAD_ACROSS + side], true, b + out, b + in, a + in, a + out);
			_attribute_make(&attributes[ROAD_ACROSS + side], true, (uint16_t)((COLOURS_EDGE + shade) * 16));
			attributes[ROAD_ACROSS + side].texture_slot = 1;
			attributes[ROAD_ACROSS + side].draw_mode.raw |= (s >= ROAD_SMALL) ? PMOD_SHRINK : 0;
			_polygon_make(&polygons[ROAD_ACROSS + 2 + side], false, b + out, a + out, a + under, b + under);
			_attribute_make(&attributes[ROAD_ACROSS + 2 + side], false, art_wall_colours[shade]);
		}
		_road[mesh].polygons_count = ((s % MESH_SEGMENTS) + 1) * ROAD_FACES;
		_road[mesh].points_count = ((s % MESH_SEGMENTS) + 2) * ROAD_POINTS;
	}
	for (uint32_t m = 0; m < ROAD_MESHES; m++) {
		_road[m].points = &_road_points[m * MESH_SEGMENTS * ROAD_POINTS];
		_road[m].polygons = &_road_polygons[m * MESH_SEGMENTS * ROAD_FACES];
		_road[m].attributes = &_road_attributes[m * MESH_SEGMENTS * ROAD_FACES];
		_instances[m] = (render_mesh_instance_t){ .mesh = &_road[m], .world_matrix = &_still };
	}
}

static void
_raider_make(void)
{
	for (uint32_t f = 0; f < RAIDER_FACES; f++) {
		const uint8_t * const p = _raider_faces[f].points;

		_polygon_make(&_raider_polygons[f], false, p[0], p[1], p[2], p[3]);
		_attribute_make(&_raider_attributes[0][f], false, RGB1555(1, _raider_faces[f].red, _raider_faces[f].green, _raider_faces[f].blue).raw);
		_attribute_make(&_raider_attributes[1][f], false, RGB1555(1, 31, 31 - (f & 7), 24).raw);
	}
	for (uint32_t i = 0; i < 2; i++) {
		_raider[i].points = _raider_points;
		_raider[i].points_count = sizeof(_raider_points) / sizeof(_raider_points[0]);
		_raider[i].polygons = _raider_polygons;
		_raider[i].polygons_count = RAIDER_FACES;
		_raider[i].attributes = _raider_attributes[i];
	}
}

void
scene_init(const void *runners)
{
	vdp1_vram_partitions_t vram;
	volatile uint16_t * const colours = (volatile uint16_t *)VDP2_CRAM_ADDR(0);

	_runners = runners;
	must(_runners->signature == RUNNERS_SIGNATURE);
	vdp1_vram_partitions_set(CONFIG_MIC3D_CMDT_COUNT, ART_DOTS_SIZE, 0, 0);
	vdp1_vram_partitions_get(&vram);
	for (uint32_t i = 0; i < (ART_DOTS_SIZE / 4); i++) {
		((volatile uint32_t *)vram.texture_base)[i] = art_dots[i];
	}
	for (uint32_t i = 0; i < (COLOURS_COUNT * 16); i++) {
		colours[i] = art_colours[i / 16][i % 16];
	}
	_characters = ((uint32_t)vram.texture_base & (VDP1_VRAM_SIZE - 1)) / 8;
	for (uint32_t i = 0; i < 2; i++) {
		const art_picture_t * const picture = &art_pictures[(i == 0) ? ART_ROAD : ART_EDGE];

		_textures[i].vram_index = (uint16_t)(_characters + picture->place);
		_textures[i].size = TEXTURE_SIZE(picture->width, picture->height);
	}

	if (!cpu_jobs_started()) {
		cpu_jobs_init();
	}
	mic3d_init(&_workarea);
	render_perspective_set(DEG2ANGLE(VIEW_ANGLE));
	render_near_level_set(NEAR_LEVEL);
	render_far_level_set(FAR_LEVEL);
	render_sort_depth_set(_sort_lists, SORT_LISTS);
	render_flags_set(RENDER_FLAGS_NONE);
	render_cull_set(RENDER_CULL_NONE);
	render_cpus_set(RENDER_CPUS_SPLIT);
	/* A picture is made while the VDP1 draws the one before. */
	render_two_lists_set(true);
	tlist_set(_textures, 2);

	fix16_mat43_identity(&_still);
	fix16_mat43_identity(&_view);
	_view.rotation.row[1].y = FIX16(EYE_COSINE);
	_view.rotation.row[1].z = FIX16(-EYE_SINE);
	_view.rotation.row[2].y = FIX16(EYE_SINE);
	_view.rotation.row[2].z = FIX16(EYE_COSINE);
	_view.translation.y = FIX16((EYE_UP * EYE_COSINE) - (EYE_BACK * EYE_SINE));
	_view.translation.z = EYE_AWAY;
	_road_make();
	_raider_make();
}

/* ---- Each picture ---- */

static void
_camera_place(void)
{
	const fix16_t across = fix16_mul(chase.sonic.across, EYE_FOLLOWS);
	const camera_t camera = {
		.position = { .x = across, .y = FIX16(-EYE_UP), .z = FIX16(-EYE_BACK) },
		.target = { .x = across, .y = FIX16(-EYE_UP + EYE_SINE), .z = FIX16(-EYE_BACK + EYE_COSINE) },
		.up = { .y = FIX16(1.0) }
	};

	camera_lookat(&camera);
	camera_moveto(&camera);
	_view.translation.x = -across;
}

static void
_road_place(void)
{
	static const fix16_t across[ROAD_POINTS] = { -TRACK_HALF, -TRACK_HALF / 2, 0, TRACK_HALF / 2, TRACK_HALF, -ROAD_EDGE, ROAD_EDGE, -ROAD_EDGE, ROAD_EDGE };
	fix16_vec3_t *point = _road_points;

	for (uint32_t n = 0; n < TRACK_NODES; n++) {
		const track_node_t * const node = &track_nodes[n];

		for (uint32_t i = 0; i < ROAD_POINTS; i++, point++) {
			point->x = node->middle.x + fix16_mul(node->right.x, across[i]);
			point->y = node->middle.y + fix16_mul(node->right.y, across[i]) + ((i >= (ROAD_ACROSS + 3)) ? ROAD_DEEP : 0);
			point->z = node->middle.z + fix16_mul(node->right.z, across[i]);
		}
	}
}

/* Takes the commands of something at that point; its place on the screen comes later. */
static thing_t *
_thing_add(const fix16_vec3_t *point, uint32_t commands, fix16_t over)
{
	thing_t * const thing = &_things[_things_count];
	const fix16_t away = fix16_mul(point->y, FIX16(EYE_SINE)) + fix16_mul(point->z, FIX16(EYE_COSINE)) + EYE_AWAY;

	if ((_things_count == SCENE_THINGS) || (away < FIX16(1.6)) || (away > FURTHEST)) {
		return NULL;
	}
	thing->cmdt = render_cmdts_take(commands, over - away);
	if (thing->cmdt == NULL) {
		return NULL;
	}
	thing->runner = NULL;
	thing->shadow = false;
	_things_points[_things_count++] = *point;
	return thing;
}

static void
_picture_add(fix16_t ahead, fix16_t across, fix16_t up, uint32_t picture, uint32_t colours, fix16_t size)
{
	fix16_vec3_t point;

	if (!track_point_get(&point, ahead, across, up)) {
		return;
	}

	thing_t * const thing = _thing_add(&point, 1, (picture == ART_SHADOW) ? OVER_SHADOW : OVER_ROAD);

	if (thing != NULL) {
		thing->picture = (uint8_t)picture;
		thing->colours = (uint8_t)colours;
		thing->size = size;
		thing->shadow = picture == ART_SHADOW;
	}
}

static void
_runner_add(uint32_t character, const chase_runner_t *runner, fix16_t ahead, uint32_t legs)
{
	fix16_vec3_t point;
	const uint32_t frame = runner->jumping ? (RUN_FRAMES + ((chase.steps / 2) % BALL_FRAMES)) : (((legs & 0xFFFF) * RUN_FRAMES) >> 16);
	const runner_frame_t * const drawn = &_runners->frames[character][frame];

	if (!track_point_get(&point, ahead, runner->across, runner->up)) {
		return;
	}

	thing_t * const thing = _thing_add(&point, drawn->faces_count, OVER_ROAD);

	if (thing != NULL) {
		thing->runner = drawn;
	}
}

#define TAILS_AHEAD	FIX16(-0.7)
#define RING_SIZE	FIX16(0.72)
#define RING_UP		FIX16(0.45)
#define BOMB_SIZE	FIX16(0.95)
#define BOMB_UP		FIX16(0.42)
#define SHADOW_SIZE	FIX16(0.85)

/* What was taken last at one depth is under: so the players go before the shadows. */
static void
_things_take(uint32_t field)
{
	const int32_t at = chase.along / TRACK_LENGTH;
	const uint32_t ring = ART_RING0 + ((field / 5) % ART_RING_FRAMES);

	_things_count = 0;
	if ((chase.hurt == 0) || ((field & 2) == 0)) {
		_runner_add(0, &chase.sonic, 0, chase.legs);
	}
	_runner_add(1, &chase.tails, TAILS_AHEAD, chase.legs + 0x5000);
	_picture_add(0, chase.sonic.across, 0, ART_SHADOW, COLOURS_SHADOW, SHADOW_SIZE);
	_picture_add(TAILS_AHEAD, chase.tails.across, 0, ART_SHADOW, COLOURS_SHADOW, SHADOW_SIZE);
	for (uint32_t i = 0; i < CHASE_BURSTS; i++) {
		const chase_thing_t * const burst = &chase.bursts[i];

		if (burst->on) {
			_picture_add(burst->ahead, burst->across, burst->up, ART_BURST0 + (burst->steps / 6), COLOURS_BURST, FIX16(1.2) + (burst->steps * FIX16(0.05)));
		}
	}
	for (uint32_t i = 0; i < CHASE_BOMBS; i++) {
		const chase_thing_t * const bomb = &chase.bombs[i];

		if (bomb->on) {
			_picture_add(bomb->ahead, bomb->across, bomb->up + BOMB_UP, ART_BOMB, COLOURS_BOMB, BOMB_SIZE);
			_picture_add(bomb->ahead, bomb->across, 0, ART_SHADOW, COLOURS_SHADOW, SHADOW_SIZE);
		}
	}
	for (int32_t s = -1; s < (TRACK_AHEAD - 1); s++) {
		const track_things_t * const things = &track_things[(uint32_t)(at + s + TRACK_SEGMENTS) % TRACK_SEGMENTS];

		if ((things->rings | things->bombs) == 0) {
			continue;
		}

		const fix16_t ahead = ((at + s) * TRACK_LENGTH) - chase.along;

		for (uint32_t lane = 0; lane < TRACK_LANES; lane++) {
			if ((things->rings & (1U << lane)) != 0) {
				_picture_add(ahead, track_lane_get(lane), RING_UP, ring, COLOURS_RING, RING_SIZE);
			}
			if ((things->bombs & (1U << lane)) != 0) {
				_picture_add(ahead, track_lane_get(lane), BOMB_UP, ART_BOMB, COLOURS_BOMB, BOMB_SIZE);
			}
		}
	}
}

/* Returns how many meshes there are to draw. */
static uint32_t
_raider_place(uint32_t field)
{
	fix16_t sine, cosine;
	const fix16_vec3_t * const right = track_right_get(chase.gap);

	fix16_sincos((angle_t)(field * 900), &sine, &cosine);
	if (((chase.stage == CHASE_CAUGHT) && (chase.steps > 150)) ||
	    !track_point_get(&_raider_world.translation, chase.gap, chase.raider_across, RAIDER_UP + fix16_mul(sine, RAIDER_BOB))) {
		return ROAD_MESHES;
	}
	_raider_world.rotation.row[0] = (fix16_vec3_t){ .x = right->x, .z = -right->z };
	_raider_world.rotation.row[1] = (fix16_vec3_t){ .y = FIX16(1.0) };
	_raider_world.rotation.row[2] = (fix16_vec3_t){ .x = right->z, .z = right->x };
	_instances[ROAD_MESHES] = (render_mesh_instance_t){
		.mesh = &_raider[((chase.raider_shaken / 4) & 1)], .world_matrix = &_raider_world
	};
	for (int32_t side = -1; side <= 1; side += 2) {
		_picture_add(chase.gap - FIX16(1.15), chase.raider_across + (side * FIX16(0.44)), RAIDER_UP + fix16_mul(sine, RAIDER_BOB), ART_FLAME0 + ((field / 2) & 1),
		    COLOURS_FLAME, RAIDER_FLAME);
	}
	_picture_add(chase.gap, chase.raider_across, 0, ART_SHADOW, COLOURS_SHADOW, FIX16(2.2));
	return ROAD_MESHES + 1;
}

static void
_picture_put(const thing_t *thing, const model_point_t *place)
{
	vdp1_cmdt_t * const cmdt = thing->cmdt;
	const art_picture_t * const picture = &art_pictures[thing->picture];
	const int32_t size = ((thing->size >> 4) * FOCAL) / (place->view.z >> 4);

	cmdt->cmd_ctrl = CTRL_SCALED;
	cmdt->cmd_pmod = PMOD_SPRITE | (thing->shadow ? PMOD_MESH : 0) | ((size < picture->width) ? PMOD_SHRINK : 0);
	cmdt->cmd_colr = (uint16_t)(thing->colours * 16);
	cmdt->cmd_srca = (uint16_t)(_characters + picture->place);
	cmdt->cmd_size = (uint16_t)(((picture->width / 8) << 8) | picture->height);
	cmdt->cmd_xa = place->x;
	cmdt->cmd_ya = place->y;
	cmdt->cmd_xb = (int16_t)size;
	cmdt->cmd_yb = (int16_t)(thing->shadow ? (size / 3) : size);
}

static void
_runner_put(const thing_t *thing, const model_point_t *place)
{
	const uint8_t * const file = (const uint8_t *)_runners, * const corners = (const uint8_t *)_places;
	const int16_t *point = (const int16_t *)&file[thing->runner->points];
	const runner_face_t *face = (const runner_face_t *)&file[thing->runner->faces];
	/* 1 at the distance of Sonic's feet, in 4.12. */
	const int32_t size = (int32_t)(((EYE_AWAY >> 4) << 12) / (place->view.z >> 4));
	const int32_t left = ((int32_t)place->x << RUNNER_SHIFT) + (1 << (RUNNER_SHIFT - 1));
	const int32_t top = ((int32_t)place->y << RUNNER_SHIFT) + (1 << (RUNNER_SHIFT - 1)) - ((RUNNER_FEET << 4) * size);
	uint32_t *to = (uint32_t *)thing->cmdt;

	for (uint32_t i = 0; i < thing->runner->points_count; i++) {
		const int32_t x = left + (*point++ * size), y = top + (*point++ * size);

		_places[i] = ((uint32_t)x & 0xFFFF0000) | ((uint32_t)y >> 16);
	}
	for (uint32_t f = thing->runner->faces_count; f > 0; f--, face++, to += sizeof(vdp1_cmdt_t) / sizeof(uint32_t)) {
		to[0] = (uint32_t)CTRL_POLYGON << 16;
		to[1] = ((uint32_t)PMOD_OPAQUE << 16) | face->colour;
		to[3] = *(const uint32_t *)&corners[face->points[0]];
		to[4] = *(const uint32_t *)&corners[face->points[1]];
		to[5] = *(const uint32_t *)&corners[face->points[2]];
		to[6] = *(const uint32_t *)&corners[face->points[3]];
	}
}

/* ---- The score ---- */

#define HUD_LETTERS	40
#define HUD_LEFT	-146
#define HUD_TOP		-100
#define LETTER_SPACE	9
#define BAR_LEFT	24
#define BAR_WIDTH	120
#define BAR_HEIGHT	8

static vdp1_cmdt_t *
_letters_put(vdp1_cmdt_t *cmdt, int32_t x, int32_t y, const char *text)
{
	for (; *text != '\0'; text++) {
		if (*text == ' ') {
			x += LETTER_SPACE;
			continue;
		}

		const char * const at = strchr(ART_LETTERS, *text);
		const art_picture_t * const picture = &art_pictures[ART_LETTER0 + (at - ART_LETTERS)];

		cmdt->cmd_ctrl = CTRL_SPRITE;
		cmdt->cmd_pmod = PMOD_SPRITE;
		cmdt->cmd_colr = (uint16_t)((((*text >= '0') && (*text <= '9')) ? COLOURS_DIGIT : COLOURS_LETTER) * 16);
		cmdt->cmd_srca = (uint16_t)(_characters + picture->place);
		cmdt->cmd_size = (uint16_t)(((picture->width / 8) << 8) | picture->height);
		cmdt->cmd_xa = (int16_t)x;
		cmdt->cmd_ya = (int16_t)y;
		x += art_letter_steps[at - ART_LETTERS];
		cmdt++;
	}
	return cmdt;
}

static vdp1_cmdt_t *
_box_put(vdp1_cmdt_t *cmdt, int32_t x, int32_t y, int32_t width, int32_t height, uint16_t colour)
{
	cmdt->cmd_ctrl = CTRL_POLYGON;
	cmdt->cmd_pmod = PMOD_OPAQUE;
	cmdt->cmd_colr = colour;
	cmdt->cmd_xa = cmdt->cmd_xd = (int16_t)x;
	cmdt->cmd_ya = cmdt->cmd_yb = (int16_t)y;
	cmdt->cmd_xb = cmdt->cmd_xc = (int16_t)(x + width - 1);
	cmdt->cmd_yc = cmdt->cmd_yd = (int16_t)(y + height - 1);
	return cmdt + 1;
}

static uint32_t
_letters_count(const char *text)
{
	uint32_t count = 0;

	for (; *text != '\0'; text++) {
		count += (*text != ' ') ? 1 : 0;
	}
	return count;
}

static int32_t
_letters_width(const char *text)
{
	int32_t width = 0;

	for (; *text != '\0'; text++) {
		width += (*text == ' ') ? LETTER_SPACE : art_letter_steps[strchr(ART_LETTERS, *text) - ART_LETTERS];
	}
	return width;
}

static void
_score_put(void)
{
	char rings[] = "RINGS 000";
	const char * const message = (chase.stage == CHASE_CAUGHT) ? "GOT IT!" : ((chase.steps < 130) ? "CATCH IT!" : "");
	const uint32_t shown = (chase.rings > 999) ? 999 : chase.rings;
	/* How near the raider is. */
	const int32_t near = (int32_t)(BAR_WIDTH - 4) - (((chase.gap >> 16) * (BAR_WIDTH - 4)) / (CHASE_GAP_MOST >> 16));

	rings[6] = (char)('0' + (shown / 100));
	rings[7] = (char)('0' + ((shown / 10) % 10));
	rings[8] = (char)('0' + (shown % 10));

	const uint32_t count = _letters_count(rings) + _letters_count(message) + 2 + chase.raider_hits + ((near > 0) ? 1 : 0);
	vdp1_cmdt_t *cmdt = render_cmdts_take(count, HUD_DEPTH);

	if (cmdt == NULL) {
		return;
	}
	cmdt = _letters_put(cmdt, HUD_LEFT, HUD_TOP, rings);
	cmdt = _letters_put(cmdt, -_letters_width(message) / 2, -54, message);
	cmdt = _box_put(cmdt, BAR_LEFT - 2, HUD_TOP + 2, BAR_WIDTH + 4, BAR_HEIGHT + 4, RGB1555(1, 31, 31, 31).raw);
	cmdt = _box_put(cmdt, BAR_LEFT, HUD_TOP + 4, BAR_WIDTH, BAR_HEIGHT, RGB1555(1, 4, 2, 9).raw);
	if (near > 0) {
		cmdt = _box_put(cmdt, BAR_LEFT + 2, HUD_TOP + 6, near, BAR_HEIGHT - 4, (chase.gap < FIX16(8.0)) ? RGB1555(1, 31, 10, 4).raw : RGB1555(1, 31, 25, 6).raw);
	}
	for (uint32_t i = 0; i < chase.raider_hits; i++) {
		cmdt = _box_put(cmdt, (BAR_LEFT + BAR_WIDTH) - 8 - ((int32_t)i * 12), HUD_TOP + 18, 8, 5, RGB1555(1, 28, 6, 8).raw);
	}
}

void
scene_draw(uint32_t field)
{
	track_place(chase.along);
	_camera_place();
	_road_place();
	/* Taken first, it is over all. */
	_score_put();
	_things_take(field);

	const uint32_t meshes = _raider_place(field);

	/* The second CPU has the meshes, and this one what stands on the road. */
	render_meshes_post(_instances, meshes);
	_things_model.points_count = _things_count;
	(void)model_points_place(&_things_model, &_things_view);
	for (uint32_t i = 0; i < _things_count; i++) {
		if (_things[i].runner != NULL) {
			_runner_put(&_things[i], &_things_places[i]);
		} else {
			_picture_put(&_things[i], &_things_places[i]);
		}
	}
	render_meshes_wait();
}
