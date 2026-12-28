/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
/* The display chip without its command processor: the list is made here and written straight to RAM_DL. On the first real
 * Play every page sent through the command processor stayed away, while the direct writes of libplay's start arrived. */
int eve_start(void);                                         /* 0: writing and reading are sound at some speed */
int eve_put(uint32_t addr, const void *data, uint32_t len);  /* into the chip's memory, checked where it can be read */
int eve_list(uint32_t *words, int n);                        /* a whole display list; words[0] is left free for this */
void eve_watch(void);                                        /* once a second */
extern int eve_speed, eve_reads, eve_lost;                   /* the step taken (0 the fastest), can it be read, restarts */
