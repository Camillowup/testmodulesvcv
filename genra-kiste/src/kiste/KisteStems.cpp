// SPDX-License-Identifier: GPL-3.0-only
// KISTE's stems: Demucs v4 fine-tuned (htdemucs_ft) through demucs.cpp. Compiled as C++17 with Eigen (see Makefile).
#include "KisteStems.hpp"
#include "../../dep/demucs/model.hpp"
#include <cmath>
#include <cstdio>
#include <exception>
#include <thread>

namespace kiste {
namespace stems {

const char* const STEM_NAMES[NUM_STEMS] = {"DRUMS", "BASS", "VOCAL", "OTHER"};
// one fine-tuned model per stem, in the order of STEM_NAMES
const char* const MODEL_FILES[NUM_STEMS] = {"ggml-model-htdemucs_ft_drums-4s-f16.bin", "ggml-model-htdemucs_ft_bass-4s-f16.bin",
                                            "ggml-model-htdemucs_ft_vocals-4s-f16.bin",
                                            "ggml-model-htdemucs_ft_other-4s-f16.bin"};
// demucs' own order of the sources: drums, bass, other, vocals
static const int DEMUCS_INDEX[NUM_STEMS] = {0, 1, 3, 2};

std::string modelUrl(int i) {
	// the weights converted for demucs.cpp (Hugging Face, dataset Retrobear/demucs.cpp, MIT tag; the original weights by
	// Meta AI, see licenses/NOTICE.md)
	return std::string("https://huggingface.co/datasets/Retrobear/demucs.cpp/resolve/main/") + MODEL_FILES[i];
}

static std::string join(const std::string& dir, const std::string& f) {
	if (dir.empty())
		return f;
	char last = dir[dir.size() - 1];
	return (last == '/' || last == '\\') ? dir + f : dir + "/" + f;
}

static long fileSize(const std::string& path) {
	std::FILE* f = std::fopen(path.c_str(), "rb");
	if (!f)
		return -1;
	std::fseek(f, 0, SEEK_END);
	long n = std::ftell(f);
	std::fclose(f);
	return n;
}

bool modelPresent(const std::string& dir) {
	for (int i = 0; i < NUM_STEMS; i++)
		if (fileSize(join(dir, MODEL_FILES[i])) < 80L * 1000 * 1000) // (~84 MB each; less: a download cut short)
			return false;
	return true;
}

struct Models {
	std::unique_ptr<demucscpp::demucs_model> m[NUM_STEMS];
};

std::shared_ptr<Models> loadModels(const std::string& dir, std::string& err) {
	std::shared_ptr<Models> ms = std::make_shared<Models>();
	try {
		for (int i = 0; i < NUM_STEMS; i++) {
			ms->m[i].reset(new demucscpp::demucs_model());
			if (!demucscpp::load_demucs_model(join(dir, MODEL_FILES[i]), ms->m[i].get())) {
				err = std::string("CANNOT LOAD ") + STEM_NAMES[i];
				return nullptr;
			}
		}
	}
	catch (const std::exception& e) {
		err = std::string("MODEL: ") + e.what();
		return nullptr;
	}
	return ms;
}

namespace {
struct Stopped {};

/** Cubic read (as KisteDsp's readAt). */
inline float readAt(const std::vector<float>& v, double pos) {
	long i = (long) std::floor(pos);
	if (i < 1 || i + 2 >= (long) v.size())
		return (i >= 0 && i < (long) v.size()) ? v[i] : 0.f;
	float t = (float) (pos - i);
	float xm = v[i - 1], x0 = v[i], x1 = v[i + 1], x2 = v[i + 2];
	float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
	return ((c3 * t + c2) * t + c1) * t + x0;
}

std::vector<float> resample(const std::vector<float>& v, double from, double to, size_t n) {
	std::vector<float> out(n);
	double step = from / to;
	for (size_t i = 0; i < n; i++)
		out[i] = readAt(v, i * step);
	return out;
}
} // namespace

bool separate(const Models& m, const std::vector<float>& L, const std::vector<float>& R, float sr,
              std::vector<float> outL[NUM_STEMS], std::vector<float> outR[NUM_STEMS], std::atomic<float>& progress,
              const std::atomic<bool>& cancel, std::string& err) {
	const double SR = demucscpp::SUPPORTED_SAMPLE_RATE;
	size_t n = L.size();
	if (n < 1024) {
		err = "TOO SHORT";
		return false;
	}
	const std::vector<float>& Rr = R.empty() ? L : R;
	bool same = std::fabs(sr - SR) < 0.5;
	size_t n44 = same ? n : (size_t) std::llround(n * SR / sr);
	std::vector<float> l44 = same ? L : resample(L, sr, SR, n44), r44 = same ? Rr : resample(Rr, sr, SR, n44);
	Eigen::MatrixXf audio(2, (Eigen::Index) n44);
	for (size_t i = 0; i < n44; i++)
		audio(0, (Eigen::Index) i) = l44[i], audio(1, (Eigen::Index) i) = r44[i];
	// the four models side by side (one thread each, if there are cores enough)
	std::atomic<float> part[NUM_STEMS];
	for (auto& p : part)
		p = 0.f;
	Eigen::Tensor3dXf res[NUM_STEMS];
	std::string errs[NUM_STEMS];
	bool ok[NUM_STEMS] = {false, false, false, false};
	auto run = [&](int i) {
		try {
			demucscpp::ProgressCallback cb = [&, i](float p, const std::string&) {
				part[i] = p;
				progress = (part[0] + part[1] + part[2] + part[3]) / NUM_STEMS;
				if (cancel.load())
					throw Stopped();
			};
			res[i] = demucscpp::demucs_inference(*m.m[i], audio, cb);
			ok[i] = res[i].dimension(0) >= 4 && res[i].dimension(2) >= (Eigen::Index) n44;
			if (!ok[i])
				errs[i] = "NO RESULT";
		}
		catch (const Stopped&) {
			errs[i] = "STOPPED";
		}
		catch (const std::exception& e) {
			errs[i] = e.what();
		}
		catch (...) {
			errs[i] = "FAILED";
		}
	};
	unsigned cores = std::thread::hardware_concurrency();
	if (cores >= 4) {
		std::vector<std::thread> th;
		for (int i = 0; i < NUM_STEMS; i++)
			th.emplace_back(run, i);
		for (auto& t : th)
			t.join();
	} else
		for (int i = 0; i < NUM_STEMS && !cancel.load(); i++)
			run(i);
	for (int i = 0; i < NUM_STEMS; i++)
		if (!ok[i]) {
			err = cancel.load() ? "STOPPED" : std::string(STEM_NAMES[i]) + ": " + errs[i];
			return false;
		}
	// each model gives its own stem; back to the record's rate
	for (int i = 0; i < NUM_STEMS; i++) {
		int src = DEMUCS_INDEX[i];
		std::vector<float> a(n44), b(n44);
		for (size_t k = 0; k < n44; k++)
			a[k] = res[i](src, 0, (Eigen::Index) k), b[k] = res[i](src, 1, (Eigen::Index) k);
		outL[i] = same ? a : resample(a, SR, sr, n);
		outR[i] = same ? b : resample(b, SR, sr, n);
	}
	progress = 1.f;
	return true;
}

} // namespace stems
} // namespace kiste
