// Master Session - real FFT (radix-2, precomputed twiddles; allocation only in init()).
//
// Real transform of size N is done as a complex FFT of size N/2 plus a split step.
// Spectrum layout: X[k] for k = 0..N/2 as interleaved (re, im) pairs, N/2 + 1 bins.
// forward():  X = sum x[n] e^{-j 2 pi k n / N}          (unscaled)
// inverse():  x = (1/N) sum X[k] e^{+j 2 pi k n / N}    (scaled so inverse(forward(x)) == x)
#pragma once

#include <cmath>
#include <vector>
#include <cstddef>

namespace ms {

template <typename T>
class RealFFT
{
public:
    void init(int n)
    {
        N = n; M = n / 2;
        rev.assign((size_t)M, 0);
        int bits = 0; while ((1 << bits) < M) ++bits;
        for (int i = 0; i < M; ++i)
        {
            int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t)i] = r;
        }
        tw.resize((size_t)M);           // twiddles for the size-M complex FFT: e^{-j 2 pi k / M}, k < M/2
        for (int k = 0; k < M / 2; ++k)
        {
            const double a = -2.0 * 3.14159265358979323846 * k / M;
            tw[(size_t)(2 * k)] = (T)std::cos(a); tw[(size_t)(2 * k + 1)] = (T)std::sin(a);
        }
        sp.resize((size_t)(N + 2));      // split twiddles e^{-j 2 pi k / N}, k <= N/2
        for (int k = 0; k <= M; ++k)
        {
            const double a = -2.0 * 3.14159265358979323846 * k / N;
            sp[(size_t)(2 * k)] = (T)std::cos(a); sp[(size_t)(2 * k + 1)] = (T)std::sin(a);
        }
        work.assign((size_t)N, (T)0);
    }
    int size() const { return N; }

    // in: N real samples. out: N + 2 values (N/2 + 1 complex bins). in and out may not alias.
    void forward(const T* in, T* out)
    {
        T* z = work.data();
        for (int i = 0; i < M; ++i) { const int r = rev[(size_t)i]; z[2 * r] = in[2 * i]; z[2 * r + 1] = in[2 * i + 1]; }
        cfft(z, false);
        // split: X[k] = 0.5 (Z[k] + conj Z[M-k]) - 0.5 j W^k (Z[k] - conj Z[M-k])
        out[0] = z[0] + z[1]; out[1] = 0;
        out[2 * M] = z[0] - z[1]; out[2 * M + 1] = 0;
        for (int k = 1; k < M; ++k)
        {
            const T zr = z[2 * k], zi = z[2 * k + 1];
            const T cr = z[2 * (M - k)], ci = -z[2 * (M - k) + 1];
            const T er = (T)0.5 * (zr + cr), ei = (T)0.5 * (zi + ci);
            const T orr = (T)0.5 * (zr - cr), oi = (T)0.5 * (zi - ci);
            const T wr = sp[(size_t)(2 * k)], wi = sp[(size_t)(2 * k + 1)];
            // -j * W * o
            const T tr = wr * orr - wi * oi, ti = wr * oi + wi * orr;
            out[2 * k] = er + ti; out[2 * k + 1] = ei - tr;
        }
    }

    // in: N + 2 values (N/2 + 1 bins). out: N real samples, scaled by 1/N.
    void inverse(const T* in, T* out)
    {
        T* z = work.data();
        // Z[k] = E[k] + j O[k], E = 0.5 (X[k] + conj X[M-k]), O = 0.5 W^-k (X[k] - conj X[M-k])
        for (int k = 0; k < M; ++k)
        {
            const T xr = in[2 * k], xi = in[2 * k + 1];
            const T cr = in[2 * (M - k)], ci = -in[2 * (M - k) + 1];
            const T er = (T)0.5 * (xr + cr), ei = (T)0.5 * (xi + ci);
            const T dr = (T)0.5 * (xr - cr), di = (T)0.5 * (xi - ci);
            const T wr = sp[(size_t)(2 * k)], wi = -sp[(size_t)(2 * k + 1)];   // W^-k
            const T orr = wr * dr - wi * di, oi = wr * di + wi * dr;
            // Z = E + j O
            const T zr = er - oi, zi = ei + orr;
            const int r = rev[(size_t)k];
            z[2 * r] = zr; z[2 * r + 1] = zi;
        }
        cfft(z, true);
        const T s = (T)1 / (T)M;   // size-M complex inverse; equals the 1/N of the N-point real inverse
        for (int i = 0; i < M; ++i) { out[2 * i] = z[2 * i] * s; out[2 * i + 1] = z[2 * i + 1] * s; }
    }

private:
    // in-place iterative complex FFT on bit-reversed input
    void cfft(T* z, bool inv)
    {
        for (int len = 2; len <= M; len <<= 1)
        {
            const int half = len >> 1, step = M / len;
            for (int i = 0; i < M; i += len)
            {
                for (int j = 0; j < half; ++j)
                {
                    const T wr = tw[(size_t)(2 * j * step)];
                    const T wi = inv ? -tw[(size_t)(2 * j * step + 1)] : tw[(size_t)(2 * j * step + 1)];
                    T* a = z + 2 * (i + j); T* b = z + 2 * (i + j + half);
                    const T tr = b[0] * wr - b[1] * wi, ti = b[0] * wi + b[1] * wr;
                    b[0] = a[0] - tr; b[1] = a[1] - ti;
                    a[0] += tr; a[1] += ti;
                }
            }
        }
    }

    int N = 0, M = 0;
    std::vector<int> rev;
    std::vector<T> tw, sp, work;
};

} // namespace ms
