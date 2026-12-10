// Minimal radix-2 FFT (no external dependencies) used by the detectors.
#pragma once
#ifndef _USE_MATH_DEFINES
 #define _USE_MATH_DEFINES
#endif
#include <cmath>
#include <complex>
#include <vector>

#ifndef M_PI
 #define M_PI 3.14159265358979323846
#endif

namespace a2m
{
class FFT
{
public:
    explicit FFT (int sizePow2 = 2048) { setSize (sizePow2); }

    void setSize (int n)
    {
        size = n;
        twiddles.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i)
        {
            const double a = -2.0 * M_PI * i / n;
            twiddles[(size_t) i] = { (float) std::cos (a), (float) std::sin (a) };
        }
        bitrev.resize ((size_t) n);
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            bitrev[(size_t) i] = r;
        }
    }

    int getSize() const noexcept { return size; }

    // In-place complex FFT. inverse=true computes the unscaled inverse.
    void perform (std::complex<float>* d, bool inverse) const noexcept
    {
        const int n = size;
        for (int i = 0; i < n; ++i)
        {
            const int j = bitrev[(size_t) i];
            if (j > i) std::swap (d[i], d[j]);
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    auto w = twiddles[(size_t) (k * step)];
                    if (inverse) w = std::conj (w);
                    const auto u = d[i + k];
                    const auto v = d[i + k + half] * w;
                    d[i + k] = u + v;
                    d[i + k + half] = u - v;
                }
        }
    }

private:
    int size = 0;
    std::vector<std::complex<float>> twiddles;
    std::vector<int> bitrev;
};

inline int nextPow2 (int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

inline float freqToMidi (float f) { return 69.0f + 12.0f * std::log2 (f / 440.0f); }
inline float midiToFreq (float m) { return 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f); }
} // namespace a2m
