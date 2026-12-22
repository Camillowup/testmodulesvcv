// SPDX-License-Identifier: GPL-3.0-only
// The sounds of ERREGER as bytes: a Single of the Virus TI (512 bytes), its name, and the MPC plugin's .xpl files.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

static const int SINGLE_BYTES = 512;
static const int NAME_AT = 128 + 112; // page B: ten characters

inline std::string presetName(const uint8_t* p) {
	std::string s;
	for (int i = 0; i < 10; i++) {
		char c = (char) (p[NAME_AT + i] & 127);
		s += c >= 32 && c < 127 ? c : ' ';
	}
	while (!s.empty() && s.back() == ' ')
		s.pop_back();
	return s;
}
inline void setPresetName(uint8_t* p, const std::string& s) {
	for (int i = 0; i < 10; i++)
		p[NAME_AT + i] = i < (int) s.size() && s[i] >= 32 && s[i] < 127 ? (uint8_t) s[i] : ' ';
}

/** The sound in an .xpl (MPC preset of the OsTIrus plugin): <state64> holds base64 of "MPCP", 12 bytes, "OSTI", 5 bytes
 *  and the Single. */
inline bool parseXpl(const std::string& xml, uint8_t* out) {
	size_t a = xml.find("<state64>");
	size_t b = a == std::string::npos ? a : xml.find("</state64>", a);
	if (b == std::string::npos)
		return false;
	std::string raw;
	uint32_t acc = 0;
	int bits = 0;
	for (size_t i = a + 9; i < b; i++) {
		char c = xml[i];
		int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
		if (v < 0)
			continue;
		acc = (acc << 6) | (uint32_t) v;
		if ((bits += 6) >= 8) {
			bits -= 8;
			raw += (char) ((acc >> bits) & 255);
		}
	}
	const size_t HEAD = 25;
	if (raw.size() < HEAD + SINGLE_BYTES || raw.compare(0, 4, "MPCP") || raw.compare(16, 4, "OSTI"))
		return false;
	std::memcpy(out, raw.data() + HEAD, SINGLE_BYTES);
	for (int i = 0; i < SINGLE_BYTES; i++)
		if (out[i] > 127)
			return false;
	return true;
}
