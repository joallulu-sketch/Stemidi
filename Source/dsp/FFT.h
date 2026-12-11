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
        stageTw.clear();
        for (int len = 8; len <= n; len <<= 1)
            for (int k = 0; k < len / 2; ++k)
            {
                const auto w = twiddles[(size_t) (k * (n / len))];
                stageTw.push_back (w.real());
                stageTw.push_back (w.imag());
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
    // Plain float arithmetic (std::complex multiplication without -ffast-math goes through a slow
    // NaN-checking library call), first two stages fused, twiddles stored per stage for linear access.
    void perform (std::complex<float>* d, bool inverse) const noexcept
    {
        const int n = size;
        for (int i = 0; i < n; ++i)
        {
            const int j = bitrev[(size_t) i];
            if (j > i) std::swap (d[i], d[j]);
        }
        float* f = reinterpret_cast<float*> (d);
        // len = 2 and len = 4 together (twiddles 1 and -i / +i)
        if (n >= 4)
        {
            const float sgn = inverse ? -1.0f : 1.0f;
            for (int i = 0; i < n; i += 4)
            {
                float* p = f + 2 * i;
                const float ar = p[0] + p[2], ai = p[1] + p[3], br = p[0] - p[2], bi = p[1] - p[3];
                const float cr = p[4] + p[6], ci = p[5] + p[7], dr = p[4] - p[6], di = p[5] - p[7];
                // d * (-i) for forward, d * (+i) for inverse
                const float er = sgn * di, ei = -sgn * dr;
                p[0] = ar + cr; p[1] = ai + ci;
                p[4] = ar - cr; p[5] = ai - ci;
                p[2] = br + er; p[3] = bi + ei;
                p[6] = br - er; p[7] = bi - ei;
            }
        }
        else if (n == 2)
        {
            const float ar = f[0], ai = f[1];
            f[0] = ar + f[2]; f[1] = ai + f[3]; f[2] = ar - f[2]; f[3] = ai - f[3];
            return;
        }
        size_t off = 0;
        for (int len = 8; len <= n; len <<= 1)
        {
            const int half = len / 2;
            const float* tw = stageTw.data() + off;
            off += (size_t) half * 2;
            for (int i = 0; i < n; i += len)
            {
                float* a = f + 2 * i;
                float* b = a + 2 * half;
                for (int k = 0; k < half; ++k)
                {
                    const float wr = tw[2 * k], wi = inverse ? -tw[2 * k + 1] : tw[2 * k + 1];
                    const float vr = b[2 * k] * wr - b[2 * k + 1] * wi;
                    const float vi = b[2 * k] * wi + b[2 * k + 1] * wr;
                    const float ur = a[2 * k], ui = a[2 * k + 1];
                    a[2 * k] = ur + vr; a[2 * k + 1] = ui + vi;
                    b[2 * k] = ur - vr; b[2 * k + 1] = ui - vi;
                }
            }
        }
    }

private:
    int size = 0;
    std::vector<std::complex<float>> twiddles;
    std::vector<int> bitrev;
    std::vector<float> stageTw;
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
