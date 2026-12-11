// Audio -> MIDI note analyzer.
// Pure C++ (no JUCE) so it can be unit-tested offline and run on the audio thread.
//
// Modes
//   Mono  : YIN pitch tracker (melody, bass, vocals, leads)
//   Poly  : harmonic-salience multi-pitch estimator with iterative cancellation (chords, keys, guitar)
//   Drums : spectral-flux onset detector with kick / snare / hi-hat classification
//
// All events carry a sample index in the *input* stream. The host applies a fixed latency
// (getLatency()) so that note-ons can be scheduled sample-accurately at
// eventSample + latency, which lines up with the delayed dry signal.
#pragma once
#include "FFT.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace a2m
{
struct NoteEvent
{
    bool on = true;
    int note = 60;
    int velocity = 100;
    int64_t sample = 0;
};

enum class Mode { Mono = 0, Poly = 1, Drums = 2 };

struct Settings
{
    Mode mode = Mode::Mono;
    float thresholdDb = -45.0f;   // gate: below this the input is treated as silence
    float sensitivity = 0.5f;     // 0..1, higher = detects more (softer/less clear) notes
    int lowNote = 28;             // E1
    int highNote = 96;            // C7
    float velocitySens = 0.7f;    // 0 = fixed velocity 100, 1 = full dynamic range
    int maxPolyphony = 4;
    float minLengthMs = 60.0f;
    int kickNote = 36, snareNote = 38, hatNote = 42;

    bool sameAnalysisAs (const Settings& o) const noexcept
    {
        return mode == o.mode;
    }
};

class Analyzer
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        hop = sr <= 50000.0 ? 256 : (sr <= 100000.0 ? 512 : 1024); // ~5.3-5.8 ms
        monoW = hop * 16;
        polyW = hop * 16;
        drumW = hop * 4;
        latency = polyW + 4 * hop;

        ring.assign ((size_t) polyW, 0.0f);
        frame.assign ((size_t) polyW, 0.0f);

        // YIN via FFT correlation
        yinFft.setSize (2 * monoW);
        yinFftSmall.setSize (monoW);
        yinA.assign ((size_t) (2 * monoW), {});
        yinB.assign ((size_t) (2 * monoW), {});
        yinD.assign ((size_t) monoW / 2 + 2, 0.0f);
        prefix.assign ((size_t) monoW + 1, 0.0);

        // poly spectrum (2x zero padding)
        polyFft.setSize (polyW); // real input of 2*polyW samples via a half-size complex FFT
        polyTw.resize ((size_t) polyW);
        for (int k = 0; k < polyW; ++k)
            polyTw[(size_t) k] = { (float) std::cos (-M_PI * k / polyW), (float) std::sin (-M_PI * k / polyW) };
        polyBuf.assign ((size_t) (2 * polyW), {});
        spec.assign ((size_t) polyW, 0.0f);
        hannPoly = makeHann (polyW);

        drumFft.setSize (drumW);
        drumBuf.assign ((size_t) drumW, {});
        hannDrum = makeHann (drumW);
        drumPrevLog.assign ((size_t) drumW / 2, 0.0f);

        subBlock = std::max (32, hop / 4);
        envLen = (size_t) ((latency * 2) / subBlock + 8);
        env.assign (envLen, -120.0f);
        smoothBlocks = std::max (1, (int) std::ceil (0.012 * sr / subBlock));
        powRing.assign ((size_t) smoothBlocks, 0.0);

        resetState();
    }

    int getLatency() const noexcept { return latency; }
    int getHop() const noexcept { return hop; }
    int64_t getPosition() const noexcept { return pos; }

    // Call every block (cheap). Changing mode ends any sounding notes.
    void setSettings (const Settings& s, std::vector<NoteEvent>& out)
    {
        if (! s.sameAnalysisAs (settings))
        {
            allNotesOff (out);
            resetTrackers();
        }
        settings = s;
        if (settings.highNote < settings.lowNote) std::swap (settings.highNote, settings.lowNote);
    }

    void allNotesOff (std::vector<NoteEvent>& out)
    {
        for (int n = 0; n < 128; ++n)
            if (active[(size_t) n]) emitOff (n, pos, out);
        monoNote = -1;
    }

    void push (const float* x, int n, std::vector<NoteEvent>& out)
    {
        for (int i = 0; i < n; ++i)
        {
            const float s = x[i];
            ring[(size_t) ringPos] = s;
            ringPos = (ringPos + 1) % polyW;
            subAcc += (double) s * s;
            ++pos;
            if (++subCount == subBlock)
            {
                const double p = subAcc / subBlock;
                powSum += p - powRing[(size_t) (powIdx % (size_t) smoothBlocks)];
                powRing[(size_t) (powIdx % (size_t) smoothBlocks)] = p;
                ++powIdx;
                const float db = toDb ((float) std::sqrt (std::max (powSum, 0.0) / smoothBlocks));
                env[envWrite % envLen] = db;
                ++envWrite;
                subAcc = 0.0;
                subCount = 0;
            }
            if (++hopCount == hop)
            {
                hopCount = 0;
                processFrame (out);
            }
        }
    }

    // Offline helper: call at end of a file to close any open notes.
    void finish (std::vector<NoteEvent>& out) { allNotesOff (out); }

private:
    //==============================================================================
    static std::vector<float> makeHann (int n)
    {
        std::vector<float> w ((size_t) n);
        for (int i = 0; i < n; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * M_PI * i / (n - 1));
        return w;
    }
    static float toDb (float lin) { return 20.0f * std::log10 (std::max (lin, 1.0e-7f)); }

    void resetState()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        std::fill (env.begin(), env.end(), -120.0f);
        ringPos = 0; pos = 0; hopCount = 0; subCount = 0; subAcc = 0.0; envWrite = 0;
        std::fill (powRing.begin(), powRing.end(), 0.0); powSum = 0.0; powIdx = 0;
        resetTrackers();
    }

    void resetTrackers()
    {
        active.fill (false);
        onSample.fill (0);
        polyCount.fill (0);
        polyAbsent.fill (0);
        polyFirst.fill (0);
        monoNote = -1; runNote = -1; runLen = 0; runStart = 0; invalidRun = 0; firstInvalid = 0;
        levelHist.fill (-120.0f);
        std::fill (drumPrevLog.begin(), drumPrevLog.end(), 0.0f);
        onsetHist.fill (0.0f);
        onsetCount = 0;
        prevO1 = prevO2 = 0.0f; prevBands = { 0, 0, 0 }; prevPrevBands = { 0, 0, 0 };
        lastDrumOnset = -1000000;
        lastOnsetAny = -1000000;
    }

    bool anyActive() const noexcept
    {
        for (bool a : active) if (a) return true;
        return false;
    }
    int64_t idleFrames = 0;

    void copyLast (int W)
    {
        int start = (ringPos - W + polyW) % polyW;
        for (int i = 0; i < W; ++i) frame[(size_t) i] = ring[(size_t) ((start + i) % polyW)];
    }

    float recentLevelDb (int samples) const
    {
        const int blocks = std::max (1, samples / subBlock);
        float acc = 0.0f;
        for (int b = 1; b <= blocks; ++b)
        {
            const int64_t idx = (int64_t) envWrite - b;
            if (idx < 0) break;
            acc += std::pow (10.0f, env[(size_t) (idx % (int64_t) envLen)] / 10.0f);
        }
        return 10.0f * std::log10 (std::max (acc / blocks, 1.0e-14f));
    }

    // Envelope value for the sub-block that ends at stream sample 'endSample'.
    float envAt (int64_t sb) const // sb = absolute sub-block index
    {
        if (sb < 0 || sb >= (int64_t) envWrite || (int64_t) envWrite - sb > (int64_t) envLen) return -120.0f;
        return env[(size_t) (sb % (int64_t) envLen)];
    }

    // Walk backwards from 'from' looking for the point where the level rose above the gate.
    int64_t onsetFromGate (int64_t from, int64_t earliest, float refDb) const
    {
        const float gate = std::max (settings.thresholdDb, refDb - 18.0f);
        int64_t sb = from / subBlock - 1;
        const int64_t sbMin = std::max<int64_t> (0, earliest / subBlock);
        for (; sb >= sbMin; --sb)
            if (envAt (sb) < gate)
                return (sb + 1) * subBlock;
        return -1;
    }

    // Steepest level rise between 'earliest' and 'from'.
    int64_t onsetFromRise (int64_t from, int64_t earliest) const
    {
        int64_t best = -1; float bestRise = 3.0f;
        int64_t sb = from / subBlock - 1;
        const int64_t sbMin = std::max<int64_t> (1, earliest / subBlock);
        for (; sb >= sbMin; --sb)
        {
            const float rise = envAt (sb) - envAt (sb - 1);
            if (rise > bestRise) { bestRise = rise; best = sb * subBlock; }
        }
        return best;
    }

    int velocityFor (float db) const
    {
        const float t = std::clamp ((db - settings.thresholdDb) / std::max (6.0f, -6.0f - settings.thresholdDb), 0.0f, 1.0f);
        const float dyn = 30.0f + 97.0f * std::sqrt (t);
        const float v = 100.0f * (1.0f - settings.velocitySens) + dyn * settings.velocitySens;
        return std::clamp ((int) std::lround (v), 1, 127);
    }

    void emitOn (int note, int vel, int64_t s, std::vector<NoteEvent>& out)
    {
        if (note < 0 || note > 127) return;
        if (active[(size_t) note]) emitOff (note, s, out);
        active[(size_t) note] = true;
        onSample[(size_t) note] = s;
        out.push_back ({ true, note, vel, s });
        lastOnsetAny = s;
    }

    void emitOff (int note, int64_t s, std::vector<NoteEvent>& out)
    {
        if (note < 0 || note > 127 || ! active[(size_t) note]) return;
        const int64_t minLen = (int64_t) (settings.minLengthMs * 0.001 * sr);
        s = std::max (s, onSample[(size_t) note] + std::max<int64_t> (minLen, 1));
        active[(size_t) note] = false;
        out.push_back ({ false, note, 0, s });
    }

    void processFrame (std::vector<NoteEvent>& out)
    {
        // Idle fast path: nothing is sounding and the whole analysis window is below the gate, so the
        // FFT / pitch work cannot find anything. This keeps the plug-in near 0% CPU on silent passages.
        if (monoNote < 0 && ! anyActive())
        {
            const int blocks = std::min ((int) envLen, polyW / subBlock + 2);
            float peak = -120.0f;
            for (int b = 1; b <= blocks; ++b)
            {
                const int64_t idx = (int64_t) envWrite - b;
                if (idx < 0) break;
                peak = std::max (peak, env[(size_t) (idx % (int64_t) envLen)]);
            }
            if (peak < settings.thresholdDb - 6.0f) { ++idleFrames; return; }
        }
        switch (settings.mode)
        {
            case Mode::Mono:  processMono (out); break;
            case Mode::Poly:  processPoly (out); break;
            case Mode::Drums: processDrums (out); break;
        }
    }

    //==============================================================================
    // MONO (YIN)
    float yin (const float* x, int W, float minF, float maxF, float thr, float& confidence)
    {
        const int N = W / 2;
        // smallest transform that still gives a linear (non-wrapping) correlation for lags < N
        const auto& fft = (W + N <= yinFftSmall.getSize()) ? yinFftSmall : yinFft;
        const int M = fft.getSize();
        // Both real signals in one complex FFT: z = a + i*b, then A = (Z[k] + conj Z[-k]) / 2,
        // B = (Z[k] - conj Z[-k]) / 2i. conj(A)*B is Hermitian, so the inverse is real.
        for (int i = 0; i < M; ++i) yinA[(size_t) i] = { i < N ? x[i] : 0.0f, i < W ? x[i] : 0.0f };
        fft.perform (yinA.data(), false);
        for (int k = 0; k <= M / 2; ++k)
        {
            const int km = (M - k) & (M - 1);
            const auto zk = yinA[(size_t) k], zm = yinA[(size_t) km];
            auto prod = [] (std::complex<float> z, std::complex<float> zc)
            {
                // A = (z + conj zc)/2, B = (z - conj zc)/(2i); returns conj(A)*B
                const float ar = 0.5f * (z.real() + zc.real()), ai = 0.5f * (z.imag() - zc.imag());
                const float br = 0.5f * (z.imag() + zc.imag()), bi = -0.5f * (z.real() - zc.real());
                return std::complex<float> (ar * br + ai * bi, ar * bi - ai * br);
            };
            const auto pk = prod (zk, zm);
            const auto pm = prod (zm, zk);
            yinB[(size_t) k] = pk;
            yinB[(size_t) km] = pm;
        }
        fft.perform (yinB.data(), true);
        std::swap (yinA, yinB);

        prefix[0] = 0.0;
        for (int i = 0; i < W; ++i) prefix[(size_t) i + 1] = prefix[(size_t) i] + (double) x[i] * x[i];
        const double e1 = prefix[(size_t) N];

        const int tauMax = std::min (N - 1, (int) (sr / std::max (minF, 1.0f)) + 1);
        const int tauMin = std::max (2, (int) (sr / maxF));
        yinD[0] = 1.0f;
        double running = 0.0;
        for (int tau = 1; tau <= tauMax + 1 && tau < N; ++tau)
        {
            const double c = yinA[(size_t) tau].real() / M;
            const double e2 = prefix[(size_t) (tau + N)] - prefix[(size_t) tau];
            const double d = std::max (0.0, e1 + e2 - 2.0 * c);
            running += d;
            yinD[(size_t) tau] = running > 0.0 ? (float) (d * tau / running) : 1.0f;
        }

        int best = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (yinD[(size_t) tau] < thr)
            {
                while (tau + 1 <= tauMax && yinD[(size_t) tau + 1] < yinD[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0) { confidence = 0.0f; return -1.0f; }

        float t = (float) best;
        if (best > 1 && best + 1 < N)
        {
            const float a = yinD[(size_t) best - 1], b = yinD[(size_t) best], c = yinD[(size_t) best + 1];
            const float den = a - 2.0f * b + c;
            if (std::abs (den) > 1.0e-9f) t += 0.5f * (a - c) / den;
        }
        confidence = 1.0f - yinD[(size_t) best];
        return (float) (sr / t);
    }

    void processMono (std::vector<NoteEvent>& out)
    {
        const int W = monoW;
        copyLast (W);
        const float lvl = recentLevelDb (2 * hop);
        const int64_t frameEnd = pos;

        // level history for re-attack detection
        for (size_t i = levelHist.size() - 1; i > 0; --i) levelHist[i] = levelHist[i - 1];
        levelHist[0] = lvl;

        int cand = -1;
        if (lvl > settings.thresholdDb)
        {
            const float thr = 0.10f + 0.25f * settings.sensitivity;
            const float fLo = midiToFreq ((float) settings.lowNote - 0.5f);
            const float fHi = midiToFreq ((float) settings.highNote + 0.5f);

            // Only analyse audio that belongs to the current sound (skip leading silence).
            const int64_t frameStart = frameEnd - W;
            const int64_t seg = onsetFromGate (frameEnd, frameStart, lvl);
            const int avail = (int) (frameEnd - std::max (frameStart, seg < 0 ? frameStart : seg));
            const int minLong = std::min (W, (int) (2.2 * sr / fLo));
            const int shortW = std::min (monoW / 2, avail);
            const int longW = std::min (W, avail);

            float confS = 0.0f, confL = 0.0f, fS = -1.0f, fL = -1.0f;
            if (shortW >= 256)
                fS = yin (frame.data() + (W - shortW), shortW, fLo, fHi, thr, confS);
            const bool longOK = longW >= minLong;
            if (longOK)
                fL = yin (frame.data() + (W - longW), longW, fLo, fHi, thr, confL);

            float f = -1.0f;
            if (fS > 0.0f && fL > 0.0f)
            {
                const float diff = freqToMidi (fS) - freqToMidi (fL);
                const bool harmonicOfLong = std::abs (diff - 12.0f) < 0.6f || std::abs (diff - 19.02f) < 0.6f || std::abs (diff - 24.0f) < 0.6f;
                f = harmonicOfLong ? fL : fS;
            }
            else if (fS > 0.0f)
            {
                // Without the long window a low fundamental could be mistaken for its 2nd harmonic.
                if (longOK || fS < 2.0f * fLo * 1.03f || monoNote >= 0) f = fS;
            }
            else if (fL > 0.0f) f = fL;

            if (f > 0.0f)
            {
                const float m = freqToMidi (f);
                cand = (monoNote >= 0 && std::abs (m - (float) monoNote) < 0.7f) ? monoNote : (int) std::lround (m);
                if (cand < settings.lowNote || cand > settings.highNote) cand = -1;
            }
        }

        if (cand == runNote) ++runLen;
        else { runNote = cand; runLen = 1; runStart = frameEnd; }

        constexpr int confirm = 2, offFrames = 3;
        const int64_t searchBack = frameEnd - (int64_t) W - confirm * hop;

        if (cand < 0)
        {
            if (invalidRun == 0) firstInvalid = frameEnd;
            ++invalidRun;
        }
        else invalidRun = 0;

        if (monoNote < 0)
        {
            if (cand >= 0 && runLen >= confirm)
            {
                int64_t on = onsetFromGate (frameEnd, searchBack, lvl);
                if (on < 0 || on < lastOnsetAny) on = std::max<int64_t> (runStart - (int64_t) (W * 3) / 4, lastOnsetAny + 1);
                monoNote = cand;
                emitOn (cand, velocityFor (std::max (lvl, levelHist[1])), on, out);
            }
            return;
        }

        // a note is sounding
        if (cand < 0)
        {
            if (invalidRun >= offFrames)
            {
                emitOff (monoNote, firstInvalid - hop, out);
                monoNote = -1;
            }
            return;
        }

        if (cand != monoNote && runLen >= confirm)
        {
            // legato pitch change
            const int64_t t = std::max<int64_t> (runStart - (int64_t) monoW / 4 - hop, onSample[(size_t) monoNote] + 1);
            emitOff (monoNote, t, out);
            monoNote = cand;
            emitOn (cand, velocityFor (lvl), t, out);
            return;
        }

        // re-attack of the same pitch (energy jump)
        if (cand == monoNote)
        {
            const float floorDb = std::min ({ levelHist[1], levelHist[2], levelHist[3] });
            const float jump = 12.0f - 6.0f * settings.sensitivity;
            const int64_t minLen = (int64_t) (std::max (settings.minLengthMs, 40.0f) * 0.001 * sr);
            if (lvl - floorDb > jump && frameEnd - onSample[(size_t) monoNote] > minLen + 2 * hop)
            {
                int64_t t = onsetFromRise (frameEnd, frameEnd - 4 * hop);
                if (t < 0) t = frameEnd - 2 * hop;
                if (t > onSample[(size_t) monoNote] + minLen)
                {
                    const int n = monoNote;
                    emitOff (n, t, out);
                    emitOn (n, velocityFor (lvl), t, out);
                }
            }
        }
    }

    //==============================================================================
    // POLY
    float peakAround (float f, float binHz) const
    {
        const int maxBin = (int) spec.size() - 1;
        const int lo = std::max (1, (int) std::floor (f * 0.975f / binHz));
        const int hi = std::min (maxBin, (int) std::ceil (f * 1.025f / binHz));
        float m = 0.0f;
        for (int k = lo; k <= hi; ++k) m = std::max (m, spec[(size_t) k]);
        return m;
    }

    void cancelAround (float f, float binHz, float factor)
    {
        const int maxBin = (int) spec.size() - 1;
        const int lo = std::max (1, (int) std::floor (f * 0.975f / binHz) - 1);
        const int hi = std::min (maxBin, (int) std::ceil (f * 1.025f / binHz) + 1);
        for (int k = lo; k <= hi; ++k) spec[(size_t) k] *= factor;
    }

    float salience (int note, float binHz) const
    {
        const float f0 = midiToFreq ((float) note);
        const float nyq = (float) sr * 0.5f;
        float s = 0.0f, firstFour = 0.0f;
        float fund = 0.0f;
        for (int h = 1; h <= 20; ++h)
        {
            const float fh = f0 * h;
            if (fh > std::min (nyq * 0.95f, 6000.0f)) break;
            const float p = peakAround (fh, binHz);
            if (h == 1) fund = p;
            if (h <= 4) firstFour = std::max (firstFour, p);
            const float g = (f0 + 27.0f) / (h * f0 + 320.0f);
            s += g * p;
        }
        if (fund < 0.2f * firstFour) s *= 0.3f; // missing fundamental -> probably a sub-octave ghost
        return s;
    }

    void processPoly (std::vector<NoteEvent>& out)
    {
        const int W = polyW;
        copyLast (W);
        const float lvl = recentLevelDb (2 * hop);
        const int64_t frameEnd = pos;
        std::array<bool, 128> present {};
        std::array<int, 128> vel {};

        // While a new sound is still entering the analysis window the spectrum is smeared;
        // hold the previous state instead of guessing.
        const int64_t seg = onsetFromGate (frameEnd, frameEnd - W, lvl);
        const bool settling = seg > frameEnd - (int64_t) (W * 0.6);
        if (settling && lvl > settings.thresholdDb)
        {
            for (int n = 0; n < 128; ++n) { if (polyCount[(size_t) n] > 0) polyFirst[(size_t) n] = frameEnd; polyCount[(size_t) n] = 0; }
            return;
        }

        if (lvl > settings.thresholdDb)
        {
            // 2x zero-padded real FFT of length M, computed as a complex FFT of length M/2
            const int M = 2 * polyFft.getSize(), H = M / 2;
            for (int i = 0; i < H; ++i)
            {
                const int a = 2 * i, b = 2 * i + 1;
                polyBuf[(size_t) i] = { a < W ? frame[(size_t) a] * hannPoly[(size_t) a] : 0.0f,
                                        b < W ? frame[(size_t) b] * hannPoly[(size_t) b] : 0.0f };
            }
            polyFft.perform (polyBuf.data(), false);
            for (int k = 0; k < H; ++k)
            {
                const auto z = polyBuf[(size_t) k], zc = polyBuf[(size_t) ((H - k) & (H - 1))];
                const float er = 0.5f * (z.real() + zc.real()), ei = 0.5f * (z.imag() - zc.imag());
                const float orr = 0.5f * (z.imag() + zc.imag()), oi = -0.5f * (z.real() - zc.real());
                const auto w = polyTw[(size_t) k];
                const float xr = er + (orr * w.real() - oi * w.imag());
                const float xi = ei + (orr * w.imag() + oi * w.real());
                spec[(size_t) k] = std::pow (xr * xr + xi * xi, 0.3f);
            }
            const float binHz = (float) sr / M;

            const int lo = std::max (settings.lowNote, 24), hi = std::min (settings.highNote, 108);
            const float rel = 0.55f - 0.35f * settings.sensitivity;
            float s0 = 0.0f;
            for (int it = 0; it < std::clamp (settings.maxPolyphony, 1, 8); ++it)
            {
                int bestN = -1; float bestS = 0.0f;
                for (int n = lo; n <= hi; ++n)
                {
                    if (present[(size_t) n] || (n > 0 && present[(size_t) n - 1]) || (n < 127 && present[(size_t) n + 1])) continue;
                    float s = salience (n, binHz);
                    if (active[(size_t) n]) s *= 1.25f; // hysteresis for sounding notes
                    if (s > bestS) { bestS = s; bestN = n; }
                }
                if (bestN < 0) break;
                if (it == 0) s0 = bestS;
                else if (bestS < rel * s0) break;
                present[(size_t) bestN] = true;
                vel[(size_t) bestN] = velocityFor (lvl + 20.0f * std::log10 (std::max (bestS / std::max (s0, 1.0e-9f), 0.05f)) * 0.5f);
                const float f0 = midiToFreq ((float) bestN);
                std::array<float, 22> ph {};
                int H = 0;
                for (int h = 1; h <= 20; ++h)
                {
                    if (f0 * h >= (float) sr * 0.48f) break;
                    ph[(size_t) h] = peakAround (f0 * h, binHz);
                    H = h;
                }
                for (int h = 1; h <= H; ++h)
                {
                    const float nb = (ph[(size_t) h - 1 > 0 ? (size_t) h - 1 : (size_t) h] + ph[(size_t) h] + ph[(size_t) h + 1 <= (size_t) H ? (size_t) h + 1 : (size_t) h]) / 3.0f;
                    const float est = std::min (ph[(size_t) h], nb);
                    const float keep = ph[(size_t) h] > 1.0e-9f ? std::clamp (1.0f - est / ph[(size_t) h], 0.0f, 1.0f) : 0.0f;
                    cancelAround (f0 * h, binHz, std::max (keep, 0.05f));
                }
            }
        }

        constexpr int confirm = 3, offFrames = 3;
        // count how many notes are sounding before this frame (for onset refinement)
        int sounding = 0;
        for (int n = 0; n < 128; ++n) sounding += active[(size_t) n] ? 1 : 0;

        for (int n = 0; n < 128; ++n)
        {
            if (present[(size_t) n])
            {
                if (polyCount[(size_t) n] == 0) polyFirst[(size_t) n] = frameEnd;
                ++polyCount[(size_t) n];
                polyAbsent[(size_t) n] = 0;
                if (! active[(size_t) n] && polyCount[(size_t) n] >= confirm)
                {
                    int64_t on = -1;
                    if (sounding == 0) on = onsetFromGate (frameEnd, frameEnd - W - confirm * hop, lvl);
                    if (on < 0) on = onsetFromRise (frameEnd, polyFirst[(size_t) n] - W);
                    if (on < 0) on = polyFirst[(size_t) n] - (int64_t) (W * 3) / 4;
                    emitOn (n, vel[(size_t) n], on, out);
                }
            }
            else
            {
                polyCount[(size_t) n] = 0;
                if (active[(size_t) n] && ++polyAbsent[(size_t) n] >= offFrames)
                {
                    emitOff (n, frameEnd - (int64_t) W / 2 - offFrames * hop, out);
                    polyAbsent[(size_t) n] = 0;
                }
            }
        }
    }

    //==============================================================================
    // DRUMS
    void processDrums (std::vector<NoteEvent>& out)
    {
        const int W = drumW;
        copyLast (W);
        const int64_t frameEnd = pos;
        for (int i = 0; i < W; ++i) drumBuf[(size_t) i] = { frame[(size_t) i] * hannDrum[(size_t) i], 0.0f };
        drumFft.perform (drumBuf.data(), false);
        const float binHz = (float) sr / W;

        float flux = 0.0f;
        std::array<float, 3> bands { 0, 0, 0 }; // power per band
        for (int k = 1; k < W / 2; ++k)
        {
            const float mag = std::abs (drumBuf[(size_t) k]);
            const float lg = std::log1p (100.0f * mag);
            flux += std::max (0.0f, lg - drumPrevLog[(size_t) k]);
            drumPrevLog[(size_t) k] = lg;
            const float f = k * binHz;
            const int b = f < 180.0f ? 0 : (f < 5000.0f ? 1 : 2);
            bands[(size_t) b] += mag * mag;
        }
        flux /= (float) (W / 2);

        // adaptive threshold from recent history
        std::array<float, 16> sorted = onsetHist;
        const int count = std::min (onsetCount, 16);
        float median = 0.0f, mean = 0.0f;
        if (count > 0)
        {
            std::sort (sorted.begin(), sorted.begin() + count);
            median = sorted[(size_t) count / 2];
            for (int i = 0; i < count; ++i) mean += sorted[(size_t) i];
            mean /= count;
        }
        const float k = 2.5f - 1.8f * settings.sensitivity;
        const float thr = median + k * std::max (mean - median, 0.0f) + 0.02f + 0.06f * (1.0f - settings.sensitivity);

        // peak at previous frame?
        const float lvl = recentLevelDb (W);
        const int64_t minGap = (int64_t) (0.045 * sr);
        if (prevO1 > prevO2 && prevO1 >= flux && prevO1 > prevThr && lvl > settings.thresholdDb
            && frameEnd - hop - lastDrumOnset > minGap)
        {
            // classify using band power increase at the onset frame
            std::array<float, 3> d {};
            for (int b = 0; b < 3; ++b) d[(size_t) b] = std::max (0.0f, prevBands[(size_t) b] - prevPrevBands[(size_t) b]);
            const float tot = d[0] + d[1] + d[2] + 1.0e-12f;
            const float low = d[0] / tot, mid = d[1] / tot, high = d[2] / tot;
            std::array<int, 3> notes { -1, -1, -1 };
            int nn = 0;
            auto riseDb = [&] (int b) { return 10.0f * std::log10 ((prevBands[(size_t) b] + 1.0e-12f) / (prevPrevBands[(size_t) b] + 1.0e-12f)); };
            if (low > 0.40f && riseDb (0) > 4.0f) notes[(size_t) nn++] = settings.kickNote;
            if (mid > 0.35f && riseDb (1) > 4.0f) notes[(size_t) nn++] = settings.snareNote;
            if (high > 0.05f && mid < 0.45f && riseDb (2) > 6.0f) notes[(size_t) nn++] = settings.hatNote;
            if (nn == 0) notes[(size_t) nn++] = settings.snareNote;
#ifdef A2M_DEBUG_DRUMS
            std::printf ("  onset @%.3f low=%.2f mid=%.2f high=%.2f\n", (frameEnd - hop) / sr, low, mid, high);
#endif

            int64_t on = onsetFromRise (frameEnd - hop, frameEnd - hop - W - hop);
            if (on < 0) on = frameEnd - hop - W / 2;
            on = std::max (on, lastDrumOnset + 1);
            lastDrumOnset = on;
            const float peakDb = 10.0f * std::log10 (std::max (prevBands[0] + prevBands[1] + prevBands[2], 1.0e-12f) / (W * W * 0.25f)) + 6.0f;
            for (int i = 0; i < nn; ++i)
            {
                emitOn (notes[(size_t) i], velocityFor (std::max (peakDb, lvl)), on, out);
                emitOff (notes[(size_t) i], on + (int64_t) (0.06 * sr), out);
            }
        }

        // shift history
        for (int i = 15; i > 0; --i) onsetHist[(size_t) i] = onsetHist[(size_t) i - 1];
        onsetHist[0] = flux;
        ++onsetCount;
        prevO2 = prevO1; prevO1 = flux; prevThr = thr;
        prevPrevBands = prevBands; prevBands = bands;
    }

    //==============================================================================
    Settings settings;
    double sr = 44100.0;
    int hop = 256, monoW = 2048, polyW = 4096, drumW = 1024, latency = 5120;

    std::vector<float> ring, frame;
    int ringPos = 0, hopCount = 0;
    int64_t pos = 0;

    int subBlock = 64, subCount = 0;
    double subAcc = 0.0;
    std::vector<float> env;
    size_t envLen = 0, envWrite = 0;
    std::vector<double> powRing;
    double powSum = 0.0;
    size_t powIdx = 0;
    int smoothBlocks = 1;

    std::array<bool, 128> active {};
    std::array<int64_t, 128> onSample {};
    int64_t lastOnsetAny = -1000000;

    // mono
    FFT yinFft;
    std::vector<std::complex<float>> yinA, yinB;
    std::vector<float> yinD;
    std::vector<double> prefix;
    int monoNote = -1, runNote = -1, runLen = 0, invalidRun = 0;
    int64_t runStart = 0, firstInvalid = 0;
    std::array<float, 4> levelHist {};

    // poly
    FFT polyFft, yinFftSmall;
    std::vector<std::complex<float>> polyTw;
    std::vector<std::complex<float>> polyBuf;
    std::vector<float> spec, hannPoly;
    std::array<int, 128> polyCount {}, polyAbsent {};
    std::array<int64_t, 128> polyFirst {};

    // drums
    FFT drumFft;
    std::vector<std::complex<float>> drumBuf;
    std::vector<float> hannDrum, drumPrevLog;
    std::array<float, 16> onsetHist {};
    int onsetCount = 0;
    float prevO1 = 0, prevO2 = 0, prevThr = 1.0e9f;
    std::array<float, 3> prevBands {}, prevPrevBands {};
    int64_t lastDrumOnset = -1000000;
};
} // namespace a2m
