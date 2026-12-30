/**
 *    Name:        zip.c
 *    Description: the files of a .zip (zip.h)
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 */
#include "zip.h"
#include "inflate.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define END_SIGNATURE   0x06054B50u
#define END_SIZE        22
#define END_REACH       (END_SIZE + 65535)    /* the end's record, with the longest comment */
#define ENTRY_SIGNATURE 0x02014B50u
#define ENTRY_SIZE      46
#define LOCAL_SIZE      30
#define DATA_MOST       (256ul << 20)         /* past this it is no model */

typedef struct
{
	long at;                  /* where its bytes start */
	unsigned long packed, size;
	int deflated;
} place;

static unsigned little(const unsigned char *bytes, int count)
{
	unsigned value = 0;

	while (count--)
		value = value << 8 | bytes[count];
	return value;
}

/* A file of the .zip's list. Returns false to stop there */
typedef int (*entry_visit)(void *context, const char *name, size_t length, const place *found);

/* Each file of the .zip, stored or deflated, in the list's order */
static void each_entry(FILE *input, entry_visit visit, void *context)
{
	unsigned char head[LOCAL_SIZE], *end = NULL, *list = NULL;
	long size;
	size_t reach, at;
	unsigned entries, list_size;

	if (fseek(input, 0, SEEK_END) != 0 || (size = ftell(input)) < END_SIZE)
		return;
	reach = size < END_REACH ? (size_t)size : END_REACH;
	if (!(end = malloc(reach)) || fseek(input, size - (long)reach, SEEK_SET) != 0 || fread(end, 1, reach, input) != reach)
	{
		free(end);
		return;
	}
	for (at = reach - END_SIZE; at > 0 && little(end + at, 4) != END_SIGNATURE; at--)
		;
	entries = little(end + at + 10, 2);
	list_size = little(end + at + 12, 4);
	if (little(end + at, 4) == END_SIGNATURE && list_size < (unsigned long)size && (list = malloc((size_t)list_size + 1)) != NULL
		&& fseek(input, (long)little(end + at + 16, 4), SEEK_SET) == 0 && fread(list, 1, list_size, input) == list_size)
		for (at = 0; entries && at + ENTRY_SIZE <= list_size && little(list + at, 4) == ENTRY_SIGNATURE; entries--)
		{
			const unsigned char *const entry = list + at;
			const unsigned name = little(entry + 28, 2), method = little(entry + 10, 2);
			const long local = (long)little(entry + 42, 4);
			place found;

			if (at + ENTRY_SIZE + name > list_size)
				break;
			found.packed = little(entry + 20, 4);
			found.size = little(entry + 24, 4);
			found.deflated = method == 8;
			if ((method == 0 || method == 8) && found.size <= DATA_MOST && found.packed <= DATA_MOST
				&& fseek(input, local, SEEK_SET) == 0 && fread(head, 1, LOCAL_SIZE, input) == LOCAL_SIZE)
			{
				found.at = local + LOCAL_SIZE + (long)little(head + 26, 2) + (long)little(head + 28, 2);
				if (!visit(context, (const char *)entry + ENTRY_SIZE, name, &found))
					break;
			}
			at += ENTRY_SIZE + name + little(entry + 30, 2) + little(entry + 32, 2);
		}
	free(list);
	free(end);
}

/* The bytes of a file found, to be freed: NULL with the reason in *problem */
static unsigned char *bytes_of(FILE *input, const place *found, const char **problem)
{
	unsigned char *packed = malloc(found->packed + 1), *data = NULL;

	if (!packed || (found->deflated && !(data = malloc(found->size + 1))))
		*problem = "out of memory";
	else if (fseek(input, found->at, SEEK_SET) != 0 || fread(packed, 1, found->packed, input) != found->packed)
		*problem = "it cannot be read whole";
	else if (!found->deflated)
		return packed;
	else if (inflate_raw(packed, found->packed, data, found->size))
	{
		free(packed);
		return data;
	}
	else
		*problem = "it is damaged";
	free(packed);
	free(data);
	return NULL;
}

typedef struct
{
	FILE *input;
	int (*wanted)(void *context, const char *name, size_t length);
	void (*take)(void *context, const char *name, size_t length, const unsigned char *data, size_t size);
	void *context;
} zip_search;

static int look_for_wanted(void *context, const char *name, size_t length, const place *found)
{
	const zip_search *const search = context;
	const char *problem;
	unsigned char *data;

	if (search->wanted(search->context, name, length) && (data = bytes_of(search->input, found, &problem)) != NULL)
	{
		search->take(search->context, name, length, data, found->size);
		free(data);
	}
	return 1;
}

void zip_each(const char *path, int (*wanted)(void *context, const char *name, size_t length),
	void (*take)(void *context, const char *name, size_t length, const unsigned char *data, size_t size), void *context)
{
	zip_search search = { fopen(path, "rb"), wanted, take, context };

	if (!search.input)
		return;
	each_entry(search.input, look_for_wanted, &search);
	fclose(search.input);
}
