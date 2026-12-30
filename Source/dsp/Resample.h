#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>

namespace a2m
{
// Offline sample-rate conversion with a Kaiser-windowed sinc. Zero delay: output sample i sits at exactly
// i * from / to in the input, so stems stay lined up with the original after a round trip.
inline std::vector<float> resampleOffline (const float* in, size_t inLen, double fromRate, double toRate, size_t outLen)
{
    std::vector<float> out (outLen, 0.0f);
    const auto from = (int64_t) std::llround (fromRate), to = (int64_t) std::llround (toRate);
    if (from == to || from <= 0 || to <= 0) { std::copy_n (in, std::min (inLen, outLen), out.begin()); return out; }
    const auto g = std::gcd (from, to);
    const int64_t down = from / g, up = to / g;
    constexpr double pi = 3.14159265358979323846, beta = 9.0;
    const double cutoff = 0.97 * std::min (1.0, (double) to / (double) from);   // relative to the input's Nyquist
    const int half = (int) std::ceil (48.0 / cutoff), taps = 2 * half;
    auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
    // one filter per phase; the ratio is rational, so these positions are exact
    std::vector<float> table ((size_t) (up * taps));
    for (int64_t p = 0; p < up; ++p)
    {
        const double frac = (double) p / (double) up;
        double sum = 0.0;
        std::vector<double> h ((size_t) taps);
        for (int k = 0; k < taps; ++k)
        {
            const double x = (double) (k - half + 1) - frac, w = x / (double) half;
            const double sinc = std::abs (x) < 1.0e-12 ? cutoff : std::sin (pi * cutoff * x) / (pi * x);
            h[(size_t) k] = std::abs (w) >= 1.0 ? 0.0 : sinc * bessel (beta * std::sqrt (1.0 - w * w));
            sum += h[(size_t) k];
        }
        for (int k = 0; k < taps; ++k) table[(size_t) (p * taps + k)] = (float) (h[(size_t) k] / sum);
    }
    const auto n = (int64_t) inLen;
    for (size_t i = 0; i < outLen; ++i)
    {
        const int64_t num = (int64_t) i * down, first = num / up - half + 1;
        const float* h = table.data() + (num % up) * taps;
        const int k0 = (int) std::clamp<int64_t> (-first, 0, taps), k1 = (int) std::clamp<int64_t> (n - first, 0, taps);
        float a = 0, b = 0, c = 0, d = 0;
        int k = k0;
        for (; k + 4 <= k1; k += 4)
        {
            a += h[k] * in[first + k];         b += h[k + 1] * in[first + k + 1];
            c += h[k + 2] * in[first + k + 2]; d += h[k + 3] * in[first + k + 3];
        }
        for (; k < k1; ++k) a += h[k] * in[first + k];
        out[i] = a + b + c + d;
    }
    return out;
}
} // namespace a2m
