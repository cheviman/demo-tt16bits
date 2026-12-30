/**
 *    Name:         chase.h
 *    Description:  The chase's rules, 60 steps a second: Sonic runs by himself, goes to the sides and jumps, with Tails after him; rings make him
 *                  faster and bombs stop him; the raider flees ahead, dropping bombs, and has to be reached three times.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <janus.h>

#define CHASE_BOMBS	8	/* of the raider's, at the same time */
#define CHASE_BURSTS	4
#define CHASE_HITS	3	/* that the raider takes */
#define CHASE_GAP_MOST	FIX16(44.0)

typedef enum chase_stage {
	CHASE_RUN,
	CHASE_CAUGHT
} chase_stage_t;

typedef struct chase_runner {
	fix16_t across, up;
	bool jumping;
} chase_runner_t;

/* What is on the road, by how far ahead of Sonic it is. */
typedef struct chase_thing {
	bool on;
	uint8_t steps;
	fix16_t ahead, across, up;
} chase_thing_t;

typedef struct chase {
	chase_stage_t stage;
	uint32_t steps;			/* of the stage */
	fix16_t along, speed;
	chase_runner_t sonic, tails;
	uint32_t legs;			/* a turn of them is 65536 */
	uint32_t rings, hurt;		/* steps that he can't be hurt again */
	fix16_t gap, raider_across;
	uint32_t raider_hits, raider_shaken;
	chase_thing_t bombs[CHASE_BOMBS], bursts[CHASE_BURSTS];
} chase_t;

extern chase_t chase;

void chase_start(void);
/* A step: `aside` is -1, 0 or 1. */
void chase_step(int32_t aside, bool jump);
/* What a good player would do now. */
void chase_pilot(int32_t *aside, bool *jump);
