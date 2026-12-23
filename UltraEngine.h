// Darkbass 1.4 : moteur recale sur les mesures Klone de la Darkglass Ultra (B7U / VDU + section baffles).
// C++17 pur (sans JUCE), utilise par le plugin et par le banc de mesure.
#pragma once
#include <cmath>
#include <cstring>
#include <algorithm>
#include "UltraData.h"
#include "UltraResid.h"

namespace nh_ultra
{
constexpr int NP = 44;
enum P { PedalBypass = 0, Distortion = 1, Model = 2, InputGain = 5, OutputGain = 6, Attack = 7, Grunt = 8, LMSw = 9, HMSw = 10,
         Level = 11, Drive = 12, Bass = 13, LowMids = 14, HighMids = 15, Treble = 16, Master = 17, Blend = 18, EQMode = 19,
         LMSwU = 20, HMSwU = 21, BassU = 22, LMU = 23, HMU = 24, TrebU = 25, ActiveCab = 26, Cab1Active = 27, Cab1Level = 28,
         Tw1 = 29, Cab1Pos = 30, Cab1Dist = 31, Cab1Mic = 32, Cab1Phase = 33, Cab2Active = 34, Cab2Level = 35, Tw2 = 36,
         Cab2Pos = 37, Cab2Dist = 38, Cab2Mic = 39, Cab2Phase = 40, Cab1Pan = 41, Cab2Pan = 42, Gate = 43 };

// Valeurs par defaut de la reference (position normalisee)
constexpr double kDefault[NP] = { 1.0, 1.0, 0.0, 1.0, 0.5, 0.8, 0.8, 0.5, 0.0, 0.0, 0.5, 0.77, 0.83, 0.66, 0.33, 0.69, 0.5, 0.5, 1.0, 0.0,
                                  0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 1.0, 1.0, 0.8, 0.8, 0.5, 0.0, 0.125, 0.0, 1.0, 0.523333311, 0.7, 0.25,
                                  0.5, 0.0, 0.0, 0.5, 0.5, 0.1925 };
// reglage de reference des tables de corrections (« Repos » de la mesure : gain d'entree -48 dB, gate -90 dB)
constexpr double kRepos[NP] = { 1.0, 1.0, 0.0, 1.0, 0.5, 0.0, 0.8, 0.5, 0.0, 0.0, 0.5, 0.77, 0.83, 0.66, 0.33, 0.69, 0.5, 0.5, 1.0, 0.0,
                                0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 1.0, 1.0, 0.8, 0.8, 0.5, 0.0, 0.125, 0.0, 1.0, 0.523333311, 0.7, 0.25,
                                0.5, 0.0, 0.0, 0.5, 0.5, 0.0 };
constexpr double kPi = 3.14159265358979323846;
constexpr int kBands = 31;
inline double bandHz (int i) { return 1000.0 * std::pow (2.0, (i - 17) / 3.0); }
inline double db2lin (double d) { return std::pow (10.0, d / 20.0); }

// ---- lois d'affichage (identiques a la reference) ----
inline bool on2 (double x) { return x > 0.505; }                                   // 2 positions : bascule a 0.51
inline int choice3 (double x) { return x <= 0.255 ? 0 : (x < 0.745 ? 1 : 2); }      // 3 positions : 0.26 / 0.75
inline int choice9 (double x) { return std::clamp ((int) std::floor (x * 8.0 + 0.5), 0, 8); }
inline double dbLaw (double x) { return -48.0 + 60.0 * x; }
inline double gateDb (double x)
{
    const double p = std::clamp (x, 0.0, 1.0) * 100.0; const int k = std::min (99, (int) p); const double f = p - k;
    return data::gateText[k] + f * (data::gateText[k + 1] - data::gateText[k]);
}
inline bool isChoice (int p)
{
    switch (p) { case PedalBypass: case Distortion: case Model: case Attack: case Grunt: case LMSw: case HMSw: case EQMode: case LMSwU: case HMSwU:
                 case ActiveCab: case Cab1Active: case Cab1Mic: case Cab1Phase: case Cab2Active: case Cab2Mic: case Cab2Phase: return true; default: return false; }
}
inline int choiceCount (int p)
{
    switch (p) { case Attack: case Grunt: case LMSw: case HMSw: case LMSwU: case HMSwU: return 3; case Cab1Mic: case Cab2Mic: return 9; default: return isChoice (p) ? 2 : 0; }
}
inline int choiceIndex (int p, double x) { const int n = choiceCount (p); return n == 3 ? choice3 (x) : n == 9 ? choice9 (x) : (on2 (x) ? 1 : 0); }

// ---- filtres ----
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double tick (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void setCoefs (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    void copyCoefs (const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    // reponse (amplitude au carre) a la frequence f
    double mag2 (double f, double fs) const
    {
        const double w = 2 * kPi * f / fs, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2), dr = 1 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
        return (nr * nr + ni * ni) / std::max (1e-30, dr * dr + di * di);
    }
};
// analogique -> numerique (bilineaire avec pre-distorsion a f0)
inline void analog2 (Biquad& q, double B0, double B1, double B2, double A0, double A1, double A2, double f0, double fs)
{
    const double w0 = 2 * kPi * std::min (f0, 0.45 * fs), K = w0 / std::tan (w0 / (2 * fs)), K2 = K * K;
    q.setCoefs (B0 + B1 * K + B2 * K2, 2 * B0 - 2 * B2 * K2, B0 - B1 * K + B2 * K2, A0 + A1 * K + A2 * K2, 2 * A0 - 2 * A2 * K2, A0 - A1 * K + A2 * K2);
}
inline void analog1 (Biquad& q, double B0, double B1, double A0, double A1, double f0, double fs)
{
    const double w0 = 2 * kPi * std::min (f0, 0.45 * fs), K = w0 / std::tan (w0 / (2 * fs));
    q.setCoefs (B0 + B1 * K, B0 - B1 * K, 0, A0 + A1 * K, A0 - A1 * K, 0);
}
inline void hp1 (Biquad& q, double f, double fs) { const double w = 2 * kPi * f; analog1 (q, 0, 1, w, 1, f, fs); }
inline void lp1 (Biquad& q, double f, double fs) { const double w = 2 * kPi * f; analog1 (q, w, 0, w, 1, f, fs); }
inline void hp2 (Biquad& q, double f, double Q, double fs) { const double w = 2 * kPi * f; analog2 (q, 0, 0, 1, w * w, w / Q, 1, f, fs); }
inline void lp2 (Biquad& q, double f, double Q, double fs) { const double w = 2 * kPi * f; analog2 (q, w * w, 0, 0, w * w, w / Q, 1, f, fs); }
inline void apeak (Biquad& q, double f, double Q, double db, double fs) { const double A = std::pow (10.0, db / 40), w = 2 * kPi * f; analog2 (q, w * w, w * A / Q, 1, w * w, w / (A * Q), 1, f, fs); }
inline void lshelf1 (Biquad& q, double f, double db, double fs)
{ const double g = db2lin (db), w = 2 * kPi * f; if (g >= 1) analog1 (q, g * w, 1, w, 1, f, fs); else analog1 (q, w, 1, w / g, 1, f, fs); }
inline void hshelf1 (Biquad& q, double f, double db, double fs)
{ const double g = db2lin (db), w = 2 * kPi * f; if (g >= 1) analog1 (q, w, g, w, 1, f, fs); else analog1 (q, w, 1, w, 1 / g, f, fs); }
// RBJ
inline void rbjPeak (Biquad& q, double f, double Q, double db, double fs)
{ const double A = std::pow (10.0, db / 40), w = 2 * kPi * std::min (f, 0.49 * fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * Q); q.setCoefs (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
inline void rbjLow (Biquad& q, double f, double Q, double db, double fs)
{
    const double A = std::pow (10.0, db / 40), w = 2 * kPi * std::min (f, 0.49 * fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * Q), sA = 2 * std::sqrt (A) * al;
    q.setCoefs (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA), (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA);
}
inline void rbjHigh (Biquad& q, double f, double Q, double db, double fs)
{
    const double A = std::pow (10.0, db / 40), w = 2 * kPi * std::min (f, 0.49 * fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * Q), sA = 2 * std::sqrt (A) * al;
    q.setCoefs (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA), (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
}

// Egaliseur graphique 31 bandes au tiers d'octave (les bandes de mesure de Klone), compense pour l'interaction des bandes.
struct GraphicEQ
{
    Biquad bq[kBands]; bool used[kBands] {}; bool any = false;
    double efs = 0, c1[kBands][3], s1[kBands][3], c2[kBands][3], s2[kBands][3];   // points d'evaluation (3 par bande)
    void reset() { for (auto& b : bq) b.reset(); }
    void prepareEval (double fs)
    {
        if (efs == fs) return; efs = fs; const double r[3] = { 0.92, 1.0, 1.087 };
        for (int i = 0; i < kBands; ++i) for (int k = 0; k < 3; ++k) { const double w = 2 * kPi * bandHz (i) * r[k] / fs; c1[i][k] = std::cos (w); s1[i][k] = std::sin (w); c2[i][k] = std::cos (2 * w); s2[i][k] = std::sin (2 * w); }
    }
    static double m2 (const Biquad& q, double C1, double S1, double C2, double S2)
    {
        const double nr = q.b0 + q.b1 * C1 + q.b2 * C2, ni = -(q.b1 * S1 + q.b2 * S2), dr = 1 + q.a1 * C1 + q.a2 * C2, di = -(q.a1 * S1 + q.a2 * S2);
        return (nr * nr + ni * ni) / std::max (1e-30, dr * dr + di * di);
    }
    void design (const double* target, double fs)
    {
        prepareEval (fs); double g[kBands], tg[kBands]; any = false; int nb = 0;
        for (int i = 0; i < kBands; ++i) { tg[i] = std::clamp (target[i], -40.0, 30.0); used[i] = bandHz (i) < 0.44 * fs && std::abs (tg[i]) > 0.01; g[i] = tg[i]; any |= used[i]; if (bandHz (i) < 0.44 * fs) nb = i + 1; }
        if (! any) return;
        constexpr double Q = 4.318;
        for (int it = 0; it < 8; ++it)
        {
            for (int i = 0; i < kBands; ++i) if (used[i]) rbjPeak (bq[i], bandHz (i), Q, g[i], fs); else bq[i].setCoefs (1, 0, 0, 1, 0, 0);
            if (it == 7) break;
            for (int i = 0; i < nb; ++i)
            {
                double s = 0;
                for (int k = 0; k < 3; ++k) { double m = 1; for (int j = 0; j < nb; ++j) if (used[j] && std::abs (j - i) <= 6) m *= m2 (bq[j], c1[i][k], s1[i][k], c2[i][k], s2[i][k]); s += m; }
                double far = 0; for (int j = 0; j < nb; ++j) if (used[j] && std::abs (j - i) > 6) far += g[j] * 0.0;   // bandes lointaines : effet negligeable
                const double resp = 10 * std::log10 (s / 3.0) + far, err = tg[i] - resp;
                if (used[i] || std::abs (err) > 0.05) { used[i] = true; g[i] = std::clamp (g[i] + 0.85 * err, -45.0, 36.0); }
            }
        }
    }
    inline double tick (double x) { if (! any) return x; for (int i = 0; i < kBands; ++i) if (used[i]) x = bq[i].tick (x); return x; }
};

// Polynome de l'egaliseur (ajuste sur les balayages)
inline double poly (const double* c, int n, double x) { double s = 0, p = 1; for (int i = 0; i < n; ++i) { s += c[i] * p; p *= (x - 0.5); } return s; }
inline void eqKnob (Biquad& q, int kind, const double* c, double x, double fscale, double fs)
{
    const double g = poly (c, 6, x), f = std::exp (poly (c + 6, 4, x)) * fscale, Q = std::exp (poly (c + 10, 4, x));
    if (kind == 0) rbjLow (q, f, Q, g, fs); else if (kind == 1) rbjHigh (q, f, Q, g, fs); else rbjPeak (q, f, Q, g, fs);
}

// Tables de corrections mesurees (UltraResid.h) : bandes + niveau, par reglage
inline void residAt (int p, double x, double* bands, double& L)
{
    const auto& t = resid::tab[p]; L = 0; for (int b = 0; b < kBands; ++b) bands[b] = 0; if (t.n == 0) return;
    if (isChoice (p))
    {
        const int idx = choiceIndex (p, x); for (int i = 0; i < t.n; ++i) if (choiceIndex (p, t.x[i]) == idx) { L = t.L[i]; for (int b = 0; b < kBands; ++b) bands[b] = t.b[i][b]; return; }
        return;
    }
    int i = 0; while (i + 1 < t.n && t.x[i + 1] < x) ++i;
    if (t.n == 1 || x <= t.x[0]) { L = t.L[0]; for (int b = 0; b < kBands; ++b) bands[b] = t.b[0][b]; return; }
    if (i + 1 >= t.n) { L = t.L[t.n - 1]; for (int b = 0; b < kBands; ++b) bands[b] = t.b[t.n - 1][b]; return; }
    const double f = std::clamp ((x - t.x[i]) / std::max (1e-9, t.x[i + 1] - t.x[i]), 0.0, 1.0);
    L = t.L[i] + f * (t.L[i + 1] - t.L[i]); for (int b = 0; b < kBands; ++b) bands[b] = t.b[i][b] + f * (t.b[i + 1][b] - t.b[i][b]);
}

struct Engine
{
    double fs = 48000; double pos[NP] {};
    // etats
    Biquad pre[7], post[3], cl[3], eq[4], eqU[4];
    GraphicEQ geqPre, geqPost;
    double gin = 1, gout = 1, gPreClip = 1, gPostClip = 1, gClean = 0, gDrv = 0, gMaster = 1, gBypass = 1, gResid = 1, gPreResid = 1, gLevel = 1;
    bool bypassed = false, cabOn = true, vdu = false; double g1w = 1, g1t = 1, g2w = 1, g2t = 1, gNoCab = 1;
    // gate
    double gateThr = 0, env = 0, gateGain = 1; double gAttCoef = 0, gRelDb = 0, gateFloor = 0; bool gateOn = false, gateIsOpen = false;
    // parametres du moteur (ajustes sur les mesures)
    double clipScale = resid::clipScale, clipAsym = resid::clipAsym, drivePre = resid::drivePre, bypassDb = resid::bypassDb, noCabDb = resid::noCabDb, gateOffset = resid::gateOffset, gateHyst = resid::gateHyst, clipLeak = resid::clipLeak, cleanSat = resid::cleanSat; double gateThrOpen = 0;

    void prepare (double sampleRate) { fs = sampleRate; for (int i = 0; i < NP; ++i) pos[i] = kDefault[i]; update(); reset(); }
    void reset()
    {
        for (auto* a : { pre, post, cl, eq, eqU }) (void) a;
        for (auto& b : pre) b.reset(); for (auto& b : post) b.reset(); for (auto& b : cl) b.reset(); for (auto& b : eq) b.reset(); for (auto& b : eqU) b.reset();
        geqPre.reset(); geqPost.reset(); env = 0; gateIsOpen = false; gateGain = gateOn ? gateFloor : 1.0;
    }
    void setParam (int p, double v) { if (p >= 0 && p < NP) pos[p] = std::clamp (v, 0.0, 1.0); }

    // tout recalculer (a appeler quand un reglage change)
    void update()
    {
        const double* L = data::linP; const double sign = L[0]; const double* lp = L + 1;
        // chemin clair
        cl[0].setCoefs (1, 0, 0, 1, 0, 0); hp1 (cl[0], lp[1], fs); lshelf1 (cl[1], lp[2], lp[3], fs); hshelf1 (cl[2], lp[4], lp[5], fs);
        // chemin de distorsion : Pre
        const double* q = lp + 7; // f1,q1,f2,f3,g3,f4,q4,g4,f5,q5,g5,f6,g6,f7
        hp2 (pre[0], q[0], q[1], fs); hp1 (pre[1], q[2], fs); lshelf1 (pre[2], q[3], q[4], fs); apeak (pre[3], q[5], q[6], q[7], fs); apeak (pre[4], q[8], q[9], q[10], fs); hshelf1 (pre[5], q[11], q[12], fs); lp1 (pre[6], q[13], fs);
        // Post (B7K : T ponte + deux passe-bas Sallen-Key)
        const double tau = 33e3 * 680e-12, n1 = tau * 133e3 / 33e3, n2 = tau * 22e-9 * 100e3, d1 = 22e-9 * 100e3 + n1;
        analog2 (post[0], 1, n1, n2, 1, d1, n2, 1.0 / (2 * kPi * std::sqrt (n2)), fs); lp2 (post[1], 10700, 0.463, fs); lp2 (post[2], 3337, 0.691, fs);
        // egaliseur (lie / delie)
        vdu = on2 (pos[Model]); const bool unl = on2 (pos[EQMode]) && vdu;
        const double LMF[3] = { 1.0, 4.0, 2.0 }, HMF[3] = { 0.25, 1.0, 0.5 };
        const double b = unl ? pos[BassU] : pos[Bass], lm = unl ? pos[LMU] : pos[LowMids], hm = unl ? pos[HMU] : pos[HighMids], tr = unl ? pos[TrebU] : pos[Treble];
        const int lms = choice3 (unl ? pos[LMSwU] : pos[LMSw]), hms = choice3 (unl ? pos[HMSwU] : pos[HMSw]);
        eqKnob (eq[0], data::bassKind, data::bassPoly, b, 1.0, fs); eqKnob (eq[1], data::lmKind, data::lmPoly, lm, LMF[lms], fs);
        eqKnob (eq[2], data::hmKind, data::hmPoly, hm, HMF[hms], fs); eqKnob (eq[3], data::trebKind, data::trebPoly, tr, 1.0, fs);
        // corrections mesurees
        double tPre[kBands] {}, tPost[kBands] {}, Lpre = 0, Lpost = 0, Ldrv = 0, bnd[kBands], Lr;
        bypassed = ! on2 (pos[PedalBypass]); cabOn = on2 (pos[ActiveCab]); const bool c1 = on2 (pos[Cab1Active]), c2 = on2 (pos[Cab2Active]);
        // repartition par bande entre baffle 1 et baffle 2 (reglage actuel et reglage de depart)
        auto pan = [] (double x) { const double th = (x + 1) * kPi / 4; return std::cos (th) / std::cos (kPi / 4); };
        auto gains = [&] (const double* ps, double* g)
        {
            const bool a1 = on2 (ps[Cab1Active]), a2 = on2 (ps[Cab2Active]);
            const double s1 = a1 ? (on2 (ps[Cab1Phase]) ? -1.0 : 1.0) * pan (-1 + 2 * ps[Cab1Pan]) : 0.0, s2 = a2 ? (on2 (ps[Cab2Phase]) ? -1.0 : 1.0) * pan (-1 + 2 * ps[Cab2Pan]) : 0.0;
            g[0] = s1 * db2lin (dbLaw (ps[Cab1Level]) - dbLaw (kDefault[Cab1Level])); g[1] = s1 * db2lin (dbLaw (ps[Tw1]) - dbLaw (kDefault[Tw1]));
            g[2] = s2 * db2lin (dbLaw (ps[Cab2Level]) - dbLaw (kDefault[Cab2Level])); g[3] = s2 * db2lin (dbLaw (ps[Tw2]) - dbLaw (kDefault[Tw2]));
        };
        auto share = [] (const double* g, int b, int cab)   // part de la puissance du baffle dans la bande
        {
            const auto& E = data::bandE[b]; double tot = 0, own = 0; const int a = cab == 1 ? 0 : 2;
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { const double v = g[i] * g[j] * E[i][j]; tot += v; if (i >= a && i < a + 2 && j >= a && j < a + 2) own += v; }
            return tot > 1e-30 ? std::clamp (own / tot, 0.0, 1.0) : 0.0;
        };
        double gCur[4], gDef[4], gCtx[4]; gains (pos, gCur); gains (kDefault, gDef);
        { double pc[NP]; for (int i = 0; i < NP; ++i) pc[i] = kDefault[i]; pc[Cab1Active] = 0; gains (pc, gCtx); }
        auto remap = [&] (double R, int b, int cab, bool ctxOff)   // correction mesuree au depart -> correction au reglage actuel
        {
            const double sd = share (ctxOff ? gCtx : gDef, b, cab), sc = share (gCur, b, cab); if (sd < 1e-4) return 0.0;
            const double m = std::max (1e-4, (std::pow (10.0, R / 10) - 1 + sd) / sd); return 10 * std::log10 (std::max (1e-6, sc * m + 1 - sc));
        };
        auto add = [&] (int p, bool toPre, double lfPre)
        {
            residAt (p, pos[p], bnd, Lr); double b0[kBands], L0; residAt (p, kRepos[p], b0, L0);
            const bool k1 = (p == Cab1Pos || p == Cab1Dist || p == Cab1Mic), k2 = (p == Cab2Pos || p == Cab2Dist || p == Cab2Mic);
            if (k1 || k2)
            {
                const bool ctxOff = (p == Cab2Dist); const int cab = k1 ? 1 : 2;
                for (int k = 0; k < kBands; ++k) tPost[k] += remap (bnd[k] - b0[k], k, cab, ctxOff);
                Lpost += remap (Lr - L0, 31, cab, ctxOff); return;
            }
            for (int k = 0; k < kBands; ++k) (toPre ? tPre : tPost)[k] += bnd[k] - b0[k];
            if (p == Level) { Ldrv += Lr - L0; return; }
            Lpre += lfPre * (Lr - L0); Lpost += (1 - lfPre) * (Lr - L0);
        };
        { residAt (resid::kBase, 0, bnd, Lr); for (int k = 0; k < kBands; ++k) tPost[k] += bnd[k]; Lpost += Lr; }
        for (int p = 0; p < NP; ++p)
        {
            if (resid::tab[p].n == 0) continue;
            const bool pedalKnob = (p >= Distortion && p <= TrebU && p != InputGain && p != OutputGain);
            const bool cab1Knob = (p >= Cab1Level && p <= Cab1Phase) || p == Cab1Pan, cab2Knob = (p >= Cab2Level && p <= Cab2Phase) || p == Cab2Pan;
            if (bypassed && pedalKnob) continue;
            if (! cabOn && (cab1Knob || cab2Knob || p == Cab1Active || p == Cab2Active)) continue;
            if (! c1 && cab1Knob) continue; if (! c2 && cab2Knob) continue;
            const bool preK = (p == Attack || p == Grunt);
            add (p, preK, p == Drive ? drivePre : (preK ? 1.0 : 0.0));
        }
        geqPre.design (tPre, fs); geqPost.design (tPost, fs);
        gPreResid = db2lin (Lpre); gResid = db2lin (Lpost); gLevel = db2lin (Ldrv);
        // gains
        gin = db2lin (dbLaw (pos[InputGain])); gout = db2lin (dbLaw (pos[OutputGain]));
        const bool dist = on2 (pos[Distortion]); const double bl = pos[Blend];
        gClean = lp[0] * (1 - (dist ? bl : 0.0)); gDrv = dist && pos[Level] > 0.004 ? bl : 0.0;
        gPreClip = clipScale; gPostClip = sign * lp[6] / clipScale;
        gBypass = db2lin (bypassDb);
        // baffles
        const double s1 = c1 ? (on2 (pos[Cab1Phase]) ? -1.0 : 1.0) * pan (-1 + 2 * pos[Cab1Pan]) : 0.0, s2 = c2 ? (on2 (pos[Cab2Phase]) ? -1.0 : 1.0) * pan (-1 + 2 * pos[Cab2Pan]) : 0.0;
        g1w = s1 * db2lin (dbLaw (pos[Cab1Level]) - dbLaw (kDefault[Cab1Level])); g1t = s1 * db2lin (dbLaw (pos[Tw1]) - dbLaw (kDefault[Tw1]));
        g2w = s2 * db2lin (dbLaw (pos[Cab2Level]) - dbLaw (kDefault[Cab2Level])); g2t = s2 * db2lin (dbLaw (pos[Tw2]) - dbLaw (kDefault[Tw2]));
        gNoCab = db2lin (noCabDb);
        // gate : seuil = valeur affichee, apres le gain d'entree
        gateOn = true; gateThr = db2lin (gateDb (pos[Gate]) + gateOffset); gateThrOpen = db2lin (gateDb (pos[Gate]) + gateOffset + gateHyst);
        gAttCoef = 1 - std::exp (-1.0 / (0.002 * fs)); gRelDb = 15.0 / (0.147 * fs); gateFloor = db2lin (-60);
    }
    inline double clip (double u) const
    {
        const double a = clipAsym, ta = std::tanh (a), d = 1 - ta * ta;
        return (std::tanh (u + a) - ta + clipLeak * u) / (d + clipLeak);
    }
    // un echantillon : entree -> sortie avant baffles (le banc et le plugin convoluent ensuite)
    inline double tick (double x)
    {
        x *= gin;
        if (gateOn)
        {
            const double a = std::abs (x); env = a > env ? a : env * 0.9995 + a * 0.0005;   // crete a retour lent
            gateIsOpen = gateIsOpen ? env > gateThr : env > gateThrOpen; const bool open = gateIsOpen;
            if (open) gateGain += (1.0 - gateGain) * gAttCoef;
            else gateGain = std::max (gateFloor, gateGain * std::pow (10.0, -gRelDb / 20.0));
            x *= gateGain;
        }
        double y;
        if (bypassed) y = x * gBypass;
        else
        {
            double c = 0; if (gClean != 0) { c = x; if (cleanSat > 0) c = cleanSat * std::tanh (c / cleanSat); c *= gClean; for (auto& b : cl) c = b.tick (c); }
            double d = 0;
            if (gDrv != 0)
            {
                double u = geqPre.tick (x) * gPreResid; for (auto& b : pre) u = b.tick (u);
                u = clip (u * gPreClip); for (auto& b : post) u = b.tick (u); d = u * gPostClip * gDrv * gLevel;
            }
            y = c + d; for (auto& b : eq) y = b.tick (y);
        }
        return geqPost.tick (y) * gResid;
    }
};
}
