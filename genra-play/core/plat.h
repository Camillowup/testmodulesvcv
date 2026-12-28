/* SPDX-License-Identifier: GPL-3.0-only
 * GENRA PLAY: what the core needs of the machine (play/main.c on the Polyend Play and in its simulator, test/ on a PC),
 * and what the machine calls. Plain C. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* ---- the card: only read, but for GENRAnn.GPL in the root */
typedef void (*pl_dir_cb)(void* ctx, const char* longName, const char* shortName, int dir, uint32_t cluster, uint32_t size);
int pl_card(void);                                           /* 1: a card is there and mounted */
int pl_dir(uint32_t cluster, pl_dir_cb cb, void* ctx);       /* 0: the root */
int pl_open(uint32_t cluster, uint32_t size);                /* one file at a time */
int pl_seek(uint32_t pos);
int pl_read(void* buf, uint32_t n, uint32_t* got);
int pl_save(const char* name, const void* data, uint32_t n); /* in the root, 8.3 */
int pl_load(const char* name, void* data, uint32_t cap, uint32_t* n);
uint32_t pl_ms(void);
/* ---- drawing (320 x 240) */
enum { FT_S, FT_M, FT_L, FT_XL, FT_XS }; /* 12, 15, 20, 44, 10 px */
void pl_rect(int x, int y, int w, int h, uint32_t rgb);
void pl_line(int x0, int y0, int x1, int y1, int w16, uint32_t rgb);
void pl_text(int x, int y, int font, uint32_t rgb, int align, const char* s); /* y: the top; align 0 left 1 mid 2 right */
/* ---- the machine's memory */
typedef struct {
	void *fast;                /* the DSP's state (SRAM) */
	void *app;                 /* everything else (SDRAM), zeroed */
	int16_t *pool;             /* samples (SDRAM) */
	uint32_t poolSamples;
} pl_mem;
size_t genra_fast_size(void);
size_t genra_app_size(void);
uint32_t genra_pool_size(void); /* int16 */
/* ---- what the machine calls */
void genra_init(const pl_mem* m, uint32_t seed);
void genra_audio(float* L, float* R, size_t frames); /* the interrupt; frames: a multiple of 32 */
void genra_poll(void);                                /* the main loop, often */
void genra_pad(int row, int col, int down);
void genra_knob(int k, int steps);
void genra_encoder(int steps);
void genra_push(int down);
void genra_key(int k, int down);                      /* the five at the screen: A B < PLAY > */
void genra_button(int b, int down);                   /* the six at the right: FILL PATTERNS SAVE COPY VIEW SHIFT */
void genra_leds(uint8_t rgb[8][20][3]);
void genra_draw(void);
int genra_dirty(void);                                /* the screen wants drawing */
void genra_note(int speed, int fonts, int lost);     /* how the display does, for the page SAVE */
void genra_load(int percent);                         /* the processor's load */
#ifdef __cplusplus
}
#endif
