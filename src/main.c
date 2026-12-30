/**
 *    Name:         main.c
 *    Description:  A chase on a road over the sea, seen from behind, to try what a special stage in 3D is like on the Saturn: the screens, the pad
 *                  and the loop. It plays by itself until a button is pressed; START gives it back. Left and right, and A, B or C to jump.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 */
#include <string.h>

#include <janus.h>
#include <mic3d.h>

#include "art.h"
#include "chase.h"
#include "must.h"
#include "scene.h"
#include "track.h"

#define BACK_VRAM	VDP2_VRAM_ADDR(3, 0x1FFFE)
#define BACK_COLOUR	RGB1555(1, 2, 2, 8)
#define SKY_VRAM	VDP2_VRAM_ADDR(0, 0)
#define SKY_ROWS	512
#define SKY_WATER	64		/* the picture's last rows, that go on below it */
#define SKY_BANK	2		/* of 256 colours: the sprites have the first ones */
#define SKY_PRIORITY	2
#define SPRITE_PRIORITY	4
#define SKY_TURN	1536		/* its dots in a turn, three times its width: 216 a radian would be 1,357 */
#define HORIZON		82		/* the row that it is at on a level road */
#define CLIMB_DOTS	1357		/* that the horizon moves in a turn */
#define SCROLL_MOST	(SKY_ROWS - 224)

#define RUNNERS_FILE	"RUNNERS.BIN"
#define RUNNERS_SIZE	0xF000
#define READ_FIELDS	1200		/* a file that takes longer isn't coming */

#define STEPS_MOST	4		/* of a picture: what is over is lost */
#define OVER_STEPS	300		/* from when the raider is caught to the next chase */

static uint32_t _runners[RUNNERS_SIZE / 4];
static volatile uint32_t _fields;

static void
_field_count(void *work __unused)
{
	_fields++;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_VRAM, BACK_COLOUR);
	vdp2_tvmd_display_set();
}

static void
_file_load(const char *name, void *to, uint32_t size)
{
	cdfs_path_entry_t entry;

	must((cdfs_path_find(name, &entry) == 0) && (entry.size <= size));

	cd_read_t read = { .fad = entry.starting_fad, .length = entry.size, .buffer = to };
	const int32_t error = cd_read_start(&read);

	must((error == CD_READ_OK) && (cd_read_wait(&read, READ_FIELDS) == CD_READ_STATE_DONE));
}

static void
_sky_load(void)
{
	const vdp2_scrn_bitmap_format_t format = {
		.scroll_screen = VDP2_SCRN_NBG0,
		.ccc = VDP2_SCRN_CCC_PALETTE_256,
		.bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X512,
		.palette_base = VDP2_CRAM_ADDR(SKY_BANK * 256),
		.bitmap_base = SKY_VRAM
	};
	vdp2_vram_cycp_bank_t reads = { .raw = 0 };
	volatile uint32_t *to = (volatile uint32_t *)SKY_VRAM;
	volatile uint16_t * const colours = (volatile uint16_t *)VDP2_CRAM_ADDR(SKY_BANK * 256);

	/* 2 reads a cycle for 256 colours (ST-058-R2 table 3.3), in the two banks the bitmap takes. */
	reads.t0 = reads.t1 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
	reads.t2 = reads.t3 = reads.t4 = reads.t5 = reads.t6 = reads.t7 = VDP2_VRAM_CYCP_CPU_RW;
	for (uint32_t row = 0; row < SKY_ROWS; row++) {
		/* The last rows there and back, so that their edges meet. */
		const uint32_t past = (row - ART_SKY_HEIGHT) % (2 * SKY_WATER);
		const uint32_t from = (row < ART_SKY_HEIGHT) ? row : ((past < SKY_WATER) ? (ART_SKY_HEIGHT - 1 - past) : (ART_SKY_HEIGHT - (2 * SKY_WATER) + past));

		for (uint32_t i = 0; i < (ART_SKY_WIDTH / 4); i++) {
			*to++ = art_sky[(from * (ART_SKY_WIDTH / 4)) + i];
		}
	}
	for (uint32_t i = 0; i < 256; i++) {
		colours[i] = art_sky_colours[i];
	}
	vdp2_scrn_bitmap_format_set(&format);
	vdp2_scrn_priority_set(VDP2_SCRN_NBG0, SKY_PRIORITY);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A0, &reads);
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_A1, &reads);
	vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);
}

static void
_sky_scroll(void)
{
	const uint32_t turned = ((uint32_t)(uint16_t)track_heading_get() * SKY_TURN) >> 16;
	int32_t down = ART_SKY_HORIZON - HORIZON - ((track_climb_get() * CLIMB_DOTS) >> 16);

	down = (down < 0) ? 0 : ((down > SCROLL_MOST) ? SCROLL_MOST : down);
	vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0, fix16_int32_from((int32_t)(turned % ART_SKY_WIDTH)));
	vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0, fix16_int32_from(down));
}

int
main(void)
{
	vdp1_env_t env;

	vdp1_env_default_init(&env);
	env.color_mode = VDP1_ENV_COLOR_MODE_RGB_PALETTE;
	env.erase_color = RGB1555(0, 0, 0, 0);
	vdp1_env_set(&env);
	vdp1_sync_interval_set(-1);
	/* The next picture is made while this one is drawn: only the next list's put waits for it to be shown. */
	vdp1_sync_change_set(VDP1_SYNC_CHANGE_TOGETHER);
	vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
	vdp2_sprite_priority_set(0, SPRITE_PRIORITY);
	vdp_sync_vblank_in_set(_field_count, NULL);
	input_init();

	/* Two fields more: the CD block answers WAIT while it empties its partitions.
	 * //? cd_block_init() should wait for it (cheviman/saturn-fullset#1111). */
	must(cd_block_init() == 0);
	vdp2_tvmd_vblank_in_next_wait(2);
	_file_load(RUNNERS_FILE, _runners, sizeof(_runners));
	scene_init(_runners);
	_sky_load();
	track_init();
	chase_start();

	bool pilot = true;
	uint32_t last = _fields;

	while (true) {
		const uint32_t now = _fields;
		uint32_t steps = now - last;
		int32_t aside = 0;
		bool jump = false;

		last = now;
		steps = (steps > STEPS_MOST) ? STEPS_MOST : steps;
		input_update();

		const input_device_t * const pad = input_get(0);

		if (pad != NULL) {
			if ((pad->pressed & INPUT_START) != 0) {
				pilot = !pilot;
			} else if (pad->pressed != 0) {
				pilot = false;
			}
			aside = (((pad->held & INPUT_RIGHT) != 0) ? 1 : 0) - (((pad->held & INPUT_LEFT) != 0) ? 1 : 0);
			jump = (pad->pressed & (INPUT_A | INPUT_B | INPUT_C)) != 0;
		}
		for (uint32_t s = 0; s < steps; s++) {
			if (pilot) {
				chase_pilot(&aside, &jump);
			}
			chase_step(aside, jump);
			jump = false;
		}
		if ((chase.stage == CHASE_CAUGHT) && (chase.steps > OVER_STEPS)) {
			chase_start();
		}
		scene_draw(now);
		_sky_scroll();
		render_end();
		vdp1_sync_render();
		vdp1_sync();
		vdp2_sync();
	}
}
