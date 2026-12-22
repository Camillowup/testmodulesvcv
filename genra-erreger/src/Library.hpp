// SPDX-License-Identifier: GPL-3.0-only
// The user's own firmware and sounds. Nothing of this comes with the plugin: on the first start the folder of the OsTIrus
// plugin for the MPC is looked for on this computer (Desktop, Desktop/MASTERBRAIN …) and copied once into Rack's user
// folder (Genra/Erreger): firmware.bin, library.bin (all .xpl presets and bank files packed), user.bin (own sounds).
// One library for every ERREGER in the process.
#pragma once
#include "plugin.hpp"
#include "PresetFile.hpp"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

typedef std::array<uint8_t, SINGLE_BYTES> Sound;

struct SoundSet {
	struct Category {
		std::string name;
		std::vector<int> items; // into sounds
	};
	std::vector<Sound> sounds;
	std::vector<Category> cats;
	int find(const std::string& cat) const {
		for (size_t i = 0; i < cats.size(); i++)
			if (cats[i].name == cat)
				return (int) i;
		return -1;
	}
	void add(const std::string& cat, const Sound& s);
};

struct Library {
	enum State { IDLE, SEARCHING, COPYING, READY };
	std::atomic<int> state{IDLE};
	std::atomic<int> copied{0};
	std::atomic<int> version{0};   // goes up with every change (firmware or sounds)
	static Library& get();
	~Library();
	static std::string dir();
	/** The first ERREGER in the patch: read what is there, else look for the folder. */
	void start();
	/** Takes firmware and sounds from a folder the user picked. */
	void import(const std::string& folder);
	std::shared_ptr<const SoundSet> sounds();
	std::shared_ptr<const std::vector<uint8_t>> firmware();
	/** Without a library of their own: the sounds in the firmware (called with the engine that booted). */
	void useFactory(void* engine);
	/** Own sounds: category USER. */
	void saveUser(const Sound& s);
	std::string message();

private:
	std::mutex lock;
	std::shared_ptr<const SoundSet> set = std::make_shared<SoundSet>();
	std::shared_ptr<const std::vector<uint8_t>> rom;
	std::string msg;
	std::thread worker;
	bool started = false;
	std::vector<Sound> userSounds;
	void run(std::string folder);
	bool takeFolder(const std::string& folder);
	void load();
	void publish(std::shared_ptr<SoundSet> s);
	void say(const std::string& s);
};
