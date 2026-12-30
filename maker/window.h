/**
 *    Name:        window.h
 *    Description: The disc maker's window, for a player without a command line (window.c)
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 */
#ifndef DEMO_MAKER_WINDOW_H
#define DEMO_MAKER_WINDOW_H

/* The window, until it is closed: its exit code then, or -1 when the computer has no window to show (no
   display, no font.bmp) and the caller goes on in its console. 'here' is the tool's folder (with its
   separator), or "" when it has no name the tool can use, which the window says */
int disc_window(const char *here);

#endif
