/**
 *    Name:        make_disc.c
 *    Description: The disc maker's work: the Sega Saturn's disc of the demo (DemoTT16.cue and DemoTT16.iso), made from the demo's programs and
 *                 the player's copy of Sonic Mania's models (for the command line and the window alike)
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 *    The disc is the one the Saturn build makes (CMakeLists.txt, Janus's saturn_add_disc), made of:
 *    - the demo's programs, built: the build's kit (the target chase_kit), the folder saturn beside the tool;
 *    - RUNNERS.BIN, Sonic and Tails, made of the player's models (models.cpp);
 *    - the image of both and its cue, by Janus's own builder (satdisc_iso.c's satdisc_kit_image).
 *    It works in the folder DemoTT16.making beside the disc's, which it removes at the end; the disc's folder gets the disc once it is whole.
 *    Nothing it reads or writes leaves the player's computer.
 */
#include "make_disc.h"
#include "models.h"
#include "satdisc_iso.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#define make_folder(path) _mkdir(path)
#define remove_folder(path) _rmdir(path)
#define IS_SEPARATOR(letter) ((letter) == '/' || (letter) == '\\')
#else
#include <dirent.h>
#include <errno.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define make_folder(path) mkdir(path, 0777)
#define remove_folder(path) rmdir(path)
#define IS_SEPARATOR(letter) ((letter) == '/')
#endif

#define RUNNERS_FILE  "RUNNERS.BIN"
#define WORK_SUFFIX   ".making"     /* the folder it works in, beside the disc's */
#define DISC_TREE     "disc"        /* in it: the disc's folder, what the image holds */
#define KIT_TREE      "cd"          /* in the programs' folder: the disc's without the player's files */
#define FIRST_READ    "A.BIN"       /* the program the IP.BIN's loader reads (saturn_add_disc's name) */
#define WORK_PATH     (DISC_PATH_SIZE + 96)
#define MEGABYTE      (1024ull * 1024ull)
#define ROOM_NEEDED   (4 * MEGABYTE)      /* the programs twice, in their folder and in the image: less than 1 MB */
#define ROOM_LEFT     (1 * MEGABYTE)      /* a write that fails with less than this free failed for the room */

#define ADVICE_MODELS  "Get Sonic's and Tails's in " DISC_MODELS_URL
#define ADVICE_FOLDER  "Choose another output folder, one you can write in"
#define ADVICE_ROOM    "Make room there, or choose another output folder"
#define ADVICE_IN_USE  "Close the program that has it open (an emulator?), and make it again"
#define ADVICE_NAME    "Move this tool's folder to one with plain letters in its name"

/* ---- paths ---- */

int disc_file_exists(const char *path)
{
	FILE *probe = fopen(path, "rb");

	if (probe)
		fclose(probe);
	return probe != NULL && !disc_folder_exists(path);    /* (Linux opens a folder too) */
}

int disc_folder_exists(const char *path)
{
	char folder[DISC_PATH_SIZE];
	struct stat status;
	size_t length;

	snprintf(folder, sizeof(folder), "%s", path[0] ? path : ".");
	length = strlen(folder);
	/* (without its last separator, which Windows' stat does not take but for a drive's root) */
	if (length > 1 && (folder[length - 1] == '/' || folder[length - 1] == '\\') && folder[length - 2] != ':')
		folder[length - 1] = '\0';
	return stat(folder, &status) == 0 && (status.st_mode & S_IFMT) == S_IFDIR;
}

/* The folder of a path, with its separator: "" for a bare name */
static void folder_of(const char *path, char *folder, size_t size)
{
	const char *slash = strrchr(path, '/'), *backslash = strrchr(path, '\\');
	const char *end = backslash > slash ? backslash : slash;
	const size_t length = end ? (size_t)(end - path) + 1 : 0;

	snprintf(folder, size, "%.*s", (int)(length < size ? length : size - 1), path);
}

#ifdef _WIN32
/* A path in the system's code page, or false where one of its letters is not in it (never a letter like it in its
   place, which would name another file) */
static int in_code_page(const WCHAR *wide, char *path, size_t size)
{
	BOOL lossy = FALSE;

	/* (UTF-8, the code page of a Windows set so, has every letter, and takes neither the flag nor the question) */
	if (GetACP() == CP_UTF8)
		return WideCharToMultiByte(CP_ACP, 0, wide, -1, path, (int)size, NULL, NULL) > 0;
	return WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide, -1, path, (int)size, NULL, &lossy) > 0 && !lossy;
}

/* The same by the path's short name (a drive may keep none) where its own is not in the code page */
static int narrow_path(const WCHAR *wide, char *path, size_t size)
{
	WCHAR shorter[DISC_PATH_SIZE];
	DWORD length;

	if (in_code_page(wide, path, size))
		return 1;
	length = GetShortPathNameW(wide, shorter, DISC_PATH_SIZE);
	return length > 0 && length < DISC_PATH_SIZE && in_code_page(shorter, path, size);
}
#endif

int disc_native_path(const char *utf8, char *path, size_t size)
{
#ifdef _WIN32
	WCHAR wide[DISC_PATH_SIZE];

	return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, DISC_PATH_SIZE) > 0 && narrow_path(wide, path, size);
#else
	const int written = snprintf(path, size, "%s", utf8);

	return written >= 0 && (size_t)written < size;
#endif
}

/* 'folder' and 'name' as one path: a separator between them where the folder has none at its end. False when the
   path is longer than 'path' holds (cut there) */
static int joined(const char *folder, const char *name, char *path, size_t size)
{
	const size_t length = strlen(folder);
	const int ends = length == 0 || folder[length - 1] == '/' || folder[length - 1] == '\\';
	const int written = snprintf(path, size, "%s%s%s", folder, ends ? "" : "/", name);

	return written >= 0 && (size_t)written < size;
}

static unsigned long long file_size(const char *path)
{
#ifdef _WIN32
	struct _stati64 status;

	return _stati64(path, &status) == 0 ? (unsigned long long)status.st_size : 0;
#else
	struct stat status;

	return stat(path, &status) == 0 ? (unsigned long long)status.st_size : 0;
#endif
}

/* A path as fopen takes it, in UTF-8 as satdisc_iso.c takes them: on Windows from the system's code page */
static int utf8_path(const char *path, char *utf8, size_t size)
{
#ifdef _WIN32
	static WCHAR wide[WORK_PATH];

	return MultiByteToWideChar(CP_ACP, 0, path, -1, wide, WORK_PATH) > 0
		&& WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, (int)size, NULL, NULL) > 0;
#else
	return snprintf(utf8, size, "%s", path) < (int)size;
#endif
}

/* ---- files and folders ---- */

static int copy_file(const char *from, const char *to)
{
	static char block[1 << 16];
	FILE *input = fopen(from, "rb"), *output;
	size_t got;
	int copied = 1;

	if (!input)
		return 0;
	if (!(output = fopen(to, "wb")))
	{
		fclose(input);
		return 0;
	}
	while ((got = fread(block, 1, sizeof(block), input)) > 0)
		if (fwrite(block, 1, got, output) != got)
		{
			copied = 0;
			break;
		}
	copied = copied && !ferror(input);
	fclose(input);
	return fclose(output) == 0 && copied;
}

/* The folder 'path' there, made with those it is in where they are not: false when it cannot be */
static int make_folders(const char *path)
{
	char partial[DISC_PATH_SIZE];
	const size_t length = strlen(path);

	if (disc_folder_exists(path))
		return 1;
	if (length >= sizeof(partial))
		return 0;
	for (size_t at = 1; at <= length; at++)
		if (at == length || IS_SEPARATOR(path[at]))
		{
			memcpy(partial, path, at);
			partial[at] = '\0';
			make_folder(partial);
		}
	return disc_folder_exists(path);
}

/* True when a file can be written at 'path', where there may be one already: false for one another program has open, or
   one that is read-only */
static int replaceable(const char *path)
{
	struct stat status;
	FILE *probe = fopen(path, "r+b");

	if (probe)
	{
		fclose(probe);
		return 1;
	}
	return stat(path, &status) != 0;
}

/* The bytes free in 'folder' for who runs the tool: false when the system does not say */
static int room_in(const char *folder, unsigned long long *room)
{
#ifdef _WIN32
	ULARGE_INTEGER bytes;

	if (!GetDiskFreeSpaceExA(folder[0] ? folder : ".", &bytes, NULL, NULL))
		return 0;
	*room = bytes.QuadPart;
#else
	struct statvfs status;

	if (statvfs(folder[0] ? folder : ".", &status) != 0)
		return 0;
	*room = (unsigned long long)status.f_bavail * status.f_frsize;
#endif
	return 1;
}

/* Each entry of 'folder' (not . and ..) to 'take', with whether it is a folder: false when the folder cannot be
   read or 'take' says to stop */
typedef int (*folder_entry)(void *context, const char *folder, const char *name, int is_folder);

static int each_entry(const char *folder, folder_entry take, void *context)
{
	int going = 1;
#ifdef _WIN32
	char pattern[WORK_PATH];
	WIN32_FIND_DATAA found;
	HANDLE search;

	if (!joined(folder, "*", pattern, sizeof(pattern)))
		return 0;
	if ((search = FindFirstFileA(pattern, &found)) == INVALID_HANDLE_VALUE)
		return GetLastError() == ERROR_FILE_NOT_FOUND;
	do
	{
		if (strcmp(found.cFileName, ".") != 0 && strcmp(found.cFileName, "..") != 0)
			going = take(context, folder, found.cFileName, (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
	} while (going && FindNextFileA(search, &found));
	FindClose(search);
#else
	DIR *listing = opendir(folder);
	struct dirent *entry;

	if (!listing)
		return 0;
	while (going && (entry = readdir(listing)) != NULL)
	{
		char path[WORK_PATH];
		struct stat status;

		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
			continue;
		if (!joined(folder, entry->d_name, path, sizeof(path)))
		{
			going = 0;    /* (a name too long for the work's paths: what was to be done with it fails) */
			continue;
		}
		if (lstat(path, &status) != 0)
			continue;
		going = take(context, folder, entry->d_name, S_ISDIR(status.st_mode));
	}
	closedir(listing);
#endif
	return going;
}

static int remove_tree(const char *path);

static int remove_entry(void *context, const char *folder, const char *name, int is_folder)
{
	char path[WORK_PATH];

	(void)context;
	if (!joined(folder, name, path, sizeof(path)))
		return 0;
	return is_folder ? remove_tree(path) : remove(path) == 0;
}

/* True when 'path' is a link (a symbolic link; on Windows a junction too, any reparse point): one is removed as
   itself and never gone into, so that a link in the work's place takes nothing of what it points at with it */
static int is_link(const char *path)
{
#ifdef _WIN32
	const DWORD attributes = GetFileAttributesA(path);

	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
	struct stat status;

	return lstat(path, &status) == 0 && S_ISLNK(status.st_mode);
#endif
}

static int remove_link(const char *path)
{
#ifdef _WIN32
	return (GetFileAttributesA(path) & FILE_ATTRIBUTE_DIRECTORY) ? RemoveDirectoryA(path) != 0 : DeleteFileA(path) != 0;
#else
	return unlink(path) == 0;
#endif
}

/* The folder 'path' and everything in it, gone: true when it is not there. A link is removed, not what it points at */
static int remove_tree(const char *path)
{
	if (is_link(path))
		return remove_link(path);
	if (!disc_folder_exists(path))
		return 1;
	each_entry(path, remove_entry, NULL);
	remove_folder(path);
	return !disc_folder_exists(path);
}

typedef struct
{
	const char *to;
	char failed[WORK_PATH];
} tree_copy;

static int copy_tree(const char *from, const char *to, char *failed, size_t size);

static int copy_entry(void *context, const char *folder, const char *name, int is_folder)
{
	tree_copy *copy = context;
	char from[WORK_PATH], to[WORK_PATH];

	if (!joined(folder, name, from, sizeof(from)) || !joined(copy->to, name, to, sizeof(to)))
	{
		snprintf(copy->failed, sizeof(copy->failed), "%.*s (a name too long)", (int)sizeof(copy->failed) - 20, folder);
		return 0;
	}
	if (is_folder)
		return copy_tree(from, to, copy->failed, sizeof(copy->failed));
	if (!copy_file(from, to))
	{
		snprintf(copy->failed, sizeof(copy->failed), "%s", to);
		return 0;
	}
	return 1;
}

/* The folder 'from' into the folder 'to' (made), with what is in it. What failed in 'failed' */
static int copy_tree(const char *from, const char *to, char *failed, size_t size)
{
	tree_copy copy;

	copy.to = to;
	copy.failed[0] = '\0';
	make_folder(to);
	if (!disc_folder_exists(to))
	{
		snprintf(failed, size, "%s", to);
		return 0;
	}
	if (!each_entry(from, copy_entry, &copy))
	{
		snprintf(failed, size, "%s", copy.failed[0] ? copy.failed : from);
		return 0;
	}
	return 1;
}

/* ---- the inputs ---- */

void disc_take_dropped(disc_inputs *inputs, const char *path)
{
	const size_t length = strlen(path), before = strlen(inputs->models);
	char dropped[DISC_PATH_SIZE];

	if (length > 4 && (strcmp(path + length - 4, ".DAE") == 0 || strcmp(path + length - 4, ".dae") == 0))
		folder_of(path, dropped, sizeof(dropped));
	else
		snprintf(dropped, sizeof(dropped), "%s", path);

	/* Each character is a .zip of its own: one that completes what was dropped before goes with it, and any other takes its place */
	if (before && before + 1 + strlen(dropped) < sizeof(inputs->models) && models_problem(dropped) != NULL && models_some(inputs->models)
		&& models_problem(inputs->models) != NULL)
		snprintf(inputs->models + before, sizeof(inputs->models) - before, "%c%s", MODELS_AND, dropped);
	else
		snprintf(inputs->models, sizeof(inputs->models), "%s", dropped);
}

typedef struct
{
	int (*take)(void *context, const char *path);
	void *context;
	int depth;
} file_walk;

#define WALK_DEPTH 6    /* folders in folders: enough for what is unzipped, and a link that goes round ends */

static int walk_entry(void *context, const char *folder, const char *name, int is_folder)
{
	file_walk *const walk = context;
	char path[WORK_PATH];
	int going = 1;

	if (!joined(folder, name, path, sizeof(path)))
		return 1;
	if (!is_folder)
		return walk->take(walk->context, path);
	if (walk->depth < WALK_DEPTH)
	{
		walk->depth++;
		each_entry(path, walk_entry, walk);
		walk->depth--;
	}
	return going;
}

void disc_each_file(const char *where, int (*take)(void *context, const char *path), void *context)
{
	file_walk walk = { take, context, 0 };

	if (disc_file_exists(where))
		take(context, where);
	else if (disc_folder_exists(where))
		each_entry(where, walk_entry, &walk);
}

void disc_defaults(disc_inputs *inputs, const char *here)
{
	if (!inputs->programs[0])
		snprintf(inputs->programs, sizeof(inputs->programs), "%s" DISC_PROGRAMS, here);
	if (!inputs->out[0])
		snprintf(inputs->out, sizeof(inputs->out), "%s", here);
	if (!inputs->models[0])
	{
		/* (their folder, or else the .zips as they were downloaded, beside the tool) */
		snprintf(inputs->models, sizeof(inputs->models), "%s" DISC_MODELS, here);
		if (!disc_folder_exists(inputs->models))
			snprintf(inputs->models, sizeof(inputs->models), "%s", here[0] ? here : ".");
	}
}

const char *disc_programs_problem(const char *programs)
{
	static const char *const files[] = { SATDISC_KIT_NAME, KIT_TREE "/" FIRST_READ, KIT_TREE "/" SATDISC_IP_NAME };
	static const char *const problems[] = {
		"not whole (no " SATDISC_KIT_NAME ")", "not whole (no " FIRST_READ ")", "not whole (no " SATDISC_IP_NAME ")"
	};
	char path[DISC_PATH_SIZE + 16];

	if (!disc_folder_exists(programs))
		return "not found";
	for (unsigned file = 0; file < sizeof(files) / sizeof(files[0]); file++)
		if (!joined(programs, files[file], path, sizeof(path)) || !disc_file_exists(path))
			return problems[file];
	return NULL;
}

/* ---- the tool's own folder ---- */

/* The tool's own executable: false when the system does not tell */
static int self_path(char *path, size_t size)
{
#ifdef _WIN32
	WCHAR wide[DISC_PATH_SIZE];
	const DWORD length = GetModuleFileNameW(NULL, wide, DISC_PATH_SIZE);

	return length > 0 && length < DISC_PATH_SIZE && narrow_path(wide, path, size);
#elif defined(__APPLE__)
	char given[DISC_PATH_SIZE];
	uint32_t length = sizeof(given);

	if (_NSGetExecutablePath(given, &length) != 0)
		return 0;
	if (!realpath(given, path))
		snprintf(path, size, "%s", given);
	return 1;
#else
	const ssize_t length = readlink("/proc/self/exe", path, size - 1);

	if (length <= 0 || (size_t)length >= size - 1)
		return 0;
	path[length] = '\0';
	return 1;
#endif
}

void disc_own_folder(char *folder, size_t size)
{
	char self[DISC_PATH_SIZE];

	folder[0] = '\0';
	if (self_path(self, sizeof(self)))
		folder_of(self, folder, size);
}

/* ---- the disc ---- */

/* What failed, on what and what the player can do about it (NULL for nothing): false, for the caller to return */
static int failed(disc_outcome *outcome, const char *what, const char *detail, const char *advice)
{
	snprintf(outcome->what, sizeof(outcome->what), "%.*s", (int)sizeof(outcome->what) - 1, what);
	snprintf(outcome->detail, sizeof(outcome->detail), "%.*s", (int)sizeof(outcome->detail) - 1, detail ? detail : "");
	snprintf(outcome->advice, sizeof(outcome->advice), "%.*s", (int)sizeof(outcome->advice) - 1, advice ? advice : "");
	return 0;
}

/* The output folder has not the room, only 'room' bytes */
static int no_room(disc_outcome *outcome, unsigned long long room)
{
	char detail[96];

	snprintf(detail, sizeof(detail), "making it takes %llu MB, and %llu MB are free", ROOM_NEEDED / MEGABYTE,
		room / MEGABYTE);
	return failed(outcome, "The output folder's drive has no room for the disc", detail, ADVICE_ROOM);
}

/* A write in the output folder 'out' that failed: for the room, or else as 'what' and the rest say */
static int write_failed(disc_outcome *outcome, const char *out, const char *what, const char *detail, const char *advice)
{
	unsigned long long room;

	if (room_in(out, &room) && room < ROOM_LEFT)
		return no_room(outcome, room);
	return failed(outcome, what, detail, advice);
}

static void tell(disc_step step, void *context, const char *name)
{
	if (step)
		step(context, name);
}

/* The work's end: its folder gone, and what it returns */
static int ended(const char *work, int result)
{
	remove_tree(work);
	return result;
}

typedef struct
{
	disc_step step;
	void *context;
	FILE *log;
} teller;

/* A step, for the window and for the command line */
static void told(void *context, const char *name)
{
	const teller *const to = context;

	tell(to->step, to->context, name);
	if (to->log)
	{
		fprintf(to->log, "          %s\n", name);
		fflush(to->log);
	}
}

int make_disc(const disc_inputs *inputs, FILE *log, disc_step step, void *context, disc_outcome *outcome)
{
	const char *const out = inputs->out;
	char folder[DISC_PATH_SIZE + 16], work[DISC_PATH_SIZE + 32], tree[WORK_PATH], path[WORK_PATH];
	char iso[WORK_PATH], cue[WORK_PATH], made_iso[WORK_PATH], made_cue[WORK_PATH];
	char kit_utf8[WORK_PATH * 3], tree_utf8[WORK_PATH * 3], work_utf8[WORK_PATH * 3], error[SATDISC_ERROR_MAX];
	teller to = { step, context, log };
	const char *problem;
	unsigned long long room;
	time_t date;

	memset(outcome, 0, sizeof(*outcome));

	/* the demo's programs */
	tell(step, context, "reading the demo's programs");
	if (disc_programs_problem(inputs->programs) != NULL)
		return failed(outcome, disc_folder_exists(inputs->programs) ? "The demo's programs are not whole"
			: "The demo's programs are not there", inputs->programs, DISC_ADVICE_PROGRAMS);
	if (log)
		fprintf(log, "programs  %s\nmodels    %s\n", inputs->programs, inputs->models);

	/* the models */
	if ((problem = models_problem(inputs->models)) != NULL)
		return failed(outcome, "Sonic Mania's models of Sonic and Tails are not all there", problem, ADVICE_MODELS);

	/* the output folder: a disc already there that can be replaced, and room for what is made on the way */
	if (!joined(out, DISC_FOLDER, folder, sizeof(folder))
		|| snprintf(work, sizeof(work), "%s" WORK_SUFFIX, folder) >= (int)sizeof(work)
		|| !joined(work, DISC_TREE, tree, sizeof(tree))
		|| !joined(work, DISC_FOLDER ".iso", iso, sizeof(iso)) || !joined(work, DISC_FOLDER ".cue", cue, sizeof(cue))
		|| !joined(folder, DISC_FOLDER ".iso", made_iso, sizeof(made_iso))
		|| !joined(folder, DISC_FOLDER ".cue", made_cue, sizeof(made_cue)))
		return failed(outcome, "The output folder's path is too long", out, ADVICE_FOLDER);
	if (!make_folders(out))
		return failed(outcome, "The output folder is not there and cannot be made", out, ADVICE_FOLDER);
	if (!replaceable(made_iso) || !replaceable(made_cue))
		return failed(outcome, "The disc made before cannot be replaced", folder, ADVICE_IN_USE);

	/* the folder it works in, beside the disc's, empty (what a run cut short left there goes) */
	if (!remove_tree(work) || make_folder(work) != 0 || make_folder(tree) != 0)
		return ended(work, write_failed(outcome, out, "The output folder cannot be written", work, ADVICE_FOLDER));
	if (room_in(work, &room) && room < ROOM_NEEDED)
		return ended(work, no_room(outcome, room));

	/* the programs, and Sonic and Tails beside them */
	tell(step, context, "copying the demo's programs");
	if (!joined(inputs->programs, KIT_TREE, path, sizeof(path)))
		return ended(work, failed(outcome, "The demo's programs' path is too long", inputs->programs, NULL));
	if (!copy_tree(path, tree, error, sizeof(error)))
		return ended(work, write_failed(outcome, out, "The demo's programs cannot be copied", error, NULL));
	told(&to, "making Sonic and Tails");
	if (!joined(tree, RUNNERS_FILE, path, sizeof(path)) || !models_make(inputs->models, path, error, sizeof(error)))
		return ended(work, write_failed(outcome, out, "Sonic Mania's models cannot be used", error, ADVICE_MODELS));

	/* the image of the folder, the IP.BIN in its system area, and its cue, as Janus's build makes them */
	told(&to, "writing the disc's image");
	if (!utf8_path(inputs->programs, kit_utf8, sizeof(kit_utf8)) || !utf8_path(tree, tree_utf8, sizeof(tree_utf8))
		|| !utf8_path(work, work_utf8, sizeof(work_utf8)))
		return ended(work, failed(outcome, "The disc's image cannot be written", "a path the system cannot name", ADVICE_NAME));
	if (satdisc_iso_date(time(NULL), &date, error, sizeof(error)) != 0
		|| satdisc_kit_image(kit_utf8, tree_utf8, date, work_utf8, DISC_FOLDER, error, sizeof(error)) != 0)
		return ended(work, write_failed(outcome, out, "The disc's image cannot be written", error, NULL));

	/* the disc in its folder, once it is whole */
	tell(step, context, "putting the disc in its folder");
	if (!make_folders(folder))
		return ended(work, failed(outcome, "The disc's folder cannot be made", folder, ADVICE_FOLDER));
	remove(made_iso);
	if (rename(iso, made_iso) != 0)
		return ended(work, failed(outcome, "The disc cannot be put in its folder", made_iso, ADVICE_IN_USE));
	remove(made_cue);
	if (rename(cue, made_cue) != 0)
		return ended(work, failed(outcome, "The disc cannot be put in its folder", made_cue, ADVICE_IN_USE));
	outcome->size = file_size(made_iso);
	snprintf(outcome->cue, sizeof(outcome->cue), "%.*s", (int)sizeof(outcome->cue) - 1, made_cue);
	if (log)
		fprintf(log, "\nwritten   %s\n", made_cue);
	return ended(work, 1);
}
