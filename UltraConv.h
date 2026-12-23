// Darkbass 1.4 : section baffles (2 baffles x boomer + tweeter) en convolution partitionnee, latence fixe de 64 echantillons.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <complex>
#include <vector>
#include <atomic>
#include <memory>
#include "UltraEngine.h"

namespace nh_ultra
{
struct IrSet   // spectres des partitions d'une reponse (calcules hors du thread audio)
{
    static constexpr int B = 64, N = 128, NB = N / 2 + 1;
    int P = 0; std::vector<std::complex<float>> S;   // P * NB
    void build (const std::vector<float>& h, juce::dsp::FFT& fft)
    {
        P = std::max (1, (int) ((h.size() + B - 1) / B)); S.assign ((size_t) P * NB, {});
        std::vector<float> buf ((size_t) N * 2);
        for (int p = 0; p < P; ++p)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < B && (size_t) (p * B + i) < h.size(); ++i) buf[(size_t) i] = h[(size_t) (p * B + i)];
            fft.performRealOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k < NB; ++k) S[(size_t) p * NB + (size_t) k] = { buf[(size_t) (2 * k)], buf[(size_t) (2 * k + 1)] };
        }
    }
};

// Reponse a 48 kHz -> cadence de l'hote (sinus cardinal fenetre), gain conserve
inline std::vector<float> resampleIR (const float* h, int n, double srcRate, double dstRate)
{
    if (std::abs (srcRate - dstRate) < 0.5) return std::vector<float> (h, h + n);
    const double ratio = dstRate / srcRate, cut = std::min (1.0, ratio); const int out = (int) std::ceil (n * ratio); const int half = 24;
    std::vector<float> y ((size_t) out, 0.0f);
    for (int i = 0; i < out; ++i)
    {
        const double t = i / ratio; const int c = (int) std::floor (t); double s = 0;
        for (int k = c - half + 1; k <= c + half; ++k)
        {
            if (k < 0 || k >= n) continue; const double d = t - k, x = d * cut;
            const double sinc = std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x), w = 0.5 + 0.5 * std::cos (kPi * d / half);
            s += h[k] * cut * sinc * w;
        }
        y[(size_t) i] = (float) s;
    }
    return y;
}

class Conv
{
public:
    static constexpr int B = IrSet::B, N = IrSet::N, NB = IrSet::NB;
    void prepare (double fs)
    {
        const float* src[4] = { data::w1, data::t1, data::w2, data::t2 };
        for (int q = 0; q < 4; ++q) ir[q].build (resampleIR (src[q], data::irLen, 48000.0, fs), fft);
        P = ir[0].P; for (auto& s : ir) P = std::max (P, s.P);
        X.assign ((size_t) P * NB, {}); C.assign ((size_t) P * NB, {}); Cold = C; acc.assign ((size_t) NB, {});
        work.assign ((size_t) N * 2, 0.0f); work2 = work; reset(); haveC = false;
    }
    void reset() { std::fill (X.begin(), X.end(), std::complex<float> {}); std::fill (std::begin (hist), std::end (hist), 0.0f); std::fill (std::begin (inBlk), std::end (inBlk), 0.0f); std::fill (std::begin (outBlk), std::end (outBlk), 0.0f); std::fill (std::begin (dly), std::end (dly), 0.0f); fill = 0; xi = 0; }

    // reponse utilisateur (« Custom IR ») : preparee sur le thread de messages, prise par le thread audio
    void setUser (std::unique_ptr<IrSet> u) { if (u == nullptr) clearUser.store (true); else clearUser.store (false); auto* old = pendingUser.exchange (u.release()); delete old; }
    static std::unique_ptr<IrSet> makeUser (const std::vector<float>& h) { juce::dsp::FFT f (7); auto s = std::make_unique<IrSet>(); s->build (h, f); return s; }

    // gains des 4 voies ; user1 / user2 : la voie du baffle est remplacee par la reponse utilisateur
    void setGains (double g1w, double g1t, double g2w, double g2t, bool user1, bool user2, bool cabOn)
    {
        if (clearUser.exchange (false)) { user.reset(); haveC = false; }
        if (auto* u = pendingUser.exchange (nullptr)) { user.reset (u); haveC = false; }
        const bool u1 = user1 && user, u2 = user2 && user;
        if (haveC && g1w == gw[0] && g1t == gw[1] && g2w == gw[2] && g2t == gw[3] && u1 == lu1 && u2 == lu2 && cabOn == on) return;
        const bool wasOn = on; on = cabOn; gw[0] = g1w; gw[1] = g1t; gw[2] = g2w; gw[3] = g2t; lu1 = u1; lu2 = u2;
        Cold.swap (C); fadePending = haveC && wasOn && on;
        std::fill (C.begin(), C.end(), std::complex<float> {});
        auto addSet = [&] (const IrSet& s, float g) { if (g == 0.0f) return; for (int p = 0; p < s.P && p < P; ++p) for (int k = 0; k < NB; ++k) C[(size_t) p * NB + (size_t) k] += g * s.S[(size_t) p * NB + (size_t) k]; };
        if (u1) addSet (*user, (float) g1w); else { addSet (ir[0], (float) g1w); addSet (ir[1], (float) g1t); }
        if (u2) addSet (*user, (float) g2w); else { addSet (ir[2], (float) g2w); addSet (ir[3], (float) g2t); }
        haveC = true;
    }
    // un echantillon (sortie retardee de B echantillons)
    inline float tick (float x)
    {
        const float y = outBlk[fill]; inBlk[fill] = x;
        if (++fill == B) { block(); fill = 0; }
        return y;
    }
    int latency() const { return B; }
private:
    void block()
    {
        if (! on)
        {
            for (int i = 0; i < B; ++i) outBlk[i] = inBlk[i];
            for (int i = 0; i < B; ++i) { hist[i] = hist[i + B]; hist[i + B] = inBlk[i]; }
            pushSpectrum(); return;
        }
        for (int i = 0; i < B; ++i) { hist[i] = hist[i + B]; hist[i + B] = inBlk[i]; }
        pushSpectrum();
        render (C, work);
        if (fadePending)
        {
            render (Cold, work2);
            for (int i = 0; i < B; ++i) { const float a = (i + 0.5f) / B; outBlk[i] = work2[(size_t) (B + i)] * (1 - a) + work[(size_t) (B + i)] * a; }
            fadePending = false;
        }
        else for (int i = 0; i < B; ++i) outBlk[i] = work[(size_t) (B + i)];
        xi = (xi + 1) % P;
    }
    void pushSpectrum()
    {
        for (int i = 0; i < N; ++i) work[(size_t) i] = hist[i]; for (int i = N; i < 2 * N; ++i) work[(size_t) i] = 0.0f;
        fft.performRealOnlyForwardTransform (work.data(), true);
        for (int k = 0; k < NB; ++k) X[(size_t) xi * NB + (size_t) k] = { work[(size_t) (2 * k)], work[(size_t) (2 * k + 1)] };
        if (! on) xi = (xi + 1) % P;
    }
    void render (const std::vector<std::complex<float>>& H, std::vector<float>& out)
    {
        std::fill (acc.begin(), acc.end(), std::complex<float> {});
        for (int p = 0; p < P; ++p)
        {
            const int xs = (xi - p + P) % P; const auto* xv = &X[(size_t) xs * NB]; const auto* hv = &H[(size_t) p * NB];
            for (int k = 0; k < NB; ++k) acc[(size_t) k] += xv[k] * hv[k];
        }
        for (int k = 0; k < NB; ++k) { out[(size_t) (2 * k)] = acc[(size_t) k].real(); out[(size_t) (2 * k + 1)] = acc[(size_t) k].imag(); }
        for (int i = 2 * NB; i < 2 * N; ++i) out[(size_t) i] = 0.0f;
        fft.performRealOnlyInverseTransform (out.data());
    }
    juce::dsp::FFT fft { 7 };
    IrSet ir[4]; std::unique_ptr<IrSet> user; std::atomic<IrSet*> pendingUser { nullptr }; std::atomic<bool> clearUser { false };
    int P = 1, xi = 0, fill = 0; bool on = true, haveC = false, fadePending = false, lu1 = false, lu2 = false; double gw[4] {};
    std::vector<std::complex<float>> X, C, Cold, acc; std::vector<float> work, work2;
    float hist[2 * B] {}, inBlk[B] {}, outBlk[B] {}, dly[B] {};
public:
    ~Conv() { delete pendingUser.exchange (nullptr); }
};
}
