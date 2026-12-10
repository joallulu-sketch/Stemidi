// Offline accuracy test for the analyzer using synthetic signals.
#include "../Source/dsp/Analyzer.h"
#include <cstdio>
#include <random>
#include <string>

using namespace a2m;
struct Ref { int note; double on, off; };

static void addTone (std::vector<float>& y, double sr, int note, double on, double off, float amp, int harmonics, bool pluck)
{
    const double f = midiToFreq ((float) note);
    const size_t a = (size_t) (on * sr), b = std::min (y.size(), (size_t) (off * sr));
    double ph = 0;
    for (size_t i = a; i < b; ++i)
    {
        const double t = (i - a) / sr, rem = (b - i) / sr;
        double envl = std::min (1.0, t / 0.005) * std::min (1.0, rem / 0.01);
        if (pluck) envl *= std::exp (-t * 2.0);
        double v = 0;
        for (int h = 1; h <= harmonics; ++h)
            if (f * h < sr * 0.45) v += std::sin (ph * h) / h;
        y[i] += (float) (amp * envl * v);
        ph += 2 * M_PI * f / sr;
    }
}

static std::vector<NoteEvent> run (const std::vector<float>& y, double sr, Settings s, int& latency)
{
    Analyzer an; an.prepare (sr); latency = an.getLatency();
    std::vector<NoteEvent> ev; an.setSettings (s, ev);
    for (size_t i = 0; i < y.size(); i += 512)
        an.push (y.data() + i, (int) std::min<size_t> (512, y.size() - i), ev);
    an.finish (ev);
    return ev;
}

static void score (const char* name, const std::vector<Ref>& refs, const std::vector<NoteEvent>& ev, double sr, double tol)
{
    struct N { int note; double on, off; bool used = false; };
    std::vector<N> det; std::vector<int> open (128, -1);
    for (auto& e : ev)
    {
        if (e.on) { open[(size_t) e.note] = (int) det.size(); det.push_back ({ e.note, e.sample / sr, -1 }); }
        else if (open[(size_t) e.note] >= 0) { det[(size_t) open[(size_t) e.note]].off = e.sample / sr; open[(size_t) e.note] = -1; }
    }
    int hit = 0; double err = 0, maxErr = 0;
    for (auto& r : refs)
    {
        for (auto& d : det)
            if (! d.used && d.note == r.note && std::abs (d.on - r.on) < tol)
            { d.used = true; ++hit; err += std::abs (d.on - r.on); maxErr = std::max (maxErr, std::abs (d.on - r.on)); break; }
    }
    std::printf ("%-28s ref=%3zu det=%3zu hit=%3d  recall=%5.1f%%  precision=%5.1f%%  onsetErr avg=%5.1fms max=%5.1fms\n",
                 name, refs.size(), det.size(), hit, 100.0 * hit / refs.size(), det.empty() ? 0 : 100.0 * hit / det.size(),
                 hit ? 1000 * err / hit : 0, 1000 * maxErr);
    if (getenv ("VERBOSE"))
        for (auto& d : det) std::printf ("   det %3d on=%.3f off=%.3f %s\n", d.note, d.on, d.off, d.used ? "" : "<-- extra");
}

#ifndef SRS
#define SRS { 44100.0, 48000.0, 96000.0 }
#endif
int main()
{
    std::mt19937 rng (1);
    for (double sr : SRS)
    {
        std::printf ("=== sample rate %.0f ===\n", sr);
        int lat = 0;
        // ---------- MONO melody: gaps, legato, repeated notes, wide range ----------
        {
            std::vector<float> y ((size_t) (sr * 14), 0.0f);
            std::vector<Ref> refs;
            std::uniform_int_distribution<int> nd (36, 84);
            double t = 0.3;
            for (int i = 0; i < 40; ++i)
            {
                const int n = nd (rng);
                const double len = 0.12 + (i % 5) * 0.06;
                const bool legato = (i % 4 == 1);
                refs.push_back ({ n, t, t + len });
                addTone (y, sr, n, t, t + len, 0.3f, 12, false);
                t += len + (legato ? 0.0 : 0.08);
            }
            // repeated same pitch with small gaps
            for (int i = 0; i < 6; ++i) { refs.push_back ({ 57, t, t + 0.15 }); addTone (y, sr, 57, t, t + 0.15, 0.3f, 8, false); t += 0.2; }
            Settings s; s.mode = Mode::Mono;
            score ("mono melody (saw)", refs, run (y, sr, s, lat), sr, 0.03);
        }
        // ---------- MONO bass (plucked, low) ----------
        {
            std::vector<float> y ((size_t) (sr * 8), 0.0f);
            std::vector<Ref> refs; double t = 0.2;
            const int line[] = { 28, 31, 33, 35, 36, 40, 43, 38, 33, 30, 28, 45, 47, 40, 31, 33 };
            for (int n : line) { refs.push_back ({ n, t, t + 0.35 }); addTone (y, sr, n, t, t + 0.35, 0.5f, 10, true); t += 0.42; }
            Settings s; s.mode = Mode::Mono; s.lowNote = 24; s.highNote = 72;
            score ("mono bass (plucked, E1..B2)", refs, run (y, sr, s, lat), sr, 0.035);
        }
        // ---------- POLY chords ----------
        {
            std::vector<float> y ((size_t) (sr * 10), 0.0f);
            std::vector<Ref> refs; double t = 0.2;
            const int chords[][4] = { { 48, 52, 55, 60 }, { 53, 57, 60, 65 }, { 55, 59, 62, 67 }, { 45, 52, 57, 60 },
                                      { 50, 53, 57, 62 }, { 43, 50, 55, 59 }, { 48, 55, 64, 67 }, { 52, 56, 59, 64 } };
            for (auto& c : chords)
            {
                for (int k = 0; k < 4; ++k) { refs.push_back ({ c[k], t, t + 0.8 }); addTone (y, sr, c[k], t, t + 0.8, 0.12f, 8, false); }
                t += 1.0;
            }
            Settings s; s.mode = Mode::Poly; s.maxPolyphony = 4;
            score ("poly 4-note chords", refs, run (y, sr, s, lat), sr, 0.06);
        }
        // ---------- DRUMS ----------
        {
            std::vector<float> y ((size_t) (sr * 13), 0.0f);
            std::vector<Ref> refs;
            std::normal_distribution<float> nz (0, 1);
            auto kick = [&] (double t) {
                size_t a = (size_t) (t * sr); double ph = 0;
                for (size_t i = 0; i < (size_t) (0.25 * sr) && a + i < y.size(); ++i)
                { double tt = i / sr; double f = 50 + 100 * std::exp (-tt * 30); ph += 2 * M_PI * f / sr; y[a + i] += (float) (0.8 * std::exp (-tt * 12) * std::sin (ph)); }
                refs.push_back ({ 36, t, t + 0.06 }); };
            auto snare = [&] (double t) {
                size_t a = (size_t) (t * sr); float lp = 0;
                for (size_t i = 0; i < (size_t) (0.18 * sr) && a + i < y.size(); ++i)
                { double tt = i / sr; float n = nz (rng); lp = 0.5f * lp + 0.5f * n;
                  y[a + i] += (float) (0.4 * std::exp (-tt * 18) * lp + 0.3 * std::exp (-tt * 25) * std::sin (2 * M_PI * 190 * tt)); }
                refs.push_back ({ 38, t, t + 0.06 }); };
            auto hat = [&] (double t) {
                size_t a = (size_t) (t * sr); float prev = 0;
                for (size_t i = 0; i < (size_t) (0.06 * sr) && a + i < y.size(); ++i)
                { double tt = i / sr; float n = nz (rng); float hp = n - prev; prev = n; y[a + i] += (float) (0.15 * std::exp (-tt * 60) * hp); }
                refs.push_back ({ 42, t, t + 0.06 }); };
            const double beat = 0.5; double t = 0.2;
            for (int bar = 0; bar < 6; ++bar)
                for (int s16 = 0; s16 < 8; ++s16)
                {
                    const double tt = t + bar * 4 * beat + s16 * beat * 0.5;
                    if (s16 == 0 || s16 == 4 || (bar % 2 && s16 == 5)) kick (tt);
                    if (s16 == 2 || s16 == 6) snare (tt);
                    if (s16 % 2 == 1) hat (tt);
                }
            Settings s; s.mode = Mode::Drums;
            score ("drums kick/snare/hat", refs, run (y, sr, s, lat), sr, 0.02);
        }
        std::printf ("latency = %d samples (%.1f ms)\n", lat, 1000.0 * lat / sr);
    }
}
