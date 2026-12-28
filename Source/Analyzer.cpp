// Breakdown Builder (WOLLER) - track analysis.
#include "Analyzer.h"
#include <cmath>
#include <numeric>
#include <complex>

namespace bb
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (bool hp, double f, double q, double sr)
    {
        f = std::clamp (f, 5.0, sr * 0.45);
        const double w = 2.0 * kPi * f / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        if (hp) { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; }
        else    { b0 = (1 - cw) / 2; b1 = 1 - cw;    b2 = (1 - cw) / 2; }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 = -2.0 * cw / a0; a2 = (1.0 - al) / a0;
    }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

// 4th-order Butterworth sections
std::vector<float> filt (const std::vector<float>& x, double sr, double lo, double hi)
{
    std::vector<float> y (x);
    auto run = [&] (bool hp, double f)
    {
        for (double q : { 0.5412, 1.3066 })
        {
            Biquad b;
            b.set (hp, f, q, sr);
            for (auto& v : y) v = b.process (v);
        }
    };
    if (lo > 0) run (true, lo);
    if (hi > 0) run (false, hi);
    return y;
}

struct Prepared
{
    std::vector<float> click, low, all;
    double sr = 22050.0;
};

Prepared prepare (const std::vector<float>& mono, double sr)
{
    Prepared p;
    int dec = sr >= 80000 ? 4 : sr >= 40000 ? 2 : 1;
    std::vector<float> x = dec > 1 ? filt (mono, sr, 0, sr / dec * 0.42) : mono;
    if (dec > 1)
    {
        std::vector<float> d (x.size() / (size_t) dec);
        for (size_t i = 0; i < d.size(); ++i) d[i] = x[i * (size_t) dec];
        x.swap (d);
    }
    p.sr = sr / dec;
    float pk = 1e-9f;
    for (float v : x) pk = std::max (pk, std::abs (v));
    for (auto& v : x) v /= pk;
    p.click = filt (x, p.sr, 1500.0, 5000.0);
    p.low = filt (x, p.sr, 40.0, 120.0);
    p.all = std::move (x);
    return p;
}

double rmsRange (const std::vector<float>& s, long a, long b)
{
    a = std::max (0L, a);
    b = std::min ((long) s.size(), b);
    if (b <= a) return 0.0;
    double e = 0.0;
    for (long i = a; i < b; ++i) e += (double) s[(size_t) i] * s[(size_t) i];
    return std::sqrt (e / (double) (b - a));
}

double db (double v) { return 20.0 * std::log10 (v + 1e-9); }

double percentile (std::vector<double> v, double q)
{
    if (v.empty()) return 0.0;
    std::sort (v.begin(), v.end());
    return v[(size_t) std::clamp ((int) (q * (double) (v.size() - 1)), 0, (int) v.size() - 1)];
}

struct Grid { double bpm, phaseSec; };

Grid findGrid (const Prepared& p, double knownBpm)
{
    const int hop = std::max (16, (int) std::lround (p.sr * 0.0029));
    const size_t n = p.click.size() / (size_t) hop;
    std::vector<double> env (n), flux (n);
    for (size_t i = 0; i < n; ++i) env[i] = rmsRange (p.click, (long) (i * (size_t) hop), (long) ((i + 1) * (size_t) hop));
    for (size_t i = 1; i < n; ++i) flux[i] = std::max (0.0, env[i] - env[i - 1]);
    const double fps = p.sr / hop;
    double bpm0 = knownBpm;
    if (bpm0 <= 0)
    {
        // autocorrelation over 120-190 BPM
        const double mean = std::accumulate (flux.begin(), flux.end(), 0.0) / (double) std::max<size_t> (1, n);
        const int lagLo = (int) std::floor (fps * 60.0 / 190.0), lagHi = (int) std::ceil (fps * 60.0 / 120.0);
        double best = -1e300;
        int bestLag = lagLo;
        for (int lag = lagLo; lag <= lagHi; ++lag)
        {
            double s = 0.0;
            for (size_t i = 0; i + (size_t) lag < n; ++i) s += (flux[i] - mean) * (flux[i + (size_t) lag] - mean);
            if (s > best) { best = s; bestLag = lag; }
        }
        bpm0 = 60.0 * fps / bestLag;
    }
    auto score = [&] (double bpm, double phase)
    {
        const double spb = 60.0 / bpm * fps;
        double s = 0.0;
        for (double t = phase; t < (double) n; t += spb) s += flux[(size_t) t];
        return s;
    };
    double bestS = -1.0, bestBpm = bpm0, bestPh = 0.0;
    const double lo = knownBpm > 0 ? knownBpm : std::round (bpm0) - 2.0, hi = knownBpm > 0 ? knownBpm : std::round (bpm0) + 2.0;
    for (double b = lo; b <= hi + 1e-9; b += 0.05)
    {
        const double spb = 60.0 / b * fps;
        for (double ph = 0.0; ph < spb; ph += 1.0)
        {
            const double s = score (b, ph);
            if (s > bestS) { bestS = s; bestBpm = b; bestPh = ph; }
        }
    }
    if (knownBpm <= 0) bestBpm = std::round (bestBpm * 2.0) / 2.0;
    return { bestBpm, bestPh / fps };
}

struct BeatData
{
    std::vector<int> codes;
    std::vector<float> barLow;
    std::vector<int> hits16;
    std::vector<double> barAll;
    int bars = 0;
};

BeatData beats (const Prepared& p, const Grid& g)
{
    BeatData d;
    const double spb = 60.0 / g.bpm * p.sr;
    const long ph = (long) std::lround (g.phaseSec * p.sr);
    const int nb = (int) ((double) (p.click.size() - (size_t) ph) / spb + 0.15);   // a nearly complete last beat counts
    d.bars = nb / 4;
    const long w = (long) (p.sr * 0.02), tol = (long) (p.sr * 0.012), step = std::max (1L, (long) (p.sr * 0.003));
    std::vector<double> ratio ((size_t) nb), level ((size_t) nb), lowLev ((size_t) nb), lowRatio ((size_t) nb);
    const long w2 = (long) (p.sr * 0.03);
    for (int k = 0; k < nb; ++k)
    {
        const long pos = ph + (long) (k * spb);
        double best = 0.0;
        for (long dd = -tol; dd <= tol; dd += step)
        {
            const long q = pos + dd;
            const double a = rmsRange (p.click, q, q + w);
            if (a > 0) best = std::max (best, a / (rmsRange (p.click, q - w, q) + 1e-9));
        }
        ratio[(size_t) k] = best;
        // the low-end attack: in a busy mix the click can hide under hats, but the thump still jumps up
        double bestLow = 0.0;
        for (long dd = -tol; dd <= tol; dd += step)
        {
            const long q = pos + dd;
            bestLow = std::max (bestLow, rmsRange (p.low, q, q + w2) / (rmsRange (p.low, q - w2, q) + 1e-9));
        }
        lowRatio[(size_t) k] = bestLow;
        level[(size_t) k] = rmsRange (p.click, pos - tol, pos + w);
        lowLev[(size_t) k] = rmsRange (p.low, pos, pos + (long) (spb * 0.5));
    }
    const double cpk = percentile (level, 0.95), lpkDb = db (percentile (lowLev, 0.95));
    d.codes.resize ((size_t) nb);
    for (int k = 0; k < nb; ++k)
    {
        const bool loudLow = db (lowLev[(size_t) k]) - lpkDb > -8.0;
        const bool click = (ratio[(size_t) k] > 1.4 && level[(size_t) k] > 0.2 * cpk) || (loudLow && lowRatio[(size_t) k] > 2.5);
        d.codes[(size_t) k] = ! click ? 0 : (db (lowLev[(size_t) k]) - lpkDb > -8.0 ? 2 : 1);
    }
    // per bar: low end, overall level, and click hits on the 16th grid
    const double s16 = spb / 4.0;
    std::vector<double> lev16;
    for (int i = 0; i < d.bars * 16; ++i) lev16.push_back (rmsRange (p.click, ph + (long) (i * s16), ph + (long) (i * s16) + w));
    const double c16pk = percentile (lev16, 0.95);
    for (int b = 0; b < d.bars; ++b)
    {
        const long a = ph + (long) (b * 4 * spb), e = ph + (long) ((b + 1) * 4 * spb);
        d.barLow.push_back ((float) (db (rmsRange (p.low, a, e)) - lpkDb));
        d.barAll.push_back (db (rmsRange (p.all, a, e)));
        int h = 0;
        for (int j = 0; j < 16; ++j)
        {
            const long q0 = ph + (long) ((b * 16 + j) * s16);
            bool hit = false;
            for (long dd = -tol; dd <= tol && ! hit; dd += step)   // same timing tolerance as the beat test
            {
                const long q = q0 + dd;
                const double lv = rmsRange (p.click, q, q + w);
                hit = lv > 0.18 * c16pk && lv > 1.5 * rmsRange (p.click, q - w, q);
            }
            h += hit;
        }
        d.hits16.push_back (h);
    }
    return d;
}

// K full kick, k thin kick, b broken kick (2 full kicks, shapes only), . no kick, s drums silent
std::string barClasses (const BeatData& d, bool withBroken = false)
{
    std::string cls;
    std::vector<double> all (d.barAll);
    const double med = percentile (all, 0.5);
    for (int b = 0; b < d.bars; ++b)
    {
        int full = 0, any = 0;
        for (int j = 0; j < 4; ++j)
        {
            const int c = d.codes[(size_t) (b * 4 + j)];
            full += c == 2;
            any += c >= 1;
        }
        const int h = d.hits16[(size_t) b];
        char ch = '.';
        if (full >= 3) ch = 'K';
        else if (any == 4 && h >= 3 && h <= 5) ch = 'k';
        else if (withBroken && full == 2 && h <= 4) ch = 'b';
        else if ((h == 0 && d.barLow[(size_t) b] < -18.0f) || d.barAll[(size_t) b] < med - 12.0) ch = 's';
        cls += ch;
    }
    return cls;
}
} // namespace

Analysis analyseTrack (const std::vector<float>& mono, double sr, double knownBpm)
{
    Analysis A;
    if (mono.size() < (size_t) (sr * 4.0)) { A.error = "Too short to learn - it needs at least a few bars"; return A; }
    const Prepared p = prepare (mono, sr);
    const Grid g = findGrid (p, knownBpm);
    const BeatData d = beats (p, g);
    if (d.bars < 2) { A.error = "Couldn't find enough bars"; return A; }
    A.bpm = g.bpm;
    A.firstBeatSec = g.phaseSec;
    A.bars = d.bars;
    A.beatCodes = d.codes;
    A.barLowDb = d.barLow;
    A.hits16 = d.hits16;
    A.kickMap = barClasses (d);
    const std::string& cls = A.kickMap;
    int nK = 0;
    for (char c : cls) nK += c == 'K';
    if (nK == 0) { A.error = "No kicks found - is this the full track?"; }

    // ---- runs of full-kick bars and everything else
    struct Run { bool kick; int a, b; };
    std::vector<Run> runs;
    for (int i = 0; i < d.bars; ++i)
    {
        const bool k = cls[(size_t) i] == 'K';
        if (! runs.empty() && runs.back().kick == k) runs.back().b = i + 1;
        else runs.push_back ({ k, i, i + 1 });
    }
    std::vector<double> kickLows;
    for (int i = 0; i < d.bars; ++i) if (cls[(size_t) i] == 'K') kickLows.push_back (d.barLow[(size_t) i]);
    const double lowRef = percentile (kickLows, 0.5);
    auto runLow = [&] (int a, int b)
    {
        std::vector<double> v;
        for (int j = a; j < b; ++j) v.push_back (d.barLow[(size_t) j]);
        return percentile (v, 0.5);
    };
    // fake drops: short (under 4 bars) or under 8 bars and clearly lighter than the real drops, between two breaks
    for (bool changed = true; changed;)
    {
        changed = false;
        for (size_t i = 1; i + 1 < runs.size(); ++i)
        {
            const Run& r = runs[i];
            if (! r.kick || runs[i - 1].kick || runs[i + 1].kick) continue;
            const int L = r.b - r.a;
            const bool lighter = runLow (r.a, r.b) <= lowRef - 1.5;
            if (! (L < 4 || (L < 8 && lighter))) continue;
            auto big = [&] (const Run& x)
            {
                if (x.b - x.a >= 4) return true;
                for (int j = x.a; j < x.b; ++j) if (cls[(size_t) j] == 'k') return true;
                return false;
            };
            if (L >= 4 || big (runs[i - 1]) || big (runs[i + 1]))
            {
                runs[i - 1].b = runs[i + 1].b;
                runs.erase (runs.begin() + (long) i, runs.begin() + (long) i + 2);
                changed = true;
                break;
            }
        }
    }
    // phrase rule: a long break starting on the last bar of an 8-bar drop phrase gives that bar back as a small mini
    std::vector<Run> fixed;
    for (size_t i = 0; i < runs.size(); ++i)
    {
        const Run r = runs[i];
        if (! r.kick && i > 0 && i + 1 < runs.size() && r.b - r.a > 3 && ! fixed.empty() && fixed.back().kick && (r.a - fixed.back().a) % 8 == 7)
        {
            fixed.push_back ({ false, r.a, r.a + 1 });
            fixed.push_back ({ false, r.a + 1, r.b });
            continue;
        }
        fixed.push_back (r);
    }
    for (size_t i = 0; i < fixed.size(); ++i)
    {
        const Run& r = fixed[i];
        BoxType t;
        if (r.kick) t = BoxType::Drop;
        else if (i == 0) t = BoxType::IntroHalf;
        else if (i + 1 == fixed.size()) t = BoxType::Outro;
        else t = breakTypeForLength (r.b - r.a);
        A.boxes.push_back ({ t, r.a, r.b - r.a });
    }
    A.ok = A.error.empty();
    if (A.ok && A.bpm > 0)
    {
        // the key, from the bars with a full kick (the drops: where the bass plays)
        const double barSec = 240.0 / A.bpm;
        std::vector<std::pair<double, double>> ranges;
        for (int b = 0; b < (int) A.kickMap.size(); ++b)
            if (A.kickMap[(size_t) b] == 'K') ranges.push_back ({ A.firstBeatSec + b * barSec, A.firstBeatSec + (b + 1) * barSec });
        if (ranges.empty()) ranges.push_back ({ 0.0, (double) mono.size() / sr });
        detectKey (mono, sr, ranges, A.key, A.scale);
        analyseParts (mono, sr, A);
    }
    return A;
}

void detectKey (const std::vector<float>& mono, double sr, const std::vector<std::pair<double, double>>& ranges, int& key, int& scale)
{
    key = -1;
    scale = 0;
    // down to about 5.5 kHz (enough for notes up to ~1 kHz), boxcar-averaged
    const int D = std::max (1, (int) (sr / 5500.0));
    const double fs = sr / D;
    std::vector<float> x (mono.size() / (size_t) D);
    for (size_t i = 0; i < x.size(); ++i)
    {
        double acc = 0.0;
        for (int k = 0; k < D; ++k) acc += mono[i * (size_t) D + (size_t) k];
        x[i] = (float) (acc / D);
    }
    const int N = 4096, hop = 2048;
    if ((int) x.size() < N) return;
    std::vector<double> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / (N - 1));
    constexpr int lo = 28, hi = 84;   // MIDI notes ~41 Hz .. ~1 kHz
    std::vector<double> coef;
    for (int m = lo; m <= hi; ++m) coef.push_back (2.0 * std::cos (2.0 * kPi * (440.0 * std::pow (2.0, (m - 69) / 12.0)) / fs));
    double bass[12] = {}, mid[12] = {};
    std::vector<double> frame ((size_t) N), mag (coef.size());
    int frames = 0;
    for (int start = 0; start + N <= (int) x.size() && frames < 2000; start += hop)
    {
        const double t = (start + N * 0.5) / fs;
        bool use = false;
        for (auto& r : ranges) if (t >= r.first && t < r.second) { use = true; break; }
        if (! use) continue;
        double energy = 0.0;
        for (int i = 0; i < N; ++i) { frame[(size_t) i] = x[(size_t) (start + i)] * win[(size_t) i]; energy += frame[(size_t) i] * frame[(size_t) i]; }
        if (energy < 1e-6) continue;
        double total = 0.0;
        for (size_t k = 0; k < coef.size(); ++k)
        {
            double s1 = 0.0, s2 = 0.0;
            for (int i = 0; i < N; ++i) { const double s0 = frame[(size_t) i] + coef[k] * s1 - s2; s2 = s1; s1 = s0; }
            mag[k] = std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - coef[k] * s1 * s2));
            total += mag[k];
        }
        if (total <= 0.0) continue;
        for (size_t k = 0; k < coef.size(); ++k)
        {
            const int m = lo + (int) k, pc = m % 12;
            const double w = mag[k] / total;
            if (m <= 55) bass[pc] += w;   // up to ~200 Hz: the bass
            if (m >= 56) mid[pc] += w;    // ~200 Hz and up: chords and stabs, clear of the kick and the bass
        }
        ++frames;
    }
    if (frames < 4) return;
    int best = 0;
    double bestScore = -1.0;
    for (int pc = 0; pc < 12; ++pc)
    {
        const double sc = bass[pc] + 0.25 * mid[pc] + 0.15 * bass[(pc + 7) % 12];
        if (sc > bestScore) { bestScore = sc; best = pc; }
    }
    // MIDI pitch class 0 = C
    key = best;
    const double minorThirds = mid[(best + 3) % 12] + 0.6 * mid[(best + 8) % 12] + 0.4 * mid[(best + 10) % 12];
    const double majorThirds = mid[(best + 4) % 12] + 0.6 * mid[(best + 9) % 12] + 0.4 * mid[(best + 11) % 12];
    scale = majorThirds > minorThirds * 1.2 ? 1 : 0;
}

Shape learnShape (const std::vector<float>& mono, double sr, double knownBpm, const std::string& name)
{
    Shape sh;
    sh.name = name;
    if (mono.size() < (size_t) (sr * 2.0)) return sh;
    const Prepared p = prepare (mono, sr);
    const Grid g = findGrid (p, knownBpm);
    const BeatData d = beats (p, g);
    const std::string cls = barClasses (d, true);
    for (int b = 0; b < d.bars; ++b)
    {
        char c = cls[(size_t) b];
        const int h = d.hits16[(size_t) b];
        if (c != 'K' && c != 'k' && c != 'b')
        {
            if (b >= d.bars - 2 && h >= 2) c = 'P';        // last two bars: broken pickups into the drop
            else if (h >= 6) c = 'R';                       // dense hits: a roll
            else if (h >= 4 && c != 's') c = 'F';           // a short fill
        }
        sh.bars += c;
    }
    // a fill only counts when it leads into something (a kick or a roll); otherwise it's breathe
    for (size_t b = 0; b < sh.bars.size(); ++b)
        if (sh.bars[b] == 'F' && (b + 1 >= sh.bars.size() || std::string ("KkbRP").find (sh.bars[b + 1]) == std::string::npos)) sh.bars[b] = '.';
    return sh;
}

void songFromAnalysis (Song& song, const Analysis& a)
{
    song.boxes.clear();
    song.bpm = a.bpm;
    song.bars = a.bars;
    song.kickMap = a.kickMap;
    song.kickBeats.clear();
    for (int c : a.beatCodes) song.kickBeats += (char) ('0' + std::clamp (c, 0, 2));
    for (auto& g : a.boxes)
    {
        Box b;
        b.uid = song.nextUid++;
        b.type = g.type;
        b.start = g.start;
        b.len = g.len;
        initSeed (b, mix32 ((uint32_t) g.start * 2246822519u + 1u, (uint32_t) g.len));
        song.boxes.push_back (b);
    }
    normalise (song);
    addMixCheck (song);   // 8 bars past the end of the track: every drop lane at once, for balancing
    if (a.key >= 0) { song.key = a.key; song.scale = a.scale; song.keyDetected = true; }
    applyKey (song);
    applyLearnedParts (song, a);
}

void applyLearnedParts (Song& song, const Analysis& a)
{
    if (a.parts.empty()) return;
    const int nb = (int) a.parts.size();
    auto uidOf = [&] (Role r) { for (auto& l : song.dropLanes) if (l.role == r && l.enabled) return l.uid; return -1; };
    const int uClap = uidOf (Role::Clap), uSnare = uidOf (Role::Snare), uOpen = uidOf (Role::OpenHat), uHat = uidOf (Role::ClosedHat);
    const int uSr = uidOf (Role::ScreechRiser), uAcid = uidOf (Role::Acid);
    auto median = [] (std::vector<double> v) { if (v.empty()) return 0.0; std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; };
    // the track's drops as the reference
    std::vector<double> dSub, dClick, dHat, dTot, dPeak;
    for (int b = 0; b < nb && b < (int) a.kickMap.size(); ++b)
        if (a.kickMap[(size_t) b] == 'K')
        {
            const auto& P = a.parts[(size_t) b];
            dSub.push_back (P.sub); dClick.push_back (P.click); dHat.push_back (P.hat); dTot.push_back (P.total); dPeak.push_back (P.tonePeak);
        }
    const double refSub = median (dSub), refClick = median (dClick), refHat = median (dHat), refTot = median (dTot), refPeak = median (dPeak);

    // a fading tail of the last drop belongs to the outro (the low end filtered out over its last bars)
    for (int i = 1; i < (int) song.boxes.size(); ++i)
    {
        Box& o = song.boxes[(size_t) i];
        Box& d = song.boxes[(size_t) i - 1];
        if (o.type != BoxType::Outro || d.type != BoxType::Drop) continue;
        int fade = 0;
        for (int b = d.start + d.len - 1; b > d.start + 1 && b < nb; --b)
        {
            if (a.parts[(size_t) b].sub < refSub - 5.0) ++fade; else break;
        }
        if (fade > 0 && d.len - fade >= 2) { d.len -= fade; o.start -= fade; o.len += fade; }
    }

    for (int i = 0; i < (int) song.boxes.size(); ++i)
    {
        Box& b = song.boxes[(size_t) i];
        if (b.type == BoxType::MixCheck || b.type == BoxType::Empty) continue;
        const int s0 = b.start, s1 = std::min (b.start + b.len, nb);
        if (s1 <= s0) continue;
        auto avg = [&] (float Analysis::BarParts::*f) { double t = 0; for (int x = s0; x < s1; ++x) t += a.parts[(size_t) x].*f; return t / (s1 - s0); };
        if (b.type == BoxType::Drop || b.type == BoxType::IntroFull)
        {
            // clap / snare: muted where the track has no clap on 2 and 4
            if (avg (&Analysis::BarParts::clap) < 1.5) { if (uClap > 0) b.muted.insert (uClap); if (uSnare > 0) b.muted.insert (uSnare); }
            // open hat: ringing on the "&" -> IN, every off-beat; otherwise out
            if (uOpen > 0)
            {
                if (avg (&Analysis::BarParts::hatRing) > 2.0) { b.include.insert (uOpen); b.laneSets[uOpen].rate = 2; }
                else b.muted.insert (uOpen);
            }
            // closed hat: the steps that have a hat in most bars
            if (uHat > 0)
            {
                int mask = 0;
                for (int k = 0; k < 16; ++k)
                {
                    int n = 0;
                    for (int x = s0; x < s1; ++x) n += (a.parts[(size_t) x].hatMask >> k) & 1;
                    if (n * 2 >= s1 - s0) mask |= 1 << k;
                }
                int pop = 0, odd = 0;
                for (int k = 0; k < 16; ++k) { pop += (mask >> k) & 1; odd += (k % 2 == 1) ? ((mask >> k) & 1) : 0; }
                if (pop >= 11) b.set ("hatStd", 0);
                else if (mask == ((1 << 2) | (1 << 6) | (1 << 10) | (1 << 14))) b.set ("hatStd", 1);
                else if (odd == 0 && pop >= 6) b.laneSets[uHat].rate = 3;
            }
        }
        if (b.type == BoxType::SmallMini && uSr > 0)
        {
            // screech tension: a loud pitched peak in the mini's bar(s)
            double pk = -200;
            for (int x = s0; x < s1; ++x) pk = std::max (pk, (double) a.parts[(size_t) x].tonePeak);
            if (pk >= refPeak + 2.0) b.include.insert (1000 + uSr);
        }
        if ((b.type == BoxType::Mini || b.type == BoxType::Filler || b.type == BoxType::Full) && b.len >= 8 && uSr > 0)
        {
            // the fake drop: your kicks coming back inside the breakdown (a one-bar gap - the drop-out - stays inside),
            // the last such group before the drop; the screech lines up with it and the kicks stay
            int gStart = -1, gEnd = -1, runStart = -1, lastK = -1;
            for (int x = s0; x <= s1; ++x)
            {
                const bool k = x < s1 && x < (int) a.kickMap.size() && (a.kickMap[(size_t) x] == 'K' || a.kickMap[(size_t) x] == 'k');
                if (k) { if (runStart < 0) runStart = x; lastK = x; continue; }
                if (runStart >= 0 && (x - lastK > 1 || x == s1))
                {
                    if (lastK - runStart + 1 >= 4 && lastK <= s1 - 2) { gStart = runStart; gEnd = lastK; }
                    runStart = -1;
                }
            }
            if (gStart >= 0)
            {
                const int len = std::min (8, gEnd - gStart + 1);
                b.include.insert (1000 + uSr);
                b.set ("srAt", gStart - s0 + 1);
                b.set ("srLen", std::clamp ((len - 1) / 2, 0, 3));   // 4 -> 4 bars, 6 -> 6, 7-8 -> 8
                b.set ("srKicks", 1);                                  // your fake drop has kicks
                // the drop-out goes where your kicks stop inside the fake drop (none if they never stop)
                int gap = -1;
                for (int x = gStart; x <= gEnd; ++x) if (a.kickMap[(size_t) x] != 'K' && a.kickMap[(size_t) x] != 'k') { gap = x - gStart; break; }
                b.set ("srDrop", gap >= 0 ? gap + 1 : -1);
                continue;
            }
            // otherwise: a drop-out bar (the low end gone, a pitched screech) between pumping bars
            std::vector<double> subs, pks;
            for (int x = s0; x < s1; ++x) { subs.push_back (a.parts[(size_t) x].sub); pks.push_back (a.parts[(size_t) x].tonePeak); }
            const double subMed = median (subs), pkMed = median (pks);
            for (int c = s0 + 3; c < s1 - 2; ++c)
            {
                const auto& P = a.parts[(size_t) c];
                const double before = a.parts[(size_t) c - 1].sub, after = a.parts[(size_t) c + 1].sub;
                if (P.sub < std::min (before, after) - 10.0 && before > subMed + 3.0 && P.tonePeak >= pkMed)
                {
                    b.include.insert (1000 + uSr);
                    b.set ("srAt", (c - 3 - s0) + 1);   // the window starts 3 bars before the drop-out (stored +1)
                    b.set ("srKicks", 1);               // a learned track keeps whatever kicks it has there
                    break;
                }
            }
        }
        if (b.type == BoxType::Outro)
        {
            // the outro's type, from what fades and what stays
            int sound = 0, kick = 0, hats = 0, fade = -1;
            for (int x = s0; x < s1; ++x)
            {
                const auto& P = a.parts[(size_t) x];
                const int k = x - s0;
                if (P.total > refTot - 30.0) sound = k + 1;
                if (kick == k && P.click > refClick - 10.0) kick = k + 1;
                if (hats == k && P.hat > refHat - 12.0) hats = k + 1;
                if (fade < 0 && P.sub < refSub - 5.0) fade = k;
            }
            int style = 0;
            if (sound > 0)
            {
                if (kick >= sound - 1 && hats >= sound - 1) style = (fade >= 0 && fade < sound) ? 1 : 4;
                else if (kick < hats - 1) style = 3;
                else style = 2;
            }
            b.set ("oStyle", style);
            b.set ("oSound", sound);
            b.set ("oKick", kick);
            b.set ("oFade", fade + 1);
        }
    }
    // ---- what each bar plays (for replicating learned breakdowns) and where the vocals are
    {
        std::vector<double> dVoc;
        for (int b = 0; b < nb && b < (int) a.kickMap.size(); ++b) if (a.kickMap[(size_t) b] == 'K') dVoc.push_back (a.parts[(size_t) b].vocLevel);
        std::vector<bool> acidBar ((size_t) nb, false);
        for (auto& sec : a.acid) for (int x = sec.first; x <= sec.second && x < nb; ++x) acidBar[(size_t) x] = true;
        song.learned.assign ((size_t) nb, {});
        std::vector<bool> vocal ((size_t) nb, false);
        for (int b = 0; b < nb; ++b)
        {
            const auto& P = a.parts[(size_t) b];
            auto& L = song.learned[(size_t) b];
            int pop = 0;
            for (int k = 0; k < 16; ++k) pop += (P.snareMask >> k) & 1;
            L.snare = (uint16_t) (pop >= 6 ? P.snareMask : 0);              // rolls and builds (dense); scattered hits aren't reliable
            L.hat = (uint16_t) (P.hat > refHat - 10.0 ? P.hatMask : 0);
            L.open = P.hatRing > 2.0;
            bool fullKick = false;
            for (int j = 0; j < 4; ++j) { const size_t q = (size_t) (b * 4 + j); fullKick = fullKick || (q < a.beatCodes.size() && a.beatCodes[q] == 2); }
            L.gap = ! fullKick && P.sub < refSub - 12.0 && P.hat < refHat - 8.0;
            // the voice: clearly pitched, the pitch moving, the spectrum changing syllable by syllable
            const bool voice = P.f0conf >= 0.45f && P.vocFlux >= 0.68f && P.f0move >= 0.7f;
            // the gap rule: the drums pause and something voice-like fills the space
            const bool gapVoice = ! fullKick && P.sub < refSub - 12.0 && P.f0conf >= 0.38f && P.vocFlux >= 0.66f;
            vocal[(size_t) b] = (voice || gapVoice) && ! acidBar[(size_t) b];
        }
        // the bridge: in an intro, a vocal found near both ends carries on under the kicks in between
        for (auto& bx : song.boxes)
        {
            if (bx.type != BoxType::IntroHalf && bx.type != BoxType::IntroFull) continue;
            int first = -1, last = -1;
            for (int x = bx.start; x < bx.start + bx.len && x < nb; ++x) if (vocal[(size_t) x]) { if (first < 0) first = x; last = x; }
            if (first < 0 || last - first < 4) continue;
            if (first - bx.start <= 2) first = bx.start;
            for (int x = first; x <= last; ++x) vocal[(size_t) x] = true;
        }
        for (int b = 0; b < nb; ++b) song.learned[(size_t) b].vocal = vocal[(size_t) b];
        // the Vocal lane IN over each vocal section (from the bar it starts to the bar it ends)
        const int uVocal = uidOf (Role::Vocal);
        if (uVocal > 0)
            for (int b = 0; b < nb;)
            {
                if (! vocal[(size_t) b]) { ++b; continue; }
                int e = b;
                while (e + 1 < nb && vocal[(size_t) e + 1]) ++e;
                for (auto& bx : song.boxes)
                {
                    if (bx.type == BoxType::MixCheck || bx.type == BoxType::Empty) continue;
                    const int be = bx.start + bx.len - 1;
                    if (e < bx.start || b > be) continue;
                    const int key = isDropType (bx.type) ? uVocal : 1000 + uVocal;
                    bx.include.insert (key);   // the lane plays the learned vocal bars of this box
                }
                b = e + 1;
            }
    }
    // acid sections: the Acid lane IN where they play (from the bar they start, to the bar they end). The detector
    // loses the acid while it climbs out, so an acid that ends near a box edge with a breakdown next carries on 4 bars
    // into the breakdown and hands over to screech stabs there
    std::vector<std::pair<int, int>> secs = a.acid;
    for (auto& sec : secs)
        for (size_t bi = 0; bi + 1 < song.boxes.size(); ++bi)
        {
            const Box& bx = song.boxes[bi];
            const Box& nx = song.boxes[bi + 1];
            const int e = bx.start + bx.len - 1;
            if (sec.second >= bx.start && sec.second <= e && e - sec.second <= 4 && isBreak (nx.type) && nx.len >= 8) { sec.second = nx.start + 3; break; }
        }
    if (uAcid > 0)
        for (auto& sec : secs)
            for (auto& b : song.boxes)
            {
                if (b.type == BoxType::MixCheck || b.type == BoxType::Empty || b.type == BoxType::Outro) continue;
                const int e = b.start + b.len - 1;
                if (sec.second < b.start || sec.first > e) continue;
                const int key = isDropType (b.type) ? uAcid : 1000 + uAcid;
                b.include.insert (key);
                if (sec.first > b.start) b.laneSets[key].entry = sec.first - b.start + 1;
                if (sec.second < e)
                {
                    b.set ("acidLen", sec.second - b.start + 1);
                    if (isBreak (b.type) && e - sec.second >= 3) b.set ("acidEnds", 1);   // screech stabs take over
                }
            }
}
// ---------------------------------------------------------------- learn the parts
static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * kPi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

static double rmsDb (const std::vector<float>& y, double sr, double a, double b)
{
    const long n = (long) y.size();
    long i0 = std::max (0L, (long) (a * sr)), i1 = std::min (n, (long) (b * sr));
    if (i1 <= i0) return -120.0;
    double acc = 0.0;
    for (long i = i0; i < i1; ++i) acc += (double) y[(size_t) i] * y[(size_t) i];
    return 10.0 * std::log10 (acc / (double) (i1 - i0) + 1e-18);
}

void analyseParts (const std::vector<float>& mono, double sr, Analysis& A)
{
    A.parts.assign ((size_t) A.bars, {});
    A.acid.clear();
    if (A.bars <= 0 || A.bpm <= 0) return;
    const double st = 60.0 / A.bpm / 4.0, t0 = A.firstBeatSec;
    const auto sub = filt (mono, sr, 30, 90), clap = filt (mono, sr, 800, 3500), noise = filt (mono, sr, 3500, 8000);
    const auto hat = filt (mono, sr, 8000, 15000), click = filt (mono, sr, 2000, 5000), mid = filt (mono, sr, 400, 2500);
    const auto hp = filt (mono, sr, 120, 0);
    const auto voc = filt (mono, sr, 300, 3400);
    std::vector<double> win4 (4096);
    for (int i = 0; i < 4096; ++i) win4[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / 4095);
    const int N = 2048, NH = 4096;
    std::vector<double> win ((size_t) N), winH ((size_t) NH);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / (N - 1));
    for (int i = 0; i < NH; ++i) winH[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / (NH - 1));
    auto spectrum = [&] (const std::vector<float>& y, double t, int n, const std::vector<double>& w)
    {
        std::vector<std::complex<double>> a ((size_t) n);
        const long i0 = (long) (t * sr);
        for (int i = 0; i < n; ++i)
        {
            const long k = i0 + i;
            a[(size_t) i] = k >= 0 && k < (long) y.size() ? y[(size_t) k] * w[(size_t) i] : 0.0;
        }
        fft (a);
        std::vector<double> mag ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) mag[(size_t) i] = std::abs (a[(size_t) i]) + 1e-9;
        return mag;
    };
    const double dfN = sr / N, dfH = sr / NH;
    for (int bar = 0; bar < A.bars; ++bar)
    {
        auto& P = A.parts[(size_t) bar];
        const double tb = t0 + bar * 16 * st;
        if (tb + 16 * st > (double) mono.size() / sr) break;
        P.sub = (float) rmsDb (sub, sr, tb, tb + 16 * st);
        P.hat = (float) rmsDb (hat, sr, tb, tb + 16 * st);
        P.total = (float) rmsDb (mono, sr, tb, tb + 16 * st);
        double c24 = 0, c13 = 0, n24 = 0, n13 = 0, clk = 0;
        for (int beat = 0; beat < 4; ++beat)
        {
            const double t = tb + beat * 4 * st;
            const double tc = rmsDb (clap, sr, t + 0.025, t + 0.11), tn = rmsDb (noise, sr, t + 0.025, t + 0.11);
            if (beat % 2 == 1) { c24 += tc; n24 += tn; } else { c13 += tc; n13 += tn; }
            clk += rmsDb (click, sr, t, t + 0.015);
        }
        P.clap = (float) std::max ((c24 - c13) / 2.0, (n24 - n13) / 2.0);
        P.click = (float) (clk / 4.0);
        double ringAnd = 0, ringRest = 0, sOn = 0, sAnd = 0, sEA = 0;
        std::vector<double> hatOn (16), hatRise (16);
        std::vector<double> midRms (16);
        for (int k = 0; k < 16; ++k)
        {
            const double t = tb + k * st;
            hatOn[(size_t) k] = rmsDb (hat, sr, t, t + 0.012);
            hatRise[(size_t) k] = hatOn[(size_t) k] - rmsDb (hat, sr, t - 0.012, t);
            const double ring = rmsDb (hat, sr, t + 0.06, t + 0.085) - hatOn[(size_t) k];
            if (k % 4 == 2) ringAnd += ring / 4.0; else ringRest += ring / 12.0;
            const double sm = rmsDb (sub, sr, t + 0.02, t + 0.07);
            if (k % 4 == 0) sOn += sm / 4.0; else if (k % 4 == 2) sAnd += sm / 4.0; else sEA += sm / 8.0;
            midRms[(size_t) k] = std::pow (10.0, rmsDb (mid, sr, t, t + st * 0.5) / 20.0);
        }
        P.hatRing = (float) (ringAnd - ringRest);
        P.subOn = (float) sOn; P.subAnd = (float) sAnd; P.subEA = (float) sEA;
        std::vector<double> sortedOn (hatOn);
        std::sort (sortedOn.begin(), sortedOn.end());
        const double med = sortedOn[8];
        for (int k = 0; k < 16; ++k) if (hatRise[(size_t) k] > 1.0 && hatOn[(size_t) k] > med - 1.0) P.hatMask |= 1 << k;
        {
            double mean = 0, var = 0;
            for (double v : midRms) mean += v / 16.0;
            for (double v : midRms) var += (v - mean) * (v - mean) / 16.0;
            P.gate16 = (float) (mean > 0 ? std::sqrt (var) / mean : 1.0);
        }
        // pitched peak and the 200-3000 Hz centre, at every 16th
        double pk = 0, tn = 0, cen = 0;
        for (int k = 0; k < 16; ++k)
        {
            const auto mag = spectrum (mono, tb + k * st, N, win);
            const int lo = (int) (400 / dfN), hi = (int) (5000 / dfN);
            std::vector<double> band (mag.begin() + lo, mag.begin() + hi);
            const auto mx = std::max_element (band.begin(), band.end());
            std::vector<double> srt (band);
            std::nth_element (srt.begin(), srt.begin() + (long) srt.size() / 2, srt.end());
            pk += 20.0 * std::log10 (*mx) / 16.0;
            tn += *mx / (srt[srt.size() / 2] + 1e-9) / 16.0;
            double num = 0, den = 0;
            for (int i = (int) (200 / dfN); i < (int) (3000 / dfN); ++i) { num += mag[(size_t) i] * i * dfN; den += mag[(size_t) i]; }
            cen += num / (den + 1e-9) / 16.0;
        }
        P.tonePeak = (float) pk; P.tone = (float) tn; P.centroid = (float) cen;
        // between the kicks: bass-register notes (harmonic sum) and the sawtooth harmonic ladder
        int prevNote = -1, changes = 0;
        double lad = 0; int ladN = 0;
        for (int k = 0; k < 16; ++k)
        {
            if (k % 4 == 0) continue;
            const double t = tb + k * st + 0.005;
            const auto full = spectrum (mono, t, NH, winH);
            const auto hps = spectrum (hp, t, NH, winH);
            auto lg = [&] (const std::vector<double>& m, double f)
            {
                const double x = f / dfH;
                const int i = (int) x;
                if (i + 1 >= (int) m.size()) return std::log (1e-9);
                const double fr = x - i;
                return std::log (m[(size_t) i]) * (1 - fr) + std::log (m[(size_t) i + 1]) * fr;
            };
            double best = -1e9, bestF = 0;
            for (double f = 45; f < 400; f += 0.5)
            {
                double sc = 0;
                for (int h = 1; h <= 6; ++h) sc += lg (full, f * h);
                if (sc > best) { best = sc; bestF = f; }
            }
            const int note = (int) std::lround (69 + 12 * std::log2 (bestF / 440.0));
            if (prevNote >= 0 && note != prevNote) ++changes;
            prevNote = note;
            double bl = -1e9;
            for (double f = 70; f < 700; f += 2.0)
            {
                double hs = 0, gs = 0;
                for (int h = 1; h <= 8; ++h) { hs += lg (hps, f * h); gs += lg (hps, f * (h + 0.5)); }
                bl = std::max (bl, (hs - gs) / 8.0);
            }
            lad += bl; ++ladN;
        }
        P.noteChanges = changes;
        P.ladder = (float) (ladN > 0 ? lad / ladN : 0.0);
        // snare / clap: a noisy burst rising in both the 1.5-5 kHz and 3.5-8 kHz bands (stronger on kick beats, where the click is)
        for (int k = 0; k < 16; ++k)
        {
            const double t = tb + k * st;
            const double cr = rmsDb (click, sr, t, t + 0.02) - rmsDb (click, sr, t - 0.02, t);
            const double nr = rmsDb (noise, sr, t, t + 0.02) - rmsDb (noise, sr, t - 0.02, t);
            const double nl = rmsDb (noise, sr, t, t + 0.04);
            const bool kickBeat = k % 4 == 0 && (size_t) (bar * 4 + k / 4) < A.beatCodes.size() && A.beatCodes[(size_t) (bar * 4 + k / 4)] == 2;
            if (cr >= 3.0 && nr >= (kickBeat ? 6.0 : 4.0) && nl > P.total - 18.0) P.snareMask |= 1 << k;
        }
        // sweeps: the pitched peak climbing through the bar
        {
            std::vector<double> semis;
            for (int k = 0; k < 16; ++k)
            {
                const auto mag = spectrum (mono, tb + k * st, N, win);
                const int lo = (int) (400 / dfN), hi = (int) (5000 / dfN);
                int best = lo;
                for (int i = lo; i < hi; ++i) if (mag[(size_t) i] > mag[(size_t) best]) best = i;
                semis.push_back (12.0 * std::log2 (best * dfN / 440.0));
            }
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            for (int k = 0; k < 16; ++k) { sx += k; sy += semis[(size_t) k]; sxx += k * k; sxy += k * semis[(size_t) k]; }
            P.riseTrend = (float) ((16 * sxy - sx * sy) / (16 * sxx - sx * sx) * 16.0);
        }
        // the voice: pitch clarity (autocorrelation), pitch movement and spectral change in 300-3400 Hz
        {
            P.vocLevel = (float) rmsDb (voc, sr, tb, tb + 16 * st);
            const int F = 4096, hopV = 2048;
            const long s0 = (long) (tb * sr), s1 = (long) ((tb + 16 * st) * sr);
            double conf = 0, flux = 0; int nf = 0, nflux = 0;
            std::vector<double> f0s, prev;
            for (long i = s0; i + F < s1 && i + F < (long) voc.size(); i += hopV)
            {
                std::vector<std::complex<double>> a ((size_t) (2 * F));
                for (int j = 0; j < F; ++j) a[(size_t) j] = voc[(size_t) (i + j)] * win4[(size_t) j];
                fft (a);
                std::vector<double> mag ((size_t) F);
                for (int j = 0; j < F; ++j) mag[(size_t) j] = std::abs (a[(size_t) j]);
                for (auto& z : a) z = std::norm (z);
                // inverse FFT by conjugation: the autocorrelation
                for (auto& z : a) z = std::conj (z);
                fft (a);
                const double r0 = a[0].real() + 1e-12;
                const int lo = (int) (sr / 600), hi = (int) (sr / 80);
                int bj = lo;
                for (int j = lo; j < hi; ++j) if (a[(size_t) j].real() > a[(size_t) bj].real()) bj = j;
                conf += a[(size_t) bj].real() / r0;
                if (a[(size_t) bj].real() / r0 > 0.5) f0s.push_back (12.0 * std::log2 (sr / bj / 440.0));
                ++nf;
                // spectral change in 300-3400 Hz (the frame spectrum at 2F points: bins of sr / 2F)
                const int b0 = (int) (300.0 * 2 * F / sr), b1 = (int) (3400.0 * 2 * F / sr);
                std::vector<double> sp ((size_t) (b1 - b0));
                double tot = 1e-12;
                for (int j = b0; j < b1 && j < F; ++j) { sp[(size_t) (j - b0)] = mag[(size_t) j]; tot += mag[(size_t) j]; }
                for (auto& v : sp) v /= tot;
                if (! prev.empty()) { double d = 0; for (size_t j = 0; j < sp.size(); ++j) d += std::abs (sp[j] - prev[j]); flux += d; ++nflux; }
                prev = sp;
            }
            P.f0conf = (float) (nf > 0 ? conf / nf : 0);
            P.vocFlux = (float) (nflux > 0 ? flux / nflux : 0);
            double mv = 0;
            for (size_t j = 1; j < f0s.size(); ++j) mv += std::abs (f0s[j] - f0s[j - 1]);
            P.f0move = (float) (f0s.size() > 3 ? mv / (double) (f0s.size() - 1) : 0.0);
        }
    }
    // acid sections: compared with this track's own drops (the median of the full-kick bars), a bar is acid-like when
    // its 16ths are filled in, its bass-register notes keep changing and it has a sawtooth harmonic ladder;
    // smoothed over 7 bars, runs of 20+ bars
    std::vector<double> g, l, c;
    for (int b = 0; b < A.bars && b < (int) A.kickMap.size(); ++b)
        if (A.kickMap[(size_t) b] == 'K') { g.push_back (A.parts[(size_t) b].gate16); l.push_back (A.parts[(size_t) b].ladder); c.push_back (A.parts[(size_t) b].noteChanges); }
    auto median = [] (std::vector<double> v, double def) { if (v.empty()) return def; std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; };
    const double gMed = median (g, 0.6), lMed = median (l, 1.09), cMed = median (c, 2.0);
    std::vector<double> score ((size_t) A.bars, 0.0);
    for (int b = 0; b < A.bars; ++b)
    {
        const auto& P = A.parts[(size_t) b];
        if (P.centroid > 1550.0 || P.total < -60.0) continue;
        score[(size_t) b] = (P.gate16 < gMed - 0.2 ? 1 : 0) + (P.noteChanges >= cMed + 2.5 ? 1 : 0) + (P.ladder >= lMed + 0.1 ? 1 : 0);
    }
    std::vector<int> on;
    for (int b = 0; b < A.bars; ++b)
    {
        double acc = 0; int n = 0;
        for (int d = -3; d <= 3; ++d) if (b + d >= 0 && b + d < A.bars) { acc += score[(size_t) (b + d)]; ++n; }
        if (n > 0 && acc / n >= 2.0) on.push_back (b);
    }
    for (size_t i = 0; i < on.size();)
    {
        size_t j = i;
        while (j + 1 < on.size() && on[j + 1] - on[j] <= 4) ++j;
        if (on[j] - on[i] + 1 >= 20) A.acid.push_back ({ on[i], on[j] });
        i = j + 1;
    }
}

} // namespace bb

