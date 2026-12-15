// SPDX-License-Identifier: GPL-3.0-only
// KISTE's stems (2.3): the loop split into DRUMS, BASS, VOCAL and OTHER by Demucs v4 (htdemucs_ft, the four fine-tuned
// models), run by demucs.cpp (MIT, dep/demucs). Only on request, on a thread of its own; the model (4 files, ~340 MB) is
// downloaded once by the user (right-click). This header is plain C++11, so the module does not see Eigen.
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace kiste {
namespace stems {

enum Stem { S_DRUMS, S_BASS, S_VOCAL, S_OTHER, NUM_STEMS };
extern const char* const STEM_NAMES[NUM_STEMS]; // "DRUMS", "BASS", "VOCAL", "OTHER"

/** The model's files (htdemucs_ft: one per stem) and where they are downloaded from. */
extern const char* const MODEL_FILES[NUM_STEMS];
std::string modelUrl(int i);
/** All four files there (and not cut short)? */
bool modelPresent(const std::string& dir);

/** The four models in memory (~650 MB). Loaded once; shared by the separations while a KISTE keeps it. */
struct Models;
std::shared_ptr<Models> loadModels(const std::string& dir, std::string& err);

/** Splits stereo audio (any sample rate; it is resampled to 44.1 kHz and back) into the four stems, same length and
 *  rate. progress goes 0 .. 1; cancel stops it (returns false). Blocking: call it on a thread of its own. */
bool separate(const Models& m, const std::vector<float>& L, const std::vector<float>& R, float sr,
              std::vector<float> outL[NUM_STEMS], std::vector<float> outR[NUM_STEMS], std::atomic<float>& progress,
              const std::atomic<bool>& cancel, std::string& err);

} // namespace stems
} // namespace kiste
