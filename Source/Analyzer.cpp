// Breakdown Builder (WOLLER) - track analysis.
#include "Analyzer.h"
#include <cmath>
#include <numeric>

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
}
} // namespace bb
