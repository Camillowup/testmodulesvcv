/* SPDX-License-Identifier: GPL-3.0-only
 * See jcore.h. The JIANT sources and the DRUM-X adapter (jiantcore/drumcore.c) come from Genra-for-Vcv unchanged. */
#include "drumcore.c"
#include "jcore.h"

void jc_init(void)
{
    uint32_t k, j;
    static const uint8_t DRY[] = {P_DIST, P_CHOR, P_DLY, P_REV};
    jdx_init(1);
    jc_kit(0);
    trk_live = JC_PARTS;
    for (k = 1; k < JC_PARTS; k++)
        jc_preset((int)k, 0);
    for (j = 0; j < sizeof DRY; j++)
        for (k = 0; k < NTRK; k++)
            trk[k].p[DRY[j]] = 0;
    fx_stems = 1;
}
void jc_render(float out[JC_PARTS][JC_BLOCK])
{
    int32_t o[2 * CTL];
    uint32_t i, k;
    for (k = 0; k < JC_PARTS; k++)
        trk[k].p[P_DIST] = trk[k].p[P_CHOR] = trk[k].p[P_DLY] = trk[k].p[P_REV] = 0;
    mix_block(o, CTL);
    for (k = 0; k < JC_PARTS; k++)
        for (i = 0; i < CTL; i++)
            out[k][i] = (float)stem_buf[k][i] * (1.0f / 32768.0f);
    jdx_ms_due += CTL * 1000u;
    while (jdx_ms_due >= FS) {
        jdx_ms_due -= FS;
        fm1_ms++;
        web_ticks += 1000u * FM1_TICKS_PER_US;
    }
}
void jc_hit(int lane, int vel) { jdx_hit((uint32_t)lane, (uint32_t)vel); }
int jc_nkits(void) { return (int)jdx_nkits(); }
const char *jc_kit_name(int i) { return jdx_kit_name((uint32_t)i); }
static int16_t kit_e[8]; /* the kit's own macros */
void jc_kit(int i)
{
    uint32_t k;
    jdx_load_kit((uint32_t)i);
    for (k = 0; k < 8u; k++)
        kit_e[k] = trk[0].p[P_E0 + k];
}
static int16_t kit_add(int k, int d)
{
    int v = kit_e[k] + d;
    return (int16_t)(v < 0 ? 0 : v > 127 ? 127 : v);
}
void jc_drum(int tune, int decay, int tone)
{
    trk[0].p[P_E0 + 1] = kit_add(1, tune);
    trk[0].p[P_E0 + 2] = kit_add(2, tone);
    trk[0].p[P_E0 + 3] = kit_add(3, decay);
}
int jc_npresets(void) { return (int)ENG_FM6.npresets; }
const char *jc_preset_name(int i) { return ENG_FM6.presets[(uint32_t)i % ENG_FM6.npresets].name; }
void jc_preset(int part, int i)
{
    track_t *t = &trk[part & 3];
    host_preset(t, ENGI_FM6, (uint32_t)i % ENG_FM6.npresets);
    t->p[P_LEVEL] = 100;
}
void jc_fm(int part, int mod, int rel, int glide)
{
    track_t *t = &trk[part & 3];
    t->p[P_E0 + 2] = (int16_t)(mod < -64 ? -64 : mod > 63 ? 63 : mod);
    t->p[P_REL] = (int16_t)rel;
    t->p[P_GLIDE] = (int16_t)glide;
}
void jc_on(int part, int note, int vel) { trk_note_on(&trk[part & 3], (uint32_t)note & 127u, jdx_vel((uint32_t)vel)); }
void jc_off(int part, int note) { trk_note_off(&trk[part & 3], (uint32_t)note & 127u); }
void jc_alloff(void)
{
    uint32_t k, n;
    for (k = 1; k < JC_PARTS; k++)
        for (n = 0; n < 128u; n++)
            trk_note_off(&trk[k], n);
}
const uint16_t *jc_kit_picture(int w, int h) { return jdx_vis((uint32_t)w, (uint32_t)h, -1); }
