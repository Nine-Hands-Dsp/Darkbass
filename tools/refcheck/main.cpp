// Mesure du processeur Darkbass reel avec les fonctions de mesure (Analysis.h).
// Entree : fichier de plan simplifie (noms + textes de la reference, positions des tests). Sortie : une ligne par test.
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analysis.h"
#define private public
#include "PluginProcessor.h"
#undef private
#include <cstdio>
using namespace juce;
static double parseNum (String t) { t = t.replaceCharacter (',', '.').trim(); auto n = t.initialSectionContainingOnly ("+-0123456789."); if (n.isEmpty() || ! n.containsAnyOf ("0123456789")) return analyse::NaN; double v = n.getDoubleValue(); auto u = t.substring (n.length()).trim().toLowerCase(); if (u.startsWith ("khz") || u == "k") v *= 1000; return v; }
static bool numUnit (const String& t, double& v, String& u)
{ v = parseNum (t); if (std::isnan (v)) return false; auto r = t.replaceCharacter (',', '.').trim(); u = r.substring (r.initialSectionContainingOnly ("+-0123456789.").length()).trim().toLowerCase().removeCharacters (" ");
  if (u.startsWith ("khz") || u == "k") u = "hz"; if (u == "s" || u == "sec") { v *= 1000; u = "ms"; } if (u == ":1" || u == "x") u = ""; return true; }
static String keyText (const String& t) { return t.toLowerCase().removeCharacters (" \t").replaceCharacter (',', '.'); }
struct Host : analyse::Renderer
{
    DarkbassAudioProcessor p; std::vector<AudioProcessorParameter*> ps; std::vector<int> map; std::vector<StringArray> rt; std::vector<std::vector<std::pair<double, String>>> tgt; std::vector<double> last;
    double conv (int i, double v) const
    {
        const int j = map[(size_t) i]; if (j < 0) return v; const auto& R = rt[(size_t) i]; if (R.size() < 101) return v;
        const int k0 = jlimit (0, 99, (int) std::floor (v * 100)); const double f = jlimit (0.0, 1.0, v * 100 - k0); double a, b; String ua, ub; const String ta = R[k0], tb = R[k0 + 1]; const auto& T = tgt[(size_t) j];
        if (numUnit (ta, a, ua) && numUnit (tb, b, ub) && ua == ub)
        {   const double want = a + f * (b - a); std::vector<double> nv (T.size(), analyse::NaN); bool any = false;
            for (size_t q = 0; q < T.size(); ++q) { double x; String u; if (numUnit (T[q].second, x, u) && u == ua) { nv[q] = x; any = true; } } if (! any) return v;
            const double tol = 1e-6 * jmax (1.0, std::abs (want)); int r0 = -1, r1 = -1; double bestRun = -1;
            for (size_t q = 0; q < nv.size();) { if (! std::isnan (nv[q]) && std::abs (nv[q] - want) <= tol) { size_t e = q; while (e + 1 < nv.size() && ! std::isnan (nv[e + 1]) && std::abs (nv[e + 1] - want) <= tol) ++e; if ((double) (e - q) > bestRun) { bestRun = (double) (e - q); r0 = (int) q; r1 = (int) e; } q = e + 1; } else ++q; }
            if (r0 >= 0) return r0 == r1 ? T[(size_t) r0].first : (r0 == 0 ? 0.0 : r1 == (int) T.size() - 1 ? 1.0 : 0.5 * (T[(size_t) r0].first + T[(size_t) r1].first));
            for (size_t q = 0; q + 1 < nv.size(); ++q) if (! std::isnan (nv[q]) && ! std::isnan (nv[q + 1]) && (nv[q] - want) * (nv[q + 1] - want) < 0) return T[q].first + (want - nv[q]) / (nv[q + 1] - nv[q]) * (T[q + 1].first - T[q].first);
            size_t bq = 0; double bd = 1e300; for (size_t q = 0; q < nv.size(); ++q) if (! std::isnan (nv[q]) && std::abs (nv[q] - want) < bd) { bd = std::abs (nv[q] - want); bq = q; } return T[bq].first;
        }
        const auto key = keyText (f < 0.5 ? ta : tb); int r0 = -1, r1 = -1; for (size_t q = 0; q < T.size(); ++q) if (keyText (T[q].second) == key) { if (r0 < 0) r0 = (int) q; r1 = (int) q; }
        if (r0 >= 0) return r0 == 0 ? 0.0 : r1 == (int) T.size() - 1 ? 1.0 : 0.5 * (T[(size_t) r0].first + T[(size_t) r1].first); return v;
    }
    void render (const analyse::Pos& pos, const analyse::Buf& in, analyse::Buf& l, analyse::Buf& r, const std::vector<analyse::Ev>&, double settle) override
    {
        for (size_t i = 0; i < pos.size() && i < map.size(); ++i) if (map[i] >= 0) { const double v = conv ((int) i, pos[i]); if (std::abs (v - last[(size_t) map[i]]) > 1e-7) { ps[(size_t) map[i]]->setValueNotifyingHost ((float) v); last[(size_t) map[i]] = v; } }
        p.reset(); AudioBuffer<float> b (2, 64); MidiBuffer m; const int pre = (int) (settle * analyse::kFs / 64);
        for (int k = 0; k < pre; ++k) { b.clear(); m.clear(); p.processBlock (b, m); }
        l.assign (in.size(), 0.f);
        for (size_t a = 0; a < in.size(); a += 64)
        { b.clear(); m.clear(); const int n = (int) jmin<size_t> (64, in.size() - a); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in.data() + a, n); p.processBlock (b, m); std::copy_n (b.getReadPointer (0), n, l.data() + a); }
        r = l;
    }
};
int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init; analyse::gEss = true;
    FILE* f = std::fopen (argv[1], "r"); int np, nt; if (std::fscanf (f, "%d", &np) != 1) return 1; char line[4096]; std::fgets (line, sizeof line, f);
    Host h; h.p.setRateAndBufferSizeDetails (48000, 64); h.p.prepareToPlay (48000, 64); for (auto* q : h.p.getParameters()) h.ps.push_back (q); h.last.assign (h.ps.size(), -1);
    h.tgt.assign (h.ps.size(), {}); for (size_t j = 0; j < h.ps.size(); ++j) for (int k = 0; k <= 200; ++k) h.tgt[j].push_back ({ k / 200.0, h.ps[j]->getText ((float) (k / 200.0), 64).trim() });
    for (int i = 0; i < np; ++i)
    {
        std::fgets (line, sizeof line, f); const String nm = String::fromUTF8 (line).trimEnd(); int j = -1;
        for (size_t q = 0; q < h.ps.size(); ++q) if (h.ps[q]->getName (64) == nm) j = (int) q;
        h.map.push_back (j); StringArray t; for (int k = 0; k < 101; ++k) { std::fgets (line, sizeof line, f); t.add (String::fromUTF8 (line).trimEnd()); } h.rt.push_back (t);
        std::fprintf (stderr, "%-28s -> %s  [%s | %s | %s]  conv(0)=%.3f conv(.5)=%.3f conv(1)=%.3f\n", nm.toRawUTF8(), j >= 0 ? h.ps[(size_t) j]->getName (64).toRawUTF8() : "(absent)", j >= 0 ? h.ps[(size_t) j]->getText (0.0f, 64).toRawUTF8() : "", j >= 0 ? h.ps[(size_t) j]->getText (0.5f, 64).toRawUTF8() : "", j >= 0 ? h.ps[(size_t) j]->getText (1.0f, 64).toRawUTF8() : "", h.conv ((int) h.map.size() - 1, 0.0), h.conv ((int) h.map.size() - 1, 0.5), h.conv ((int) h.map.size() - 1, 1.0));
    }
    if (std::fscanf (f, "%d", &nt) != 1) return 1;
    FILE* o = std::fopen (argv[2], "w");
    for (int t = 0; t < nt; ++t)
    {
        int idx, st; if (std::fscanf (f, "%d %d", &idx, &st) != 2) return 1; analyse::Pos P ((size_t) np); for (int k = 0; k < np; ++k) if (std::fscanf (f, "%lf", &P[(size_t) k]) != 1) return 1;
        const auto d = analyse::measure (h, P, nullptr, false, st != 0, 0.6);
        if (getenv ("KCDEBUG")) std::fprintf (stderr, "t%d gin %.5f pos5 %.3f bypass %d cabOn %d gout %.3f raw18 %.3f\n", idx, h.p.engine.gin, h.p.engine.pos[5], (int) h.p.engine.bypassed, (int) h.p.engine.cabOn, h.p.engine.gout, h.p.rawAt (18));
        std::fprintf (o, "%d %d", idx, d.silent ? 1 : 0); for (int q = 0; q < analyse::ND; ++q) std::fprintf (o, " %.5f", d.v[(size_t) q]); for (int b = 0; b < analyse::kBands; ++b) std::fprintf (o, " %.4f", d.bands[(size_t) b]); std::fprintf (o, "\n"); std::fflush (o);
    }
    std::fclose (o); return 0;
}
