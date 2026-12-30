/**
 *    Name:        main.c
 *    Description: Demo TT16bits: the demo's Sega Saturn disc (a cue and its image), made on the player's computer from the demo's programs and
 *                 the player's copy of Sonic Mania's models
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 *    Usage: "Demo TT16bits" [--models FOLDER] [--saturn FOLDER] [--out FOLDER]
 *           "Demo TT16bits" --runners FOLDER RUNNERS.BIN
 *
 *    The disc is made in make_disc.c. By default the models are in the folder mania beside the tool, or as they were downloaded beside it, the
 *    demo's programs in the folder saturn beside it, and the disc (the folder DemoTT16) is written beside it. What is dropped on the tool is
 *    the models; started so, its console waits for Enter at the end. Started with nothing (a double click) it opens its window (window.c).
 *    With --runners it writes RUNNERS.BIN alone, for the build's own disc.
 */
#include "make_disc.h"
#include "models.h"

#ifdef DEMO_MAKER_WINDOW
#include "window.h"
#endif

#include <stdio.h>
#include <string.h>

static int waits;    /* started without options (a double click, files dropped on it): it waits for Enter */

static int finish(int code)
{
	if (waits)
	{
		printf("\nPress Enter to close.\n");
		(void)getchar();
	}
	return code;
}

int main(int argc, char **argv)
{
	char here[DISC_PATH_SIZE];
	disc_inputs inputs;
	disc_outcome outcome;

	if (argc == 4 && strcmp(argv[1], "--runners") == 0)
	{
		char wrong[1024];

		if (models_make(argv[2], argv[3], wrong, sizeof(wrong)))
			return 0;
		fprintf(stderr, "%s\n", wrong);
		return 1;
	}
	memset(&inputs, 0, sizeof(inputs));
	waits = 1;
	disc_own_folder(here, sizeof(here));
#ifdef DEMO_MAKER_WINDOW
	if (argc < 2)
	{
		const int code = disc_window(here);

		if (code >= 0)
			return code;
	}
#endif
	for (int at = 1; at < argc; at++)
	{
		char *target = NULL;

		if (argv[at][0] == '-')
			waits = 0;    /* (a command line: the window is someone's console) */
		else
		{
			disc_take_dropped(&inputs, argv[at]);    /* (dropped on the tool: the models) */
			continue;
		}
		if (strcmp(argv[at], "--models") == 0)
			target = inputs.models;
		else if (strcmp(argv[at], "--" DISC_PROGRAMS) == 0)
			target = inputs.programs;
		else if (strcmp(argv[at], "--out") == 0)
			target = inputs.out;
		if (!target || at + 1 >= argc)
		{
			fprintf(stderr, "Usage: " DISC_TOOL " [--models FOLDER] [--" DISC_PROGRAMS " FOLDER] [--out FOLDER]\n"
				"  --models  Sonic Mania's 3D models of Sonic and Tails, a folder or a .zip of .DAE files, from\n"
				"            " DISC_MODELS_URL "\n"
				"            (by default the folder " DISC_MODELS " beside this tool, or their .zips beside it)\n"
				"  --" DISC_PROGRAMS "  the demo's programs (by default the folder " DISC_PROGRAMS " beside this tool)\n"
				"  --out     the folder " DISC_FOLDER " goes in, with " DISC_FOLDER ".cue and its image: your\n"
				"            drive emulator's SD card, or any (by default beside this tool)\n");
			return 2;
		}
		snprintf(target, DISC_PATH_SIZE, "%s", argv[++at]);
	}
	printf(DISC_TOOL ": a chase in 3D for the Sega Saturn\n\n");
	disc_defaults(&inputs, here);
	if (!make_disc(&inputs, stdout, NULL, NULL, &outcome))
	{
		fflush(stdout);
		fprintf(stderr, "\n%s%s%s\n", outcome.what, outcome.detail[0] ? ": " : "", outcome.detail);
		if (outcome.advice[0])
			fprintf(stderr, "%s\n", outcome.advice);
		return finish(1);
	}
	printf("\n" DISC_NEXT ",\nor burn " DISC_FOLDER ".cue to a CD-R.\n");
	return finish(0);
}
