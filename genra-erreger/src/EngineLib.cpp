// SPDX-License-Identifier: GPL-3.0-only
#include "plugin.hpp"
#include "EngineLib.hpp"
#include <mutex>
#if defined(ARCH_WIN)
	#include <windows.h>
#else
	#include <dlfcn.h>
#endif

const ErApi* engineApi(std::string* error) {
	static std::mutex m;
	static bool tried = false;
	static const ErApi* api = nullptr;
	static std::string why;
	std::lock_guard<std::mutex> l(m);
	if (!tried) {
		tried = true;
		void* sym = nullptr;
#if defined(ARCH_WIN)
		std::wstring w = string::UTF8toUTF16(asset::plugin(pluginInstance, "res/erreger-engine.dll"));
		HMODULE h = LoadLibraryW(w.c_str());
		if (h)
			sym = (void*) GetProcAddress(h, "erregerApi");
		else
			why = string::f("engine library: error %lu", (unsigned long) GetLastError());
#else
		void* h = dlopen(asset::plugin(pluginInstance, "res/erreger-engine.so").c_str(), RTLD_NOW | RTLD_LOCAL);
		if (h)
			sym = dlsym(h, "erregerApi");
		else
			why = dlerror();
#endif
		if (sym) {
			const ErApi* a = ((ErGetApi) sym)();
			if (a && a->version == ER_API_VERSION)
				api = a;
			else
				why = "engine library: wrong version";
		}
		if (!api)
			WARN("ERREGER: %s", why.c_str());
	}
	if (error)
		*error = why;
	return api;
}
