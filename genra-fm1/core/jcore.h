/* SPDX-License-Identifier: GPL-3.0-only
 * GENRA FM: the JIANT core as a sound source. DRUM-X on part 0, the six-operator FM engine (FM6) on parts 1..3.
 * Each part comes out alone (the firmware's stems), dry: GENRA FM mixes and adds its own effects. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { JC_BLOCK = 32, JC_PARTS = 4 };
void jc_init(void);
void jc_render(float out[JC_PARTS][JC_BLOCK]); /* one block, 44118 Hz on the FM-1 */
void jc_hit(int lane, int vel);
int jc_nkits(void);
const char *jc_kit_name(int i);
void jc_kit(int i);
void jc_drum(int tune, int decay, int tone); /* -64..63, 0: as the kit has it */
int jc_npresets(void);
const char *jc_preset_name(int i);
void jc_preset(int part, int i);
void jc_fm(int part, int mod, int rel, int glide);
void jc_on(int part, int note, int vel);
void jc_off(int part, int note);
void jc_alloff(void);
const uint16_t *jc_kit_picture(int w, int h); /* RGB565, bytes swapped */
#ifdef __cplusplus
}
#endif
