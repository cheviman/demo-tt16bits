/**
 *    Name:         must.h
 *    Description:  What can't go on without something stops on a red screen, and not on whatever comes after.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <stdbool.h>

#include <janus.h>

#define MUST_BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)

static inline void
must(bool good)
{
	if (good) {
		return;
	}
	vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);
	vdp2_scrn_back_color_set(MUST_BACK_VRAM, RGB1555(1, 31, 0, 0));
	vdp2_tvmd_display_set();
	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
