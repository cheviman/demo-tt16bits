/**
 *    Name:         track.h
 *    Description:  The chase's road: a closed course of segments, each with how much it turns and climbs, and the rings and bombs that are on
 *                  it. track_place() puts the piece that is seen round the player's place, in the player's axes: x to the right, y down and z
 *                  ahead, from the middle of the road under him.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

/* An angle in 65536ths of a turn as its radians, in 16.16: 2 pi is 6.2832. */
#define ANGLE2FIX(angle)	(((angle) * 201) / 32)

#define TRACK_SEGMENTS		640
#define TRACK_LENGTH		FIX16(1.5)	/* of a segment: two squares of the road */
#define TRACK_HALF		FIX16(3.0)	/* half of the road's width */
#define TRACK_LANES		5
#define TRACK_LANE		FIX16(1.05)
#define TRACK_BEHIND		1		/* segments that are placed behind the player, */
#define TRACK_AHEAD		40		/* and ahead */
#define TRACK_NODES		(TRACK_BEHIND + TRACK_AHEAD + 1)

/* Where a segment starts, and the road's right there. */
typedef struct track_node {
	fix16_vec3_t middle, right;
} track_node_t;

/* A bit for each lane, the leftmost the lowest: what is on a segment's start. */
typedef struct track_things {
	uint8_t rings, bombs;
} track_things_t;

extern track_node_t track_nodes[TRACK_NODES];
extern track_things_t track_things[TRACK_SEGMENTS];

/* Makes the course and its things. */
void track_init(void);
/* All of the things are back. */
void track_things_reset(void);
/* The road round a place, `along` from the start of the course. */
void track_place(fix16_t along);
/* Which way the road looks there and how much it climbs, for the sky. */
angle_t track_heading_get(void);
angle_t track_climb_get(void);
/* The place in the player's axes of what is `ahead` of him, `across` from the middle and `up` from the road: false if it isn't in the piece
 * that is placed. */
bool track_point_get(fix16_vec3_t *point, fix16_t ahead, fix16_t across, fix16_t up);
/* The road's right side there, not of length one. */
const fix16_vec3_t *track_right_get(fix16_t ahead);
static inline fix16_t
track_lane_get(uint32_t lane)
{
	return ((int32_t)lane - (TRACK_LANES / 2)) * TRACK_LANE;
}
