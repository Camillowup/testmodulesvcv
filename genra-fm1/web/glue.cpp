// SPDX-License-Identifier: GPL-3.0-only
// GENRA FM in the browser: what the page's worklet calls.
#include "App.hpp"
#include <new>
using namespace gfm;
static App* A;
static float out[2][BLOCK];
#define EX(name) __attribute__((export_name(#name)))
extern "C" {
EX(g_init) void g_init(float sr, uint32_t seed) {
	A = new App;
	A->init(sr, seed);
}
EX(g_render) float* g_render() {
	A->render(out[0], out[1]);
	return out[0];
}
EX(g_draw) uint16_t* g_draw() {
	A->draw();
	return A->fb;
}
EX(g_leds) uint8_t* g_leds() { return A->led; }
EX(g_turn) void g_turn(int e, int d) { A->turn(e, d); }
EX(g_button) void g_button(int b, int d) { A->button(b, d != 0); }
EX(g_key) void g_key(int k, int d) { A->key(k, d != 0); }
EX(g_master) void g_master(float v) { A->master = v; }
EX(g_slots) uint8_t* g_slots() { return (uint8_t*) A->slot; }
EX(g_slot_size) int g_slot_size() { return (int) sizeof(Slot); }
EX(g_slot_ver) int g_slot_ver() { return (int) A->slotVersion; }
}
