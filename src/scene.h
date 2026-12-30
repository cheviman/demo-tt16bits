/**
 *    Name:         scene.h
 *    Description:  The chase's picture: the road and the raider on libmic3d, drawn by the second CPU, and over them the runners, the rings, the
 *                  bombs and the score, that are commands of its lists written by the first one meanwhile.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <stdint.h>

/* The most of a picture: what is over it isn't drawn. */
#define SCENE_THINGS	96

/* Once: `runners` is RUNNERS.BIN, that stays there. */
void scene_init(const void *runners);
/* The picture of the chase as it is, ready to be sent: `field` counts the screen's. */
void scene_draw(uint32_t field);
