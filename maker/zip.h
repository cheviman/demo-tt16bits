/**
 *    Name:        zip.h
 *    Description: the files of a .zip, stored or deflated
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 */
#ifndef DEMO_MAKER_ZIP_H
#define DEMO_MAKER_ZIP_H

#include <stddef.h>

/* The files of a .zip: 'wanted' is asked for each by its name, that has no 0 at its end, and 'take' gets the bytes of those it says yes to */
void zip_each(const char *path, int (*wanted)(void *context, const char *name, size_t length),
	void (*take)(void *context, const char *name, size_t length, const unsigned char *data, size_t size), void *context);

#endif
