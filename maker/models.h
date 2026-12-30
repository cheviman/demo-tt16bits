/**
 *    Name:        models.h
 *    Description: RUNNERS.BIN, Sonic and Tails, from Sonic Mania's models (models.cpp)
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 */
#ifndef DEMO_MAKER_MODELS_H
#define DEMO_MAKER_MODELS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MODELS_AND '|'    /* between two places of the models: no name of Windows's has it */

/* The models in 'where', a folder or a .zip (or some, with MODELS_AND between them): the COLLADA files, by their names, at any depth and inside its .zips. NULL when all that is
   needed is there; else "not found", or which is missing */
const char *models_problem(const char *where);

/* True when at least one of the files is there */
int models_some(const char *where);

/* RUNNERS.BIN from them, into the file 'to'. False with the reason in 'wrong' */
int models_make(const char *where, const char *to, char *wrong, size_t size);

#ifdef __cplusplus
}
#endif

#endif
