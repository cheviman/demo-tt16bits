/**
 *    Name:         track.c
 *    Description:  See track.h.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#include "track.h"

#include <string.h>

/* The course, in pieces: how many segments, and how much each of them turns to the right and climbs at the piece's middle, in 65536ths of a
 * turn. It goes in and out of a piece little by little. */
typedef struct piece {
	uint16_t segments;
	int16_t turn, climb;
} piece_t;

static const piece_t _pieces[] = {
	{ 40, 0, 0 }, { 48, 420, 0 }, { 24, 0, 170 }, { 24, 0, -170 }, { 56, -470, 60 }, { 24, 0, -120 }, { 40, 520, 0 }, { 32, 0, 220 },
	{ 40, -300, -160 }, { 24, 0, -96 }, { 48, -560, 0 }, { 32, 260, 140 }, { 32, 260, -140 }, { 56, 480, 0 }, { 24, 0, 200 }, { 24, 0, -200 },
	{ 48, -420, 0 }, { 24, 0, 0 }
};
#define PIECES		(sizeof(_pieces) / sizeof(_pieces[0]))
/* How far the road leans into its bends: its side's fall for each 65536th that a segment turns. */
#define LEAN		40

/* Rows of things: from a segment on, one each `step`, `count` of them, that begin in a lane and go to the side. */
typedef struct row {
	uint8_t from, step, count;
	int8_t lane, aside;
	bool bombs;
} row_t;

/* A stretch of the course, that is there again with its sides changed. */
#define STRETCH		80
static const row_t _rows[] = {
	{ 10, 1, 6, 2, 0, false }, { 19, 1, 4, 0, 1, false }, { 26, 0, 3, 0, 2, true }, { 30, 1, 5, 3, 0, false }, { 38, 0, 2, 1, 1, true },
	{ 41, 1, 5, 4, -1, false }, { 48, 0, 4, 0, 1, true }, { 52, 1, 4, 4, 0, false }, { 58, 0, 5, 0, 1, false }, { 62, 3, 3, 1, 1, true },
	{ 72, 1, 6, 2, 0, false }
};

static int16_t _turns[TRACK_SEGMENTS], _climbs[TRACK_SEGMENTS];
static uint16_t _headings[TRACK_SEGMENTS];
static int16_t _slopes[TRACK_SEGMENTS];
static track_things_t _all[TRACK_SEGMENTS];
static angle_t _heading, _climb;
static fix16_t _part;

track_node_t track_nodes[TRACK_NODES];
track_things_t track_things[TRACK_SEGMENTS];

static void
_things_make(void)
{
	memset(_all, 0, sizeof(_all));
	for (uint32_t stretch = 0; stretch < (TRACK_SEGMENTS / STRETCH); stretch++) {
		for (uint32_t r = 0; r < (sizeof(_rows) / sizeof(_rows[0])); r++) {
			const row_t * const row = &_rows[r];

			for (uint32_t i = 0; i < row->count; i++) {
				uint32_t lane = (uint32_t)(row->lane + (row->aside * (int32_t)i)) % TRACK_LANES;
				track_things_t * const at = &_all[(stretch * STRETCH) + row->from + (row->step * i)];

				lane = ((stretch & 1) != 0) ? (TRACK_LANES - 1 - lane) : lane;
				if (row->bombs) {
					at->bombs |= 1U << lane;
				} else {
					at->rings |= 1U << lane;
				}
			}
		}
	}
}

void
track_init(void)
{
	uint32_t s = 0;
	int32_t heading = 0, slope = 0;

	for (uint32_t p = 0; p < PIECES; p++) {
		const piece_t * const piece = &_pieces[p];
		const uint32_t ease = piece->segments / 4;

		for (uint32_t i = 0; (i < piece->segments) && (s < TRACK_SEGMENTS); i++, s++) {
			const uint32_t last = piece->segments - 1 - i, in = (i < last) ? i : last;
			const int32_t part = (in < ease) ? (int32_t)in : (int32_t)ease;

			_turns[s] = (int16_t)((piece->turn * part) / (int32_t)ease);
			_climbs[s] = (int16_t)((piece->climb * part) / (int32_t)ease);
		}
	}
	for (s = 0; s < TRACK_SEGMENTS; s++) {
		_headings[s] = (uint16_t)heading;
		_slopes[s] = (int16_t)slope;
		heading += _turns[s];
		/* It goes back to the level by itself, so that the course's end meets its start. */
		slope += _climbs[s] - (slope / 24);
	}
	_things_make();
	track_things_reset();
}

void
track_things_reset(void)
{
	memcpy(track_things, _all, sizeof(track_things));
}

static inline uint32_t
_segment_wrap(int32_t s)
{
	return (uint32_t)((s < 0) ? (s + TRACK_SEGMENTS) : ((s >= TRACK_SEGMENTS) ? (s - TRACK_SEGMENTS) : s));
}

/* From a segment's start to the next one's: the step ahead, with that heading and slope from the player's own. */
static void
_step_get(fix16_vec3_t *step, int32_t heading)
{
	fix16_t sine, cosine;

	fix16_sincos((angle_t)heading, &sine, &cosine);
	step->x = fix16_mul(sine, TRACK_LENGTH);
	step->z = fix16_mul(cosine, TRACK_LENGTH);
}

void
track_place(fix16_t along)
{
	const int32_t at = along / TRACK_LENGTH;
	const uint32_t first = _segment_wrap(at);
	fix16_vec3_t place = { 0, 0, 0 }, step;

	_part = (fix16_t)(((along - (at * TRACK_LENGTH)) * 2) / 3);	/* of the segment, 0 to 1 */

	const int32_t turned = fix16_mul(_turns[first] << 16, _part) >> 16;
	const int32_t slope = _slopes[first] + (fix16_mul((_slopes[_segment_wrap(first + 1)] - _slopes[first]) << 12, _part) >> 12);

	_heading = (angle_t)(_headings[first] + turned);
	_climb = (angle_t)slope;

	/* The nodes ahead, and then the ones behind. The slope's part of the step is its angle: they are small. */
	for (uint32_t way = 0; way < 2; way++) {
		int32_t heading = -turned;
		int32_t s = (int32_t)first;

		_step_get(&step, heading);
		/* His segment's start is behind him. */
		place.x = -fix16_mul(step.x, _part);
		place.z = -fix16_mul(step.z, _part);
		place.y = 0;
		const fix16_t start_y = fix16_mul(fix16_mul(ANGLE2FIX(_slopes[first] - slope), TRACK_LENGTH), _part);

		place.y = start_y;
		for (int32_t n = TRACK_BEHIND; (way == 0) ? (n < TRACK_NODES) : (n >= 0); n += (way == 0) ? 1 : -1) {
			track_node_t * const node = &track_nodes[n];

			node->middle = place;
			/* The right is the step's, turned a quarter and of length one, with the bend's fall. */
			_step_get(&step, heading);
			node->right.x = (step.z * 2) / 3;
			node->right.z = -(step.x * 2) / 3;
			node->right.y = (_turns[s] - _turns[first]) * LEAN;
			if (way == 0) {
				place.x += step.x;
				place.z += step.z;
				place.y -= fix16_mul(ANGLE2FIX(_slopes[s] - slope), TRACK_LENGTH);
				heading += _turns[s];
				s = (int32_t)_segment_wrap(s + 1);
			} else {
				s = (int32_t)_segment_wrap(s - 1);
				heading -= _turns[s];
				_step_get(&step, heading);
				place.x -= step.x;
				place.z -= step.z;
				place.y += fix16_mul(ANGLE2FIX(_slopes[s] - slope), TRACK_LENGTH);
			}
		}
	}
}

angle_t
track_heading_get(void)
{
	return _heading;
}

angle_t
track_climb_get(void)
{
	return _climb;
}

bool
track_point_get(fix16_vec3_t *point, fix16_t ahead, fix16_t across, fix16_t up)
{
	const fix16_t from = ahead + fix16_mul(_part, TRACK_LENGTH) + (TRACK_BEHIND * TRACK_LENGTH);
	const int32_t n = from / TRACK_LENGTH;

	if ((from < 0) || (n >= (TRACK_NODES - 1))) {
		return false;
	}

	const fix16_t part = ((from - (n * TRACK_LENGTH)) * 2) / 3;
	const track_node_t * const a = &track_nodes[n], * const b = &track_nodes[n + 1];

	point->x = a->middle.x + fix16_mul(b->middle.x - a->middle.x, part) + fix16_mul(a->right.x, across);
	point->y = a->middle.y + fix16_mul(b->middle.y - a->middle.y, part) + fix16_mul(a->right.y, across) - up;
	point->z = a->middle.z + fix16_mul(b->middle.z - a->middle.z, part) + fix16_mul(a->right.z, across);
	return true;
}

const fix16_vec3_t *
track_right_get(fix16_t ahead)
{
	const int32_t n = (ahead + fix16_mul(_part, TRACK_LENGTH) + (TRACK_BEHIND * TRACK_LENGTH)) / TRACK_LENGTH;

	return &track_nodes[(n < 0) ? 0 : ((n >= TRACK_NODES) ? (TRACK_NODES - 1) : n)].right;
}
