/**
 *    Name:        window.c
 *    Description: The disc maker's window: the inputs and their state (Sonic Mania's models, the demo's programs - the folder saturn beside
 *                 the tool -, the output folder), the models dropped on it, a button for the page they are downloaded from, one for the
 *                 output folder and one (or Enter) that makes the disc (make_disc.c)
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 *    Started with nothing (a double click), the tool opens this window. Under each input is its place: the path the player gave, or for a
 *    default where the tool looks ("beside this tool"), never a folder of the computer's own, which a picture of the window would show.
 *    Each state is looked at again when the window comes back to the front. The disc is made by make_disc, as the command line makes it, on a
 *    thread of its own; when the window is closed then, it waits out of sight for the disc to be written. Its letters are Kenney Mini's
 *    (letters.c, font.bmp beside the tool). On Windows the console the tool is started with is closed when it is the tool's own.
 */
#define SDL_MAIN_HANDLED    /* (the tool's main is main.c's, a console program's) */

#include "window.h"
#include "folder_dialog.h"
#include "make_disc.h"
#include "models.h"
#include "letters.h"

#ifdef _WIN32
#include <windows.h>    /* (the console's calls) */
#endif

#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED    /* (the tool's own main, main.c's: a console program) */
#include <SDL3/SDL_main.h>

#include <stdio.h>
#include <string.h>

#define WINDOW_TITLE     DISC_TOOL
#define WINDOW_WIDTH     800
#define WINDOW_HEIGHT    400
#define MARGIN           24
#define TITLE_TOP        24
#define ROWS_TOP         116
#define ROW_HEIGHT       44
#define LINE_GAP         4
#define BUTTONS_TOP      256
#define BUTTON_WIDTH     240
#define BUTTON_HEIGHT    36
#define BUTTON_GAP       16
#define STATUS_TOP       312
#define BAR_WIDTH        480
#define BAR_HEIGHT       6
#define BAR_EVERY        40      /* milliseconds between two of the bar's frames while it works */
#define BAR_ROUND        1600    /* milliseconds for its block to go across */
#define LETTER_SPACING   2       /* letters.c's pixels between two characters */
#define BESIDE_TOOL      "beside this tool"

#ifdef _WIN32
#define SEPARATOR "\\"
#else
#define SEPARATOR "/"
#endif

enum
{
	MODELS_ROW,
	PROGRAMS_ROW,
	OUT_ROW,
	ROWS
};

enum
{
	WAITING,
	MAKING,
	MADE,
	FAILED
};

enum
{
	NO_BUTTON = -1,
	PAGE_BUTTON,
	FOLDER_BUTTON,
	MAKE_BUTTON,
	BUTTONS
};

typedef struct
{
	char line[128];               /* its name and its state: "The demo's programs: found" */
	char place[DISC_PATH_SIZE + 16];    /* where it is: the player's path, or where a default is looked for */
	int good;
} input_row;

typedef struct
{
	SDL_Window *window;
	SDL_Renderer *renderer;
	SDL_Cursor *arrow, *hand;
	letters font;
	char here[DISC_PATH_SIZE];     /* the tool's folder, with its separator: the defaults' */
	int here_unnamed;              /* its name has letters the C library cannot open: nothing beside it is found */
	disc_inputs given;             /* what the player gave: files dropped, the folder chosen */
	disc_inputs inputs;            /* those and the defaults: what the next disc is made of */
	input_row rows[ROWS];
	int phase, hover, pressed, no_dialog;
	char note[96];                /* what the folder's button had to say */
	Uint32 started;               /* SDL_GetTicks when it started making the disc */
	/* the thread that makes it: its own copy of the inputs, what it says as it goes and at the end */
	SDL_Thread *thread;
	disc_inputs making;
	disc_outcome outcome;
	char made_place[DISC_PATH_SIZE + 32];    /* where the disc goes, as its row says it */
	int made;
	void *step;                   /* the step it is at (a const char *), SDL_SetAtomicPointer's */
	SDL_AtomicInt done;
} tool_window;

static tool_window tool;

/* The window's own handle, the folder dialog's owner (Windows'; NULL elsewhere) */
static void *window_handle(SDL_Window *window)
{
#ifdef _WIN32
	void *handle = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);

	if (handle)
		return handle;
#else
	(void)window;
#endif
	return NULL;
}

/* ---- the inputs' state ---- */

static void set_row(input_row *row, const char *name, const char *place, const char *problem, const char *good)
{
	snprintf(row->line, sizeof(row->line), "%s: %s", name, problem ? problem : good);
	snprintf(row->place, sizeof(row->place), "%s", place);
	row->good = problem == NULL;
}

/* The inputs again (the player's, the defaults for the rest) and what each is now */
static void refresh(void)
{
	disc_inputs *const inputs = &tool.inputs;

	*inputs = tool.given;
	disc_defaults(inputs, tool.here);
	set_row(&tool.rows[MODELS_ROW], "Sonic Mania's 3D models of Sonic and Tails",
		tool.given.models[0] ? inputs->models : "the folder " DISC_MODELS ", or their .zips, " BESIDE_TOOL,
		models_problem(inputs->models), "found");
	set_row(&tool.rows[PROGRAMS_ROW], "The demo's programs",
		tool.given.programs[0] ? inputs->programs : "the folder " DISC_PROGRAMS ", " BESIDE_TOOL,
		disc_programs_problem(inputs->programs), "found");
	set_row(&tool.rows[OUT_ROW], "Output folder (your drive emulator's SD card, or any)", tool.given.out[0] ? inputs->out : BESIDE_TOOL,
		disc_folder_exists(inputs->out) ? NULL : "not found", DISC_FOLDER " goes here");
}

/* ---- drawing ---- */

/* A line's width at scale 1, as letters_draw lays it out */
static int line_width(const char *text)
{
	int width = 0;

	for (; *text; text++)
		if (*text >= 0x20 && *text <= 0x7E)
			width += tool.font.widths[*text - 0x20] + LETTER_SPACING;
	return width > 0 ? width - LETTER_SPACING : 0;
}

/* 'text' in 'width' pixels: when it is wider, its end after "..." (a path's file is at its end) */
static const char *fitted(const char *text, int width, char *out, size_t size)
{
	const int dots = line_width("...") + LETTER_SPACING;
	int left = line_width(text);

	if (left <= width)
		return text;
	for (; *text && dots + left > width; text++)
		if (*text >= 0x20 && *text <= 0x7E)
			left -= tool.font.widths[*text - 0x20] + LETTER_SPACING;
	snprintf(out, size, "...%s", text);
	return out;
}

static void fill(int r, int g, int b, const SDL_Rect *box)
{
	SDL_FRect fbox;

	SDL_RectToFRect(box, &fbox);
	SDL_SetRenderDrawColor(tool.renderer, (Uint8)r, (Uint8)g, (Uint8)b, 255);
	SDL_RenderFillRect(tool.renderer, &fbox);
}

static SDL_Rect button_box(int button)
{
	SDL_Rect box;

	box.w = BUTTON_WIDTH;
	box.h = BUTTON_HEIGHT;
	box.x = (WINDOW_WIDTH - BUTTONS * BUTTON_WIDTH - (BUTTONS - 1) * BUTTON_GAP) / 2
		+ button * (BUTTON_WIDTH + BUTTON_GAP);
	box.y = BUTTONS_TOP;
	return box;
}

static int button_at(int x, int y)
{
	for (int button = 0; button < BUTTONS; button++)
	{
		const SDL_Rect box = button_box(button);
		const SDL_Point point = { x, y };

		if (SDL_PointInRect(&point, &box))
			return button;
	}
	return NO_BUTTON;
}

/* Nothing works while the disc is made; the folder's button, when the system has no folder dialog */
static int button_works(int button)
{
	return button != NO_BUTTON && tool.phase != MAKING && !(button == FOLDER_BUTTON && tool.no_dialog);
}

static void draw_button(int button, const char *label)
{
	const SDL_Rect box = button_box(button);
	const int works = button_works(button), lit = works && tool.hover == button;
	SDL_Color text = { 255, 255, 255, 255 };

	if (!works)
	{
		fill(52, 62, 110, &box);
		text.r = 150;
		text.g = 160;
		text.b = 200;
	}
	else if (button == MAKE_BUTTON)
	{
		/* (the one Enter presses: yellow) */
		if (lit)
			fill(255, 236, 140, &box);
		else
			fill(255, 210, 60, &box);
		text.r = 16;
		text.g = 24;
		text.b = 64;
	}
	else if (lit)
		fill(84, 116, 224, &box);
	else
		fill(48, 76, 170, &box);
	letters_draw(tool.renderer, &tool.font, label, box.y + (box.h - LETTERS_CELL) / 2, 1, text, 2 * box.x + box.w);
}

/* While it works: a block going across a bar, below the step it is at */
static void draw_bar(int y)
{
	const Uint32 into = (Uint32)(SDL_GetTicks() - tool.started) % BAR_ROUND;
	SDL_Rect bar, block;

	bar.w = BAR_WIDTH;
	bar.h = BAR_HEIGHT;
	bar.x = (WINDOW_WIDTH - BAR_WIDTH) / 2;
	bar.y = y;
	fill(40, 52, 110, &bar);
	block = bar;
	block.w = BAR_WIDTH / 5;
	block.x = bar.x + (int)(into * (Uint32)(BAR_WIDTH - block.w) / BAR_ROUND);
	fill(255, 210, 60, &block);
}

static void draw(void)
{
	const SDL_Color white = { 255, 255, 255, 255 }, yellow = { 255, 220, 64, 255 }, red = { 255, 110, 90, 255 };
	const int width = WINDOW_WIDTH - 2 * MARGIN;
	char line[160], shorter[DISC_PATH_SIZE + 160];
	const char *first, *second = NULL, *third = NULL;
	SDL_Color colour = white;
	int y = ROWS_TOP;

	/* (a hand over a button that works) */
	if (tool.hand && tool.arrow)
		SDL_SetCursor(button_works(tool.hover) ? tool.hand : tool.arrow);
	SDL_SetRenderDrawColor(tool.renderer, 16, 24, 64, 255);
	SDL_RenderClear(tool.renderer);
	letters_draw(tool.renderer, &tool.font, DISC_TOOL, TITLE_TOP, 3, yellow, WINDOW_WIDTH);
	letters_draw(tool.renderer, &tool.font, "A chase in 3D for the Sega Saturn: the disc, made on your computer",
		TITLE_TOP + LETTERS_CELL * 3 + 12, 1, white, WINDOW_WIDTH);
	for (int row = 0; row < ROWS; row++)
	{
		letters_draw(tool.renderer, &tool.font, tool.rows[row].line, y, 1, tool.rows[row].good ? yellow : red,
			WINDOW_WIDTH);
		letters_draw(tool.renderer, &tool.font, fitted(tool.rows[row].place, width, shorter, sizeof(shorter)),
			y + LETTERS_CELL + LINE_GAP, 1, white, WINDOW_WIDTH);
		y += ROW_HEIGHT;
	}
	draw_button(PAGE_BUTTON, "Where to get the models");
	draw_button(FOLDER_BUTTON, tool.no_dialog ? "No folder dialog here" : "Output folder");
	draw_button(MAKE_BUTTON, tool.phase == MAKING ? "Making the disc..." : "Make the disc");

	/* below the buttons: what it is doing, what it made or what failed */
	if (tool.phase == MAKING)
	{
		const char *const step = (const char *)SDL_GetAtomicPointer(&tool.step);

		snprintf(line, sizeof(line), "Making the disc: %s", step ? step : "starting");
		first = line;
		colour = yellow;
	}
	else if (tool.phase == MADE)
	{
		snprintf(line, sizeof(line), "The disc is made: " DISC_FOLDER ".cue and its image");
		first = line;
		second = tool.made_place;
		third = DISC_NEXT;
		colour = yellow;
	}
	else if (tool.phase == FAILED)
	{
		first = tool.outcome.what;
		second = tool.outcome.detail;
		third = tool.outcome.advice;
		colour = red;
	}
	else if (tool.note[0])
	{
		first = tool.note;
		colour = red;
	}
	else if (tool.here_unnamed)
	{
		first = "The name of this tool's folder has letters it cannot use";
		second = "Move the folder to one with plain letters in its name";
		colour = red;
	}
	else if (!tool.rows[PROGRAMS_ROW].good)
		first = DISC_ADVICE_PROGRAMS;
	else if (!tool.rows[MODELS_ROW].good)
	{
		first = "Download Sonic's and Tails's models and drop the .zips on this window";
		second = DISC_MODELS_URL;
		third = "They are SEGA's and don't come with this tool";
	}
	else
		first = "Enter makes the disc";
	letters_draw(tool.renderer, &tool.font, first, STATUS_TOP, 1, colour, WINDOW_WIDTH);
	if (tool.phase == MAKING)
		draw_bar(STATUS_TOP + LETTERS_CELL + LINE_GAP * 3);
	else
	{
		if (second && second[0])
			letters_draw(tool.renderer, &tool.font, fitted(second, width, shorter, sizeof(shorter)),
				STATUS_TOP + LETTERS_CELL + LINE_GAP, 1, white, WINDOW_WIDTH);
		if (third && third[0])
			letters_draw(tool.renderer, &tool.font, third, STATUS_TOP + 2 * (LETTERS_CELL + LINE_GAP), 1, white,
				WINDOW_WIDTH);
	}
	SDL_RenderPresent(tool.renderer);
}

/* ---- what the buttons do ---- */

static void told_step(void *context, const char *step)
{
	(void)context;
	SDL_SetAtomicPointer(&tool.step, (void *)step);
}

static int making_thread(void *context)
{
	(void)context;
	tool.made = make_disc(&tool.making, NULL, told_step, NULL, &tool.outcome);
	SDL_SetAtomicInt(&tool.done, 1);
	return 0;
}

static void start_making(void)
{
	if (tool.phase == MAKING)
		return;
	refresh();
	tool.making = tool.inputs;
	if (tool.given.out[0])
		snprintf(tool.made_place, sizeof(tool.made_place), "%s" DISC_FOLDER, tool.making.out);
	else
		snprintf(tool.made_place, sizeof(tool.made_place), DISC_FOLDER ", " BESIDE_TOOL);
	memset(&tool.outcome, 0, sizeof(tool.outcome));
	SDL_SetAtomicPointer(&tool.step, NULL);
	SDL_SetAtomicInt(&tool.done, 0);
	tool.note[0] = '\0';
	tool.started = (Uint32)SDL_GetTicks();
	tool.phase = MAKING;
	if (!(tool.thread = SDL_CreateThread(making_thread, DISC_TOOL, NULL)))
	{
		snprintf(tool.outcome.what, sizeof(tool.outcome.what), "Making the disc cannot start");
		tool.phase = FAILED;
	}
}

static void end_making(void)
{
	SDL_WaitThread(tool.thread, NULL);
	tool.thread = NULL;
	tool.phase = tool.made ? MADE : FAILED;
	refresh();
}

static void choose_folder(void)
{
	char chosen[DISC_PATH_SIZE - sizeof(DISC_FOLDER) - 2];    /* (room for its separator and DISC_FOLDER after it) */
	int got;

	got = folder_dialog(window_handle(tool.window), tool.inputs.out, chosen, sizeof(chosen));
	SDL_PumpEvents();
	SDL_FlushEvents(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_WHEEL);    /* (what the mouse did over the dialog) */
	tool.pressed = NO_BUTTON;
	tool.note[0] = '\0';
	if (got == FOLDER_NO_DIALOG)
		tool.no_dialog = 1;    /* (the button says so; the folder stays as it was) */
	else if (got == FOLDER_UNUSABLE)
		snprintf(tool.note, sizeof(tool.note), "The folder chosen cannot be used");
	else if (got == FOLDER_CHOSEN)
	{
		const size_t length = strlen(chosen);
		const int ends = length > 0 && (chosen[length - 1] == '/' || chosen[length - 1] == '\\');

		snprintf(tool.given.out, sizeof(tool.given.out), "%s%s", chosen, ends ? "" : SEPARATOR);
		tool.phase = WAITING;
	}
	refresh();
}

static void press(int button)
{
	if (!button_works(button))
		return;
	if (button == PAGE_BUTTON)
	{
		if (!SDL_OpenURL(DISC_MODELS_URL))
			snprintf(tool.note, sizeof(tool.note), "The page cannot be opened from here");
	}
	else if (button == FOLDER_BUTTON)
		choose_folder();
	else
		start_making();
}

/* Started from Explorer the console is the tool's own: it closes, and the window stays. From a command line
   it is the command line's, and stays */
static void close_own_console(void)
{
#ifdef _WIN32
	DWORD processes[2];

	if (GetConsoleProcessList(processes, 2) == 1)
		FreeConsole();
#endif
}

static void close_window(void)
{
	if (tool.hand)
		SDL_DestroyCursor(tool.hand);
	if (tool.arrow)
		SDL_DestroyCursor(tool.arrow);
	letters_free(&tool.font);
	if (tool.renderer)
		SDL_DestroyRenderer(tool.renderer);
	if (tool.window)
		SDL_DestroyWindow(tool.window);
	SDL_Quit();
}

int disc_window(const char *here)
{
	const char *base;
	int running = 1;

	SDL_SetMainReady();
	if (!SDL_Init(SDL_INIT_VIDEO))
		return -1;
	memset(&tool, 0, sizeof(tool));
	tool.hover = tool.pressed = NO_BUTTON;
	base = SDL_GetBasePath();
	snprintf(tool.here, sizeof(tool.here), "%s", here);
	tool.here_unnamed = !here[0];
	tool.window = SDL_CreateWindow(WINDOW_TITLE, WINDOW_WIDTH, WINDOW_HEIGHT, SDL_WINDOW_HIDDEN);
	tool.renderer = tool.window ? SDL_CreateRenderer(tool.window, NULL) : NULL;
	if (!tool.renderer || !letters_load(tool.renderer, base, &tool.font))
	{
		close_window();
		return -1;
	}
	tool.arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
	tool.hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
	SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
	refresh();
	SDL_ShowWindow(tool.window);
	close_own_console();
	draw();
	while (running)
	{
		SDL_Event event;
		const int making = tool.phase == MAKING;
		const int got = making ? SDL_WaitEventTimeout(&event, BAR_EVERY) : SDL_WaitEvent(&event);

		if (making && SDL_GetAtomicInt(&tool.done))
		{
			end_making();
			draw();
		}
		if (!got)
		{
			if (!making)
				break;     /* (SDL's events failed) */
			if (tool.phase == MAKING)
				draw();    /* (the bar's next frame) */
			continue;
		}
		if (event.type == SDL_EVENT_QUIT)
			running = 0;
		else if (event.type == SDL_EVENT_DROP_FILE)
		{
			if (tool.phase != MAKING)
			{
				char path[DISC_PATH_SIZE];

				tool.note[0] = '\0';
				if (disc_native_path(event.drop.data, path, sizeof(path)))
					disc_take_dropped(&tool.given, path);
				else
					snprintf(tool.note, sizeof(tool.note), "What you dropped has letters in its name this tool cannot use");
				tool.phase = WAITING;
				refresh();
				draw();
			}
		}
		else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat
			&& (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER))
		{
			press(MAKE_BUTTON);
			draw();
		}
		else if (event.type == SDL_EVENT_MOUSE_MOTION)
		{
			const int hover = button_at((int)event.motion.x, (int)event.motion.y);

			if (hover != tool.hover)
			{
				tool.hover = hover;
				draw();
			}
		}
		else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT)
			tool.pressed = button_at((int)event.button.x, (int)event.button.y);
		else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
		{
			const int button = button_at((int)event.button.x, (int)event.button.y);

			if (button != NO_BUTTON && button == tool.pressed)
				press(button);
			tool.pressed = NO_BUTTON;
			draw();
		}
		else if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST)
		{
			/* (any event of the window's: SDL 3 has each as an event of its own) */
			if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED && tool.phase != MAKING)
				refresh();
			else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
				tool.hover = NO_BUTTON;
			draw();
		}
	}
	if (tool.thread)
	{
		/* (closed while it works: the disc is finished out of sight) */
		SDL_HideWindow(tool.window);
		SDL_WaitThread(tool.thread, NULL);
	}
	close_window();
	return 0;
}
