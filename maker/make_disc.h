/**
 *    Name:        make_disc.h
 *    Description: The disc maker's work, for its command line and its window alike: the Saturn's disc (a cue and its
 *                 image) from its inputs, their defaults, and what the window shows of each
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 *    Paths are as the C library's fopen takes them (on Windows, in the system's code page).
 */
#ifndef DEMO_MAKER_MAKE_DISC_H
#define DEMO_MAKER_MAKE_DISC_H

#include <stddef.h>
#include <stdio.h>

#define DISC_PATH_SIZE 1100

#define DISC_TOOL     "Demo TT16bits"
#define DISC_MODELS   "mania"         /* the models' folder beside the tool */
#define DISC_MODELS_URL "https://models.spriters-resource.com/pc_computer/sonicmania/"    /* where players find them */
#define DISC_PROGRAMS "saturn"        /* the folder beside the tool: the demo's programs, built */
#define DISC_FOLDER   "DemoTT16"        /* the folder made, with DISC_FOLDER.cue and DISC_FOLDER.iso in it */

/* What the disc is made of, and where it goes */
typedef struct
{
	char programs[DISC_PATH_SIZE];    /* the demo's programs: the build's kit, the folder saturn */
	char out[DISC_PATH_SIZE];         /* the folder DISC_FOLDER goes in: the SD card of an optical drive emulator, or any */
	char models[DISC_PATH_SIZE];      /* Sonic Mania's models of Sonic and Tails: a folder or a .zip, or some with MODELS_AND between them */
} disc_inputs;

/* How making it went */
typedef struct
{
	char what[96];                           /* what failed */
	char detail[DISC_PATH_SIZE + 128];       /* what it failed on (a file, or what the part that failed tells), or "" */
	char advice[96];                         /* what the player can do about it, or "" */
	unsigned long long size;                 /* the disc's bytes, when the disc is written */
	char cue[DISC_PATH_SIZE + 64];           /* the cue written */
} disc_outcome;

/* What to do where a thing is missing, for the window to say before the disc is asked for, too */
#define DISC_ADVICE_PROGRAMS "Unzip the whole package: the folder " DISC_PROGRAMS " goes beside this tool"

/* What to do with the disc once it is made */
#define DISC_NEXT "Copy the folder " DISC_FOLDER " to your drive emulator's card (SAROO: in its ISO folder)"

/* Told the step making the disc is at, a name of its own ("writing the disc's image") */
typedef void (*disc_step)(void *context, const char *step);

/* What was dropped on the tool, the models: a folder, a .zip, or one of the .DAE files, that stands for its folder. Those of one character
   dropped after the other's go with them */
void disc_take_dropped(disc_inputs *inputs, const char *path);

/* The inputs not given, beside the tool (in the folder 'here', with its separator): the models' folder, or the folder 'here' itself with the
   .zips or the .DAE files in it, the folder saturn, and the disc beside it */
void disc_defaults(disc_inputs *inputs, const char *here);

/* The disc in the folder 'out' (DISC_FOLDER/DISC_FOLDER.cue and .iso): true when it is written. Each step's lines go
   to 'log' (the command line's) unless it is NULL; 'step' (or NULL) is told each step as it starts. What failed is in
   'outcome' */
int make_disc(const disc_inputs *inputs, FILE *log, disc_step step, void *context, disc_outcome *outcome);

/* The tool's own folder, with its separator, whatever name it was started by: "" when the system does not tell */
void disc_own_folder(char *folder, size_t size);

/* A path in UTF-8 as fopen takes it: on Windows in the system's code page, by its short name where its own has letters
   the code page has not. False where it has none either: nothing here can open it */
int disc_native_path(const char *utf8, char *path, size_t size);

/* What the window shows of each input */
int disc_file_exists(const char *path);

/* Each file in the folder 'where', and in its folders, or 'where' itself if it is a file, to 'take', that returns false to stop */
void disc_each_file(const char *where, int (*take)(void *context, const char *path), void *context);
int disc_folder_exists(const char *path);
const char *disc_programs_problem(const char *programs);    /* NULL when the programs are whole, else what is not */

#endif
