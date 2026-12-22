// SPDX-License-Identifier: GPL-3.0-only
#include "Library.hpp"
#include "EngineLib.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

static const char MAGIC[8] = {'E', 'R', 'L', 'I', 'B', '0', '0', '1'};
static const int CAT_BYTES = 24;
static const size_t ROM_MIN = 6u << 20, ROM_MAX = 9u << 20;

void SoundSet::add(const std::string& cat, const Sound& s) {
	int c = find(cat);
	if (c < 0) {
		cats.push_back({cat, {}});
		c = (int) cats.size() - 1;
	}
	cats[c].items.push_back((int) sounds.size());
	sounds.push_back(s);
}

static bool readFile(const std::string& path, std::vector<uint8_t>& out) {
	try {
		out = system::readFile(path);
		return true;
	}
	catch (std::exception& e) {
		return false;
	}
}
/** Through a temporary file: a crash never leaves half a library. */
static bool writeFile(const std::string& path, const std::vector<uint8_t>& data) {
	std::string tmp = path + ".tmp";
	try {
		system::writeFile(tmp, data);
	}
	catch (std::exception& e) {
		return false;
	}
	system::remove(path);
	return system::rename(tmp, path);
}
static std::vector<uint8_t> pack(const SoundSet& s) {
	std::vector<uint8_t> v(MAGIC, MAGIC + 8);
	for (const SoundSet::Category& c : s.cats)
		for (int i : c.items) {
			char name[CAT_BYTES] = {};
			std::strncpy(name, c.name.c_str(), CAT_BYTES - 1);
			v.insert(v.end(), name, name + CAT_BYTES);
			v.insert(v.end(), s.sounds[i].begin(), s.sounds[i].end());
		}
	return v;
}
static void unpack(const std::vector<uint8_t>& v, SoundSet& s) {
	const size_t REC = CAT_BYTES + SINGLE_BYTES;
	if (v.size() < 8 || std::memcmp(v.data(), MAGIC, 8))
		return;
	for (size_t p = 8; p + REC <= v.size(); p += REC) {
		char name[CAT_BYTES + 1] = {};
		std::memcpy(name, &v[p], CAT_BYTES);
		Sound x;
		std::memcpy(x.data(), &v[p + CAT_BYTES], SINGLE_BYTES);
		s.add(name, x);
	}
}

Library& Library::get() {
	static Library l;
	return l;
}
Library::~Library() {
	if (worker.joinable())
		worker.join();
}
std::string Library::dir() { return asset::user("Genra/Erreger"); }

void Library::say(const std::string& s) {
	std::lock_guard<std::mutex> l(lock);
	msg = s;
}
std::string Library::message() {
	std::lock_guard<std::mutex> l(lock);
	return msg;
}
std::shared_ptr<const SoundSet> Library::sounds() {
	std::lock_guard<std::mutex> l(lock);
	return set;
}
std::shared_ptr<const std::vector<uint8_t>> Library::firmware() {
	std::lock_guard<std::mutex> l(lock);
	return rom;
}
void Library::publish(std::shared_ptr<SoundSet> s) {
	std::lock_guard<std::mutex> l(lock);
	set = s;
	version++;
}

void Library::start() {
	if (started)
		return;
	started = true;
	state = SEARCHING;
	worker = std::thread([this]() { run(""); });
}
void Library::import(const std::string& folder) {
	int s = state;
	if (s == SEARCHING || s == COPYING)
		return;
	if (worker.joinable())
		worker.join();
	started = true;
	state = SEARCHING;
	worker = std::thread([this, folder]() { run(folder); });
}

void Library::load() {
	auto s = std::make_shared<SoundSet>();
	std::vector<uint8_t> v;
	if (readFile(system::join(dir(), "library.bin"), v))
		unpack(v, *s);
	SoundSet u;
	if (readFile(system::join(dir(), "user.bin"), v))
		unpack(v, u);
	for (const Sound& x : u.sounds)
		s->add("USER", x);
	auto r = std::make_shared<std::vector<uint8_t>>();
	bool ok = readFile(system::join(dir(), "firmware.bin"), *r) && r->size() >= ROM_MIN;
	{
		std::lock_guard<std::mutex> l(lock);
		userSounds = u.sounds;
		if (ok)
			rom = r;
	}
	publish(s);
}

/** "12_FRONT_Pads.MID" as a category name: capitals, no underscores, short. */
static std::string bankName(std::string f) {
	f = system::getStem(f);
	std::string o;
	for (char c : f) {
		if (c == '_' || c == '.')
			c = ' ';
		if ((unsigned char) c < 32 || (unsigned char) c > 126 || (c == ' ' && (o.empty() || o.back() == ' ')))
			continue;
		o += c;
	}
	o = string::uppercase(o);
	if (o.size() > 20)
		o.resize(20);
	while (!o.empty() && o.back() == ' ')
		o.pop_back();
	return o.empty() ? "BANK" : o;
}

bool Library::takeFolder(const std::string& folder) {
	state = COPYING;
	copied = 0;
	system::createDirectories(dir());
	std::vector<std::string> files = system::getEntries(folder, 6);
	std::sort(files.begin(), files.end());
	auto s = std::make_shared<SoundSet>();
	bool gotRom = false;
	std::vector<std::string> banks;
	for (const std::string& f : files) {
		std::string ext = string::lowercase(system::getExtension(f));
		if (ext == ".bin" && !gotRom) {
			uint64_t n = system::isFile(f) ? system::getFileSize(f) : 0;
			std::vector<uint8_t> v;
			if (n >= ROM_MIN && n <= ROM_MAX && readFile(f, v))
				gotRom = writeFile(system::join(dir(), "firmware.bin"), v);
		}
		else if (ext == ".xpl") {
			std::vector<uint8_t> v;
			Sound x;
			if (!readFile(f, v) || !parseXpl(std::string(v.begin(), v.end()), x.data()))
				continue;
			// "0048-Lead-HyperSaw.xpl"
			std::string n = system::getStem(f), cat = "OTHER";
			size_t a = n.find('-'), b = a == std::string::npos ? a : n.find('-', a + 1);
			if (b != std::string::npos)
				cat = string::uppercase(n.substr(a + 1, b - a - 1));
			s->add(cat.substr(0, CAT_BYTES - 1), x);
			copied++;
		}
		else if (ext == ".mid" || ext == ".syx")
			banks.push_back(f);
	}
	if (const ErApi* api = engineApi())
		for (const std::string& f : banks) {
			std::vector<uint8_t> v;
			if (!readFile(f, v) || v.size() > (4u << 20))
				continue;
			struct Ctx {
				SoundSet* s;
				std::string name;
				std::atomic<int>* n;
			} ctx = {s.get(), bankName(f), &copied};
			api->parseBank(v.data(), v.size(), [](void* u, const uint8_t* d) {
				Ctx* c = (Ctx*) u;
				Sound x;
				std::memcpy(x.data(), d, SINGLE_BYTES);
				c->s->add(c->name, x);
				(*c->n)++;
			}, &ctx);
		}
	if (!s->sounds.empty())
		writeFile(system::join(dir(), "library.bin"), pack(*s));
	return gotRom || !s->sounds.empty();
}

/** The folder of the OsTIrus plugin, in the usual places (only their first level: quick). */
static std::string findFolder() {
	std::vector<std::string> homes;
	for (const char* v : {"USERPROFILE", "HOME", "OneDrive"})
		if (const char* p = std::getenv(v))
			homes.push_back(p);
	for (const std::string& h : homes)
		for (const char* d : {"Desktop/MASTERBRAIN/MPC Plugins", "Desktop/MASTERBRAIN", "Desktop", "Documents", "Downloads"}) {
			std::string base = system::join(h, d);
			if (!system::isDirectory(base))
				continue;
			for (const std::string& e : system::getEntries(base))
				if (system::isDirectory(e) && string::lowercase(system::getFilename(e)).find("ostirus") != std::string::npos)
					return e;
		}
	return "";
}

void Library::run(std::string folder) {
	try {
		if (folder.empty()) {
			load();
			if (!firmware() || sounds()->sounds.empty())
				folder = findFolder();
		}
		if (!folder.empty()) {
			bool ok = takeFolder(folder);
			load();
			say(ok ? "" : "nothing found in that folder");
		}
		if (!firmware())
			say("no firmware: right-click, choose your folder");
	}
	catch (std::exception& e) {
		WARN("ERREGER library: %s", e.what());
		say("the folder could not be read");
	}
	state = READY;
	version++;
}

void Library::useFactory(void* engine) {
	const ErApi* api = engineApi();
	if (!api || !engine)
		return;
	{
		std::lock_guard<std::mutex> l(lock);
		for (const SoundSet::Category& c : set->cats)
			if (c.name != "USER")
				return;
	}
	auto s = std::make_shared<SoundSet>();
	int n = api->romPresets(engine);
	for (int i = 0; i < n; i++) {
		Sound x;
		if (api->romPreset(engine, i, x.data()))
			s->add(string::f("ROM %02d", i / 128 + 1), x);
	}
	if (s->sounds.empty())
		return;
	std::lock_guard<std::mutex> l(lock);
	for (const Sound& x : userSounds)
		s->add("USER", x);
	set = s;
	version++;
}

void Library::saveUser(const Sound& x) {
	SoundSet u;
	auto s = std::make_shared<SoundSet>(*sounds());
	s->add("USER", x);
	{
		std::lock_guard<std::mutex> l(lock);
		userSounds.push_back(x);
		for (const Sound& y : userSounds)
			u.add("USER", y);
	}
	system::createDirectories(dir());
	writeFile(system::join(dir(), "user.bin"), pack(u));
	publish(s);
}
