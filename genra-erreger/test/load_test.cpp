// SPDX-License-Identifier: GPL-3.0-only
// The engine library on Windows: loads, answers, and turns down what is no firmware.
#include "../engine/ErregerEngine.h"
#include <cstdio>
#include <vector>
#include <windows.h>

int main(int argc, char** argv) {
	HMODULE h = LoadLibraryA(argv[1]);
	if (!h) {
		std::printf("LoadLibrary: error %lu\n", GetLastError());
		return 1;
	}
	ErGetApi get = (ErGetApi) (void*) GetProcAddress(h, "erregerApi");
	const ErApi* a = get ? get() : nullptr;
	if (!a || a->version != ER_API_VERSION)
		return 2;
	std::vector<uint8_t> junk(8u << 20, 0x55);
	char err[160] = "";
	void* e = a->create(junk.data(), junk.size(), 48000.f, err, sizeof(err));
	std::printf("junk: %s (%s)\n", e ? "taken?!" : "refused", err);
	std::printf("bank: %d\n", a->parseBank(junk.data(), 1000, nullptr, nullptr));
	return e ? 3 : 0;
}
