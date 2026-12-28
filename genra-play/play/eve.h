/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
/* The display chip without its command processor: the list is made here and written straight to RAM_DL. On the first real
 * Play every page sent through the command processor stayed away, while the direct writes of libplay's start arrived. */
int eve_start(uint32_t *res);                                /* 0: writing and reading are sound; res: a bit a test */
void eve_colour(int way, uint32_t rgb);                      /* the whole screen in one colour, by one of three ways */
int eve_put(uint32_t addr, const void *data, uint32_t len);  /* into the chip's memory, checked where it can be read */
int eve_list(uint32_t *words, int n);                        /* a whole display list; words[0] is left free for this */
extern int eve_speed, eve_reads, eve_lost;                   /* the way taken, can it be read, restarts */
