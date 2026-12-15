// SPDX-License-Identifier: GPL-3.0-only
// KISTE's engine on its own (no Rack): a made-up record of known tempo – chords only, then a drum break, then the full
// groove – goes through the analysis; tempo, downbeats, FIND and the drum hits are checked, then STRETCH renders.
//   g++ -O2 -std=c++11 -Idep -Isrc test/kiste_test.cpp src/kiste/KisteDsp.cpp src/kiste/KisteTags.cpp -o kiste_test
//   ./kiste_test check
//   ./kiste_test file.mp3        (analyse a real record, writes the loops as WAV next to it: loop_groove.wav …)
#include "../src/kiste/KisteDsp.hpp"
#include "../src/kiste/KisteTags.hpp"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <functional>

using namespace kiste;

static int fails = 0;
static std::string string_f(const Part& p) {
	char b[32];
	std::snprintf(b, sizeof b, "%c%d ", 'A' + p.label, p.endBar - p.startBar);
	return b;
}
#define CHECK(c, ...)                                                                                                  \
	do {                                                                                                               \
		if (!(c)) {                                                                                                    \
			std::printf("FAIL: " __VA_ARGS__);                                                                         \
			std::printf("\n");                                                                                         \
			fails++;                                                                                                   \
		}                                                                                                              \
	} while (0)

// a made-up record: 96 BPM, 8 bars chords, 8 bars break (drums only), 16 bars groove (drums + bass + chords)
static Audio makeRecord(float bpm, double startOffset) {
	Audio a;
	a.sr = 44100.f;
	double beat = 60.0 / bpm * a.sr;
	int bars = 32;
	size_t n = (size_t) (startOffset + beat * 4 * bars + a.sr);
	a.L.assign(n, 0.f);
	a.R.assign(n, 0.f);
	std::mt19937 rng(5);
	std::normal_distribution<float> g(0.f, 1.f);
	auto add = [&](double at, int len, std::function<float(int)> f) {
		for (int i = 0; i < len; i++) {
			size_t k = (size_t) at + i;
			if (k < n) {
				float v = f(i);
				a.L[k] += v, a.R[k] += v;
			}
		}
	};
	for (int bar = 0; bar < bars; bar++) {
		bool chords = bar < 8 || bar >= 16, drums = bar >= 8;
		for (int st = 0; st < 16; st++) {
			double t = startOffset + (bar * 16 + st) * beat / 4;
			if (drums) {
				if (st == 0 || st == 8 || st == 10) // kick
					add(t, 12000, [&](int i) {
						float e = std::exp(-i / 2500.f);
						return 0.9f * e * std::sin(2 * M_PI * (50 + 90 * std::exp(-i / 400.f)) * i / 44100.f);
					});
				if (st == 4 || st == 12) // snare
					add(t, 9000, [&](int i) { return 0.5f * std::exp(-i / 1800.f) * (g(rng) * 0.8f + std::sin(2 * M_PI * 190 * i / 44100.f)); });
				if (st % 2 == 0) { // hat
					float x1 = 0;
					add(t, 2500, [&](int i) {
						float w = g(rng);
						float hp = w - x1;
						x1 = w;
						return 0.18f * std::exp(-i / 350.f) * hp;
					});
				}
			}
		}
		if (chords) { // a chord per bar, held
			double t = startOffset + bar * 4 * beat;
			const float fr[3] = {220.f, 277.f, 330.f};
			add(t, (int) (beat * 4), [&](int i) {
				float e = std::min(1.f, i / 2000.f) * 0.12f;
				return e * (std::sin(2 * M_PI * fr[0] * i / 44100.f) + std::sin(2 * M_PI * fr[1] * i / 44100.f) +
				            std::sin(2 * M_PI * fr[2] * i / 44100.f));
			});
		}
	}
	return a;
}

static void writeWav(const std::string& path, const Audio& a) {
	FILE* f = std::fopen(path.c_str(), "wb");
	if (!f)
		return;
	uint32_t n = (uint32_t) a.frames(), sr = (uint32_t) a.sr, bytes = n * 4;
	auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
	auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
	std::fwrite("RIFF", 1, 4, f), w32(36 + bytes), std::fwrite("WAVEfmt ", 1, 8, f);
	w32(16), w16(1), w16(2), w32(sr), w32(sr * 4), w16(4), w16(16), std::fwrite("data", 1, 4, f), w32(bytes);
	for (uint32_t i = 0; i < n; i++)
		for (int c = 0; c < 2; c++) {
			float v = std::max(-1.f, std::min(1.f, a.at(c, i)));
			w16((uint16_t) (int16_t) (v * 32767));
		}
	std::fclose(f);
}

/** The loop played by REPITCH at a tempo (the source map, as the module does it). */
static Audio playRepitch(const Audio& a, const Loop& lp, float bpm, int repeats) {
	Audio o;
	o.sr = 44100.f;
	double spb16 = 60.0 / bpm / 4 * o.sr;
	size_t n = (size_t) (spb16 * 16 * lp.bars * repeats);
	o.L.resize(n), o.R.resize(n);
	for (size_t i = 0; i < n; i++) {
		double p = std::fmod(i / spb16, 16.0 * lp.bars);
		double s = lp.srcAt(p, 0);
		o.L[i] = readAt(a.L, s);
		o.R[i] = readAt(a.R.empty() ? a.L : a.R, s);
	}
	return o;
}

// a made-up song: A (C major, drums) B (A minor, louder, bass) A B A, 8 bars each, at 100 BPM
static Audio makeSong() {
	Audio a;
	a.sr = 44100.f;
	const float bpm = 100.f;
	double beat = 60.0 / bpm * a.sr, off = 0.21 * a.sr;
	const int bars = 40;
	size_t n = (size_t) (off + beat * 4 * bars + a.sr);
	a.L.assign(n, 0.f);
	a.R.assign(n, 0.f);
	std::mt19937 rng(9);
	std::normal_distribution<float> g(0.f, 1.f);
	auto add = [&](double at, int len, std::function<float(int)> f) {
		for (int i = 0; i < len; i++) {
			size_t k = (size_t) at + i;
			if (k < n) {
				float v = f(i);
				a.L[k] += v, a.R[k] += v;
			}
		}
	};
	for (int bar = 0; bar < bars; bar++) {
		bool b = (bar / 8) % 2 == 1;
		for (int st = 0; st < 16; st++) {
			double t = off + (bar * 16 + st) * beat / 4;
			if (st == 0 || st == 8 || (b && st == 10))
				add(t, 9000, [&](int i) {
					return 0.8f * std::exp(-i / 2200.f) * std::sin(2 * M_PI * (50 + 80 * std::exp(-i / 400.f)) * i / 44100.f);
				});
			if (st == 4 || st == 12)
				add(t, 7000, [&](int i) { return (b ? 0.5f : 0.3f) * std::exp(-i / 1500.f) * g(rng); });
			if (st % 2 == 0) {
				float x1 = 0;
				add(t, 2000, [&](int i) {
					float w = g(rng), hp = w - x1;
					x1 = w;
					return 0.12f * std::exp(-i / 300.f) * hp;
				});
			}
		}
		double t = off + bar * 4 * beat;
		// C E G  or  A C E (with two harmonics), held over the bar
		const float cMaj[3] = {261.63f, 329.63f, 392.f}, aMin[3] = {220.f, 261.63f, 329.63f};
		const float* fr = b ? aMin : cMaj;
		float amp = b ? 0.09f : 0.06f;
		add(t, (int) (beat * 4), [&](int i) {
			float e = std::min(1.f, i / 1500.f) * amp, v = 0;
			for (int k = 0; k < 3; k++)
				v += std::sin(2 * M_PI * fr[k] * i / 44100.f) + 0.4f * std::sin(4 * M_PI * fr[k] * i / 44100.f);
			return e * v;
		});
		if (b) // a bass on A
			add(t, (int) (beat * 4), [&](int i) { return 0.25f * std::min(1.f, i / 800.f) * std::sin(2 * M_PI * 55.f * i / 44100.f); });
	}
	return a;
}

int main(int argc, char** argv) {
	if (argc > 1 && std::string(argv[1]) != "check") {
		Audio a;
		std::string err;
		if (!decodeFile(argv[1], a, err)) {
			std::printf("decode: %s\n", err.c_str());
			return 1;
		}
		std::printf("%zu frames, %.0f Hz, %s\n", a.frames(), a.sr, a.R.empty() ? "mono" : "stereo");
		Analysis an;
		analyse(a, an);
		std::printf("ok %d  BPM %.2f  beats %zu  downbeat phase %d  key %s\n", an.ok, an.bpm, an.beats.size(), an.downPhase,
		            keyName(an.key).c_str());
		std::printf("parts:");
		for (const Part& p : an.parts)
			std::printf(" %c%s(%d-%d)", 'A' + p.label, p.label == an.chorusLabel ? "*" : "", p.startBar, p.endBar);
		std::printf("\nchords:");
		for (int c : an.barChord)
			std::printf(" %s", c < 0 ? "-" : chordName(c).c_str());
		std::printf("\n");
		const char* names[NUM_FIND] = {"groove", "break", "music", "any", "vocal", "nodrums", "bass"};
		int bars = argc > 2 ? std::atoi(argv[2]) : 2;
		for (int f = 0; f < NUM_FIND; f++) {
			auto& pl = an.places[barsIndex(bars)][f];
			std::printf("%-6s:", names[f]);
			for (auto& p : pl)
				std::printf(" %.1fs(%.2f)", an.beats[p.beat] / a.sr, p.score);
			std::printf("\n");
			if (!pl.empty()) {
				Loop lp;
				if (makeLoop(an, pl[0].beat, bars, lp)) {
					writeWav(std::string("loop_") + names[f] + ".wav", playRepitch(a, lp, 92.f, 4));
					Audio st;
					double outLen = 60.0 / 92.0 * 4 * bars * a.sr;
					if (renderStretched(a, lp, 0, outLen, 0, st)) {
						Audio rep = st;
						for (int r = 1; r < 4; r++) {
							rep.L.insert(rep.L.end(), st.L.begin(), st.L.end());
							if (!st.R.empty())
								rep.R.insert(rep.R.end(), st.R.begin(), st.R.end());
						}
						writeWav(std::string("loop_") + names[f] + "_stretch.wav", rep);
					}
					Hits hits;
					findHits(an, lp.beat, bars, 0.5f, hits);
					for (int d = 0; d < NUM_DRUMS; d++) {
						std::printf("   %c ", "KSH"[d]);
						for (size_t s = 0; s < hits.steps.size(); s++)
							std::printf("%c", (hits.steps[s] >> d & 1) ? 'X' : '.');
						std::printf("\n");
					}
				}
			}
		}
		return 0;
	}
	// ---- the made-up record
	for (float bpm : {96.f, 84.f, 122.f}) {
		double off = 0.37 * 44100;
		Audio a = makeRecord(bpm, off);
		Analysis an;
		analyse(a, an);
		std::printf("record %.0f BPM: found %.2f, %zu beats, phase %d\n", bpm, an.bpm, an.beats.size(), an.downPhase);
		CHECK(an.ok, "analysis failed");
		CHECK(std::fabs(an.bpm - bpm) < bpm * 0.03f, "tempo %.2f instead of %.0f", an.bpm, bpm);
		// a downbeat near the start of bar 8 (the break)
		double bar8 = off + 8 * 4 * 60.0 / bpm * 44100;
		bool found = false;
		for (size_t i = 0; i < an.beats.size(); i++)
			if ((((int) i - an.downPhase) % 4 + 4) % 4 == 0 && std::fabs(an.beats[i] - bar8) < 0.03 * 44100)
				found = true;
		CHECK(found, "no downbeat at bar 8 (%.0f BPM)", bpm);
		auto barOf = [&](const Place& p) { return (an.beats[p.beat] - off) / (4 * 60.0 / bpm * 44100); };
		auto& br = an.places[1][F_BREAK];
		auto& mu = an.places[1][F_MUSIC];
		auto& gr = an.places[1][F_GROOVE];
		CHECK(!br.empty() && !mu.empty() && !gr.empty(), "no places");
		if (!br.empty()) {
			double b = barOf(br[0]);
			std::printf("  BREAK at bar %.2f, MUSIC at bar %.2f, GROOVE at bar %.2f\n", b, barOf(mu[0]), barOf(gr[0]));
			CHECK(b > 7.9 && b < 14.1, "BREAK not in the break (bar %.2f)", b);
			CHECK(barOf(mu[0]) < 6.1, "MUSIC not in the intro (bar %.2f)", barOf(mu[0]));
			CHECK(barOf(gr[0]) > 15.9, "GROOVE not in the groove (bar %.2f)", barOf(gr[0]));
			Hits h;
			findHits(an, br[0].beat, 1, 0.5f, h);
			const char* want[3] = {"X.......X.X.....", "....X.......X...", "X.X.X.X.X.X.X.X."};
			for (int d = 0; d < NUM_DRUMS; d++) {
				std::string got;
				for (auto s : h.steps)
					got += (s >> d & 1) ? 'X' : '.';
				std::printf("  %c %s\n", "KSH"[d], got.c_str());
				int miss = 0;
				for (int s = 0; s < 16; s++)
					if (want[d][s] == 'X' && got[s] != 'X')
						miss++;
				CHECK(miss <= (d == 2 ? 4 : 0), "drum %d misses %d hits", d, miss);
			}
			std::vector<float> L, R;
			cutOneShot(a, h.best[D_KICK], D_KICK, L, R);
			CHECK(L.size() > 1000, "no kick cut out");
			Loop lp;
			CHECK(makeLoop(an, br[0].beat, 2, lp), "no loop");
			Audio st;
			double outLen = 60.0 / 100.0 * 8 * a.sr;
			CHECK(renderStretched(a, lp, 0, outLen, 0, st) && st.frames() == (size_t) std::llround(outLen), "stretch");
			bool nan = false;
			for (float v : st.L)
				if (!std::isfinite(v))
					nan = true;
			CHECK(!nan, "NaN in stretch");
		}
	}
	// the isolator: LOW and MID killed leaves only highs
	{
		Isolator iso;
		iso.setup(44100);
		float t[3] = {0, 0, 1};
		double eIn = 0, eOut = 0;
		for (int i = 0; i < 44100; i++) {
			float x = std::sin(2 * M_PI * 80 * i / 44100.0), l = x, r = x;
			iso.process(l, r, t);
			if (i > 4410)
				eIn += x * x, eOut += l * l;
		}
		CHECK(eOut < eIn * 0.01, "LOW kill leaves %.3f", eOut / eIn);
		float flat[3] = {1, 1, 1};
		Isolator iso2;
		iso2.setup(44100);
		eIn = eOut = 0;
		for (int i = 0; i < 44100; i++) {
			float x = std::sin(2 * M_PI * 1000 * i / 44100.0), l = x, r = x;
			iso2.process(l, r, flat);
			if (i > 4410)
				eIn += x * x, eOut += l * l;
		}
		CHECK(std::fabs(eOut / eIn - 1) < 0.05, "flat EQ changes the level %.3f", eOut / eIn);
	}
	// COLOR: the filter's two sides, no NaN, levels kept in bounds
	{
		auto run = [](float freq, float fil, float drv, float cr, float pu, double& peak) {
			Color col;
			col.setup(44100);
			double eIn = 0, eOut = 0;
			peak = 0;
			for (int i = 0; i < 88200; i++) {
				float x = 0.5f * std::sin(2 * M_PI * freq * i / 44100.0), l = x, r = x;
				col.process(l, r, fil, drv, cr, pu);
				if (!std::isfinite(l))
					return -1.0;
				if (i > 44100)
					eIn += x * x, eOut += l * l, peak = std::max(peak, (double) std::fabs(l));
			}
			return eOut / eIn;
		};
		double pk;
		double flat = run(1000, 0.5f, 0, 0, 0, pk);
		CHECK(std::fabs(flat - 1) < 0.02, "FILTER in the middle changes the level %.3f", flat);
		double lp = run(6000, 0.1f, 0, 0, 0, pk);
		CHECK(lp >= 0 && lp < 0.05, "low pass leaves %.3f of 6 kHz", lp);
		double hp = run(60, 0.9f, 0, 0, 0, pk);
		CHECK(hp >= 0 && hp < 0.05, "high pass leaves %.3f of 60 Hz", hp);
		double dr = run(200, 0.5f, 1.f, 0, 0, pk);
		CHECK(dr > 0.2 && dr < 3 && pk < 1.5, "DRIVE level %.3f peak %.3f", dr, pk);
		double cr = run(200, 0.5f, 0, 1.f, 0, pk);
		CHECK(cr > 0.1 && cr < 3, "CRUSH level %.3f", cr);
		double pu = run(200, 0.5f, 0, 0, 1.f, pk);
		CHECK(pu > 0.2 && pu < 4 && pk <= 1.0, "PUNCH level %.3f peak %.3f", pu, pk);
		std::printf("COLOR: flat %.3f, LP %.4f, HP %.4f, drive %.2f, crush %.2f, punch %.2f\n", flat, lp, hp, dr, cr, pu);
	}
	// writeWav and back: 24 bit and float
	{
		Audio a;
		a.sr = 48000.f;
		for (int i = 0; i < 6000; i++)
			a.L.push_back(0.5f * std::sin(i * 0.01f)), a.R.push_back(-0.25f);
		for (int bits : {24, 32}) {
			std::string path = bits == 24 ? "kiste_test_24.wav" : "kiste_test_32.wav";
			CHECK(writeWav(path, a, 0, a.frames(), bits), "writeWav %d", bits);
			Audio b;
			std::string err;
			CHECK(decodeFile(path, b, err) && b.frames() == a.frames() && b.sr == 48000.f, "read back %d: %s", bits, err.c_str());
			if (b.frames() == a.frames())
				CHECK(std::fabs(b.L[1234] - a.L[1234]) < 1e-4f && std::fabs(b.R[10] + 0.25f) < 1e-4f, "WAV %d differs", bits);
			std::remove(path.c_str());
		}
	}
	// MP3 tags: an ID3v2.3 tag (artist in UTF-16, a numbered genre, a picture to skip) and an ID3v1 at the end
	{
		std::vector<unsigned char> f;
		auto frame = [&](const char* id, const std::vector<unsigned char>& body) {
			f.insert(f.end(), id, id + 4);
			uint32_t n = (uint32_t) body.size();
			f.push_back((unsigned char) (n >> 24)), f.push_back((unsigned char) (n >> 16)), f.push_back((unsigned char) (n >> 8)),
			    f.push_back((unsigned char) n);
			f.push_back(0), f.push_back(0);
			f.insert(f.end(), body.begin(), body.end());
		};
		std::vector<unsigned char> art = {1, 0xFF, 0xFE};
		for (const char* c = "M\xE4rz"; *c; c++)
			art.push_back((unsigned char) *c), art.push_back(0);
		frame("TPE1", art);
		frame("APIC", std::vector<unsigned char>(5000, 7));
		std::string title = "Cissy Strut";
		std::vector<unsigned char> tt = {0};
		tt.insert(tt.end(), title.begin(), title.end());
		frame("TIT2", tt);
		frame("TCON", {0, '(', '4', '2', ')'});
		frame("TYER", {0, '1', '9', '6', '9'});
		uint32_t size = (uint32_t) f.size();
		std::vector<unsigned char> head = {'I', 'D', '3', 3, 0, 0, (unsigned char) ((size >> 21) & 0x7F),
		                                   (unsigned char) ((size >> 14) & 0x7F), (unsigned char) ((size >> 7) & 0x7F),
		                                   (unsigned char) (size & 0x7F)};
		f.insert(f.begin(), head.begin(), head.end());
		for (int i = 0; i < 2000; i++)
			f.push_back(0xFF);
		FILE* o = std::fopen("kiste_tags.mp3", "wb");
		std::fwrite(f.data(), 1, f.size(), o);
		std::fclose(o);
		Tags t;
		bool ok = readTags("kiste_tags.mp3", t);
		std::printf("tags: [%s] [%s] [%s] %d\n", t.artist.c_str(), t.title.c_str(), t.genre.c_str(), t.year);
		CHECK(ok && t.artist == "M\xC3\xA4rz" && t.title == "Cissy Strut" && t.genre == "Soul" && t.year == 1969, "ID3v2 tags");
		std::remove("kiste_tags.mp3");
	}
	// ---- 2.2: the new FIND kinds, the song's parts, key and chords, the tempo reading
	{
		Audio a = makeRecord(96.f, 0.37 * 44100);
		Analysis an;
		analyse(a, an);
		auto& nd = an.places[1][F_NODRUMS];
		CHECK(!an.places[1][F_VOCAL].empty() && !an.places[1][F_BASS].empty(), "no VOCAL / BASS places");
		CHECK(!nd.empty(), "no NO DRUMS place");
		if (!nd.empty()) {
			double bar = (an.beats[nd[0].beat] - 0.37 * 44100) / (4 * 60.0 / 96 * 44100);
			std::printf("NO DRUMS at bar %.2f (%zu places)\n", bar, nd.size());
			CHECK(bar < 6.1, "NO DRUMS not in the intro (bar %.2f)", bar);
			for (const Place& p : nd)
				CHECK((an.beats[p.beat] - 0.37 * 44100) / (4 * 60.0 / 96 * 44100) < 7.1, "NO DRUMS place with drums");
		}
		// the tempo reading: half time takes twice the record, double time half of it
		Loop l1, lh, ld;
		int b0 = an.places[1][F_GROOVE].empty() ? 40 : an.places[1][F_GROOVE][0].beat - 16;
		CHECK(makeLoopT(an, b0, 1, 1.f, l1) && makeLoopT(an, b0, 1, 0.5f, lh) && makeLoopT(an, b0, 1, 2.f, ld), "makeLoopT");
		if (l1.beatPos.size() == 5 && lh.beatPos.size() == 5 && ld.beatPos.size() == 5) {
			double r1 = lh.length() / l1.length(), r2 = ld.length() / l1.length();
			std::printf("tempo reading: half %.3f, double %.3f; loop BPM %.1f / %.1f / %.1f\n", r1, r2, l1.bpm(a.sr), lh.bpm(a.sr), ld.bpm(a.sr));
			CHECK(std::fabs(r1 - 2) < 0.05 && std::fabs(r2 - 0.5) < 0.05, "tempo reading lengths %.3f %.3f", r1, r2);
		}
		CHECK(autoTempo(130, 80) == 0.5f && autoTempo(96, 92) == 1.f && autoTempo(65, 128) == 2.f && autoTempo(100, 0) == 1.f,
		      "AUTO tempo reading");
		// a big jump (130 -> 80) renders with the finer settings, clean and at length
		Loop l2;
		if (makeLoop(an, b0, 2, l2)) {
			Audio st;
			double outLen = l2.length() * 1.625;
			CHECK(renderStretched(a, l2, 0, outLen, 0, st) && st.frames() == (size_t) std::llround(outLen), "big stretch");
			bool bad = false;
			for (float v : st.L)
				if (!std::isfinite(v) || std::fabs(v) > 4.f)
					bad = true;
			CHECK(!bad, "big stretch: NaN or too loud");
		}
	}
	{
		Audio a = makeSong();
		Analysis an;
		analyse(a, an);
		std::string form;
		for (const Part& p : an.parts)
			form += string_f(p);
		std::printf("song: %.2f BPM, %zu bars, key %s, parts %s, chorus %c\n", an.bpm, an.barBeat.size(), keyName(an.key).c_str(),
		            form.c_str(), an.chorusLabel < 0 ? '-' : 'A' + an.chorusLabel);
		CHECK(an.ok, "song analysis");
		CHECK(an.key == 0 || an.key == 12 + 9, "key %s (want C MAJ or A MIN)", keyName(an.key).c_str());
		// the parts: changes near bars 8, 16, 24, 32; A B A B A
		CHECK(an.parts.size() == 5, "%zu parts instead of 5", an.parts.size());
		if (an.parts.size() == 5) {
			int bar0 = an.barAt(0.21 * 44100 + 100) < 0 ? 0 : an.barAt(0.21 * 44100 + 100);
			for (int i = 1; i < 5; i++)
				CHECK(an.parts[i].startBar - bar0 == 8 * i, "part %d starts at bar %d", i, an.parts[i].startBar - bar0);
			CHECK(an.parts[0].label == an.parts[2].label && an.parts[2].label == an.parts[4].label &&
			          an.parts[1].label == an.parts[3].label && an.parts[0].label != an.parts[1].label,
			      "labels not A B A B A");
		}
		// chords: C in A, Am in B
		int okC = 0, okA = 0, nC = 0, nA = 0;
		for (int b = 0; b < (int) an.barChord.size(); b++) {
			double t = (an.beats[an.barBeat[b]] - 0.21 * 44100) / (4 * 60.0 / 100 * 44100);
			int sec = (int) std::floor(t + 0.5) / 8;
			if (sec < 0 || sec > 4)
				continue;
			if (sec % 2 == 0)
				nC++, okC += an.barChord[b] == 0;
			else
				nA++, okA += an.barChord[b] == 12 + 9;
		}
		std::printf("chords: C %d of %d, Am %d of %d\n", okC, nC, okA, nA);
		CHECK(okC >= nC * 0.8 && okA >= nA * 0.8, "chords C %d/%d Am %d/%d", okC, nC, okA, nA);
	}
	// CRUSH (2.2): darker, the low end kept
	{
		auto energy = [](float freq, float cr) {
			Color col;
			col.setup(44100);
			double eIn = 0, eOut = 0;
			for (int i = 0; i < 88200; i++) {
				float x = 0.4f * std::sin(2 * M_PI * freq * i / 44100.0), l = x, r = x;
				col.process(l, r, 0.5f, 0, cr, 0);
				if (i > 44100)
					eIn += x * x, eOut += l * l;
			}
			return eOut / eIn;
		};
		double lo = energy(80, 0.7f), hi = energy(7000, 0.7f), hiFull = energy(7000, 1.f);
		std::printf("CRUSH 0.7: 80 Hz %.2f, 7 kHz %.3f; CRUSH 1: 7 kHz %.3f\n", lo, hi, hiFull);
		CHECK(lo > 0.8 && lo < 1.7, "CRUSH loses the low end (%.2f)", lo);
		CHECK(hi < lo * 0.5, "CRUSH not darker (7 kHz %.3f, 80 Hz %.3f)", hi, lo);
	}
	if (fails)
		std::printf("%d checks failed\n", fails);
	else
		std::printf("all checks passed\n");
	return fails ? 1 : 0;
}
