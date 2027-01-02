// Breakdown Builder (WOLLER) - track analysis.
#include "Analyzer.h"
#include <cmath>
#include <numeric>
#include <complex>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <set>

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

void transcribeHits (const std::vector<float>& mono, double sr, Analysis& A);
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
        transcribeHits (mono, sr, A);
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
    song.topBeats.clear();
    for (bool t : a.topKick) song.topBeats += t ? '1' : '0';
    song.bassBars.clear();
    for (int m : a.bassBar) song.bassBars += (char) ('0' + std::clamp (m, 0, 7));
    song.unsureBars.clear();
    for (int m : a.unsure) song.unsureBars += (char) ('0' + std::clamp (m, 0, 7));
    // lining up with the file: bar 1 sits at the file's first beat; the noise before the first kick is the lead-in
    song.fileLeadSec = a.firstBeatSec;
    song.leadInBeats = a.firstBeatSec * a.bpm / 60.0;
    song.firstSoundSec = a.firstSoundSec;
    song.firstKickSec = a.firstKickSec;
    song.noiseFromBeat = song.noiseToBeat = -1;
    if (a.noiseFromSec >= 0 && a.firstKickSec > a.noiseFromSec)
    {
        song.noiseFromBeat = std::max (0.0, (a.noiseFromSec - a.firstBeatSec) * a.bpm / 60.0);
        song.noiseToBeat = (a.firstKickSec - a.firstBeatSec) * a.bpm / 60.0;
    }
    song.tailBeats = std::max (0.0, a.tailSec * a.bpm / 60.0);
    song.kickTopLayer = a.kickTopLayer;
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
            // open hat: heard on the e, the & or the a of every beat -> IN, once a beat on that step; otherwise out
            std::array<int, 4> stepVotes {};
            for (int x = s0; x < s1; ++x) { const auto& P = a.parts[(size_t) x]; if (P.openStep > 0) ++stepVotes[(size_t) P.openStep]; }
            const int ohStep = (int) (std::max_element (stepVotes.begin(), stepVotes.end()) - stepVotes.begin());
            const bool heardStep = stepVotes[(size_t) ohStep] * 2 >= s1 - s0;
            int stackVotes = 0;
            for (int x = s0; x < s1; ++x) { const auto& P = a.parts[(size_t) x]; stackVotes += P.stackStep == 2 && P.openStep <= 0; }
            const bool stacked = ! heardStep && stackVotes * 2 >= s1 - s0;
            if (uOpen > 0)
            {
                if (heardStep || stacked || avg (&Analysis::BarParts::hatRing) > 2.0)
                {
                    b.include.insert (uOpen); b.laneSets[uOpen].rate = 2;
                    if (stacked) b.set ("ohStack", 1);   // the closed hat keeps the & too (both play)
                    if (heardStep && ohStep != 2) b.set ("ohStep", ohStep);
                }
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
                const int ea = 0xCCCC;   // the & and the a of every beat (the open hat on the e)
                if (heardStep && ohStep == 1 && (mask & ea) == ea && (mask & 0x2222) == 0) b.set ("hatStd", 2);
                else if (pop >= 11) b.set ("hatStd", 0);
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
        // a stacked open hat, steadied over each 8-bar phrase the same way (only where no choked open hat was heard)
        std::vector<int> sstep ((size_t) nb, -1);
        for (int b = 0; b < nb; ++b) sstep[(size_t) b] = a.parts[(size_t) b].stackStep;
        // the open hat's step, steadied over each 8-bar phrase: a bar that couldn't tell (the hats blur for a bar) but
        // has a hat on that step in most beats follows what the rest of its phrase heard
        std::vector<int> ostep ((size_t) nb, -1);
        for (int b = 0; b < nb; ++b) ostep[(size_t) b] = a.parts[(size_t) b].openStep;
        for (int ph = 0; ph < nb; ph += 8)
        {
            std::array<int, 4> votes {};
            int decided = 0;
            for (int b = ph; b < std::min (nb, ph + 8); ++b) if (a.parts[(size_t) b].openStep > 0) { ++votes[(size_t) a.parts[(size_t) b].openStep]; ++decided; }
            const int q = (int) (std::max_element (votes.begin(), votes.end()) - votes.begin());
            if (decided < 3 || votes[(size_t) q] * 4 < decided * 3) continue;
            for (int b = ph; b < std::min (nb, ph + 8); ++b)
            {
                const auto& P = a.parts[(size_t) b];
                if (P.openStep > 0) continue;
                int hits = 0;
                for (int k = q; k < 16; k += 4) hits += (P.hatMask >> k) & 1;
                if (hits >= 3) ostep[(size_t) b] = q;
            }
        }
        for (int ph = 0; ph < nb; ph += 8)
        {
            std::array<int, 4> votes {};
            int decided = 0;
            for (int b = ph; b < std::min (nb, ph + 8); ++b) if (sstep[(size_t) b] > 0) { ++votes[(size_t) sstep[(size_t) b]]; ++decided; }
            const int q = (int) (std::max_element (votes.begin(), votes.end()) - votes.begin());
            if (decided < 3 || votes[(size_t) q] * 4 < decided * 3) continue;
            for (int b = ph; b < std::min (nb, ph + 8); ++b)
            {
                if (sstep[(size_t) b] > 0 || ostep[(size_t) b] > 0) continue;
                int hits = 0;
                for (int k = q; k < 16; k += 4) hits += (a.parts[(size_t) b].hatMask >> k) & 1;
                if (hits >= 3) sstep[(size_t) b] = q;
            }
        }
        std::vector<bool> vocal ((size_t) nb, false);
        for (int b = 0; b < nb; ++b)
        {
            const auto& P = a.parts[(size_t) b];
            auto& L = song.learned[(size_t) b];
            int pop = 0;
            for (int k = 0; k < 16; ++k) pop += (P.snareMask >> k) & 1;
            L.snare = (uint16_t) (pop >= 6 && b < (int) a.snareSure.size() && a.snareSure[(size_t) b] ? P.snareMask : 0);              // rolls and builds (dense); scattered hits aren't reliable
            L.hat = (uint16_t) (P.hat > refHat - 10.0 ? P.hatMask : 0);
            L.stacked = ostep[(size_t) b] <= 0 && sstep[(size_t) b] > 0;
            if (L.stacked)
            {
                // an open hat stacked on the closed hat: both play that step
                L.open = true;
                L.openStep = (uint8_t) sstep[(size_t) b];
            }
            else
            {
                L.open = ostep[(size_t) b] > 0 || P.hatRing > 2.0;
                L.openStep = (uint8_t) (ostep[(size_t) b] > 0 ? ostep[(size_t) b] : 2);
                if (L.open) L.hat = (uint16_t) (L.hat & ~(0x1111 << L.openStep));
            }   // the open hat's step is the open hat's, not a closed hat's
            bool fullKick = false;
            for (int j = 0; j < 4; ++j) { const size_t q = (size_t) (b * 4 + j); fullKick = fullKick || (q < a.beatCodes.size() && a.beatCodes[q] == 2); }
            int tops = 0;
            for (int j = 0; j < 4; ++j) { const size_t q = (size_t) (b * 4 + j); tops += q < a.topKick.size() && a.topKick[q]; }
            L.gap = ! fullKick && tops < 2 && P.sub < refSub - 12.0 && P.hat < refHat - 8.0;   // top kicks playing: not a pause
            // quiet low kicks: a low hit on every beat, clearly louder on the beat than between them
            {
                int ones = 0;
                for (int j = 0; j < 4; ++j) { const size_t q = (size_t) (b * 4 + j); ones += q < a.beatCodes.size() && a.beatCodes[q] == 1; }   // all thin (a full one: the kick is leaving)
                L.thin = b < (int) a.kickMap.size() && (a.kickMap[(size_t) b] == '.' || a.kickMap[(size_t) b] == 's') && ones == 4 && P.subOn >= P.subAnd + 3.0f && P.subOn >= P.subEA + 3.0f;
            }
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
    if (song.kickTopLayer)
        for (auto& b : song.boxes) if (isDropType (b.type) && b.type != BoxType::MixCheck) b.set ("kickTop", 1);   // layer the top in the drops
    // the bass lanes IN in the breakdowns and intros where bass was heard
    for (auto& b : song.boxes)
    {
        if (! isBreak (b.type)) continue;
        bool heard = false;
        for (int x = b.start; x < b.start + b.len && x < (int) song.bassBars.size(); ++x) heard = heard || song.bassBars[(size_t) x] > '0';
        if (! heard) continue;
        for (auto& dl : song.dropLanes)
            if (isBassRole (dl.role)) { b.include.insert (1000 + dl.uid); b.notIncluded.erase (1000 + dl.uid); }
    }
    // a low-passed stretch opening up: 4+ bars with almost no top end (30 dB under the drops), then the top end
    // climbing back 15 dB+ over a bar or two (a low-pass filter opening)
    song.filterOpens.clear();
    {
        std::vector<double> hv;
        for (int b = 0; b < a.bars && b < (int) a.parts.size(); ++b) if (a.kickMap[(size_t) b] == 'K') hv.push_back (a.parts[(size_t) b].hat);
        const double refH = hv.size() >= 4 ? percentile (hv, 0.5) : 0.0;
        for (int b = 0; ! hv.empty() && b < a.bars && b < (int) a.parts.size();)
        {
            if (a.parts[(size_t) b].hat > refH - 30.0) { ++b; continue; }
            int e = b;
            while (e + 1 < a.bars && a.parts[(size_t) e + 1].hat <= refH - 30.0) ++e;
            int open = -1;
            for (int k = e + 1; k <= e + 2 && k < a.bars; ++k) if (a.parts[(size_t) k].hat >= a.parts[(size_t) e].hat + 15.0f) { open = k; break; }
            if (e - b + 1 >= 4 && open > 0) song.filterOpens.push_back ({ b, open });
            b = e + 1;
        }
    }
    // ---- single hits for replicating breakdowns: claps, snares, toms, hardcore stabs (and the risers' bars)
    song.learnedHits.clear();
    for (auto& h : a.hits)
    {
        Song::LearnedHit x;
        x.part = (uint8_t) h.part; x.beat = (float) h.beat; x.vel = (uint8_t) std::clamp (h.vel, 1, 127); x.len = (float) h.len; x.note = (uint8_t) std::clamp (h.note, 0, 127);
        song.learnedHits.push_back (x);
    }
    for (auto& r : a.risers)
        for (int x = r.first; x <= r.second && x < (int) song.learned.size(); ++x) song.learned[(size_t) x].riser = true;
    if (const int uStab = uidOf (Role::HardcoreStab); uStab > 0)
        for (auto& b : song.boxes)
        {
            if (! isBreak (b.type)) continue;
            bool heard = false;
            for (auto& h : a.hits) if (h.part == Song::HitStab && h.beat >= b.start * 4.0 - 1e-3 && h.beat < (b.start + b.len) * 4.0 - 1e-3) { heard = true; break; }
            if (! heard) continue;
            b.include.insert (1000 + uStab);
            b.notIncluded.erase (1000 + uStab);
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
    // ---- the screech riser's notes, where the screech is known to play: a learned Screech Riser window, and where
    // the screech takes over from the acid. Exact pitches (a climbing screech runs through every semitone)
    const int uSr2 = uidOf (Role::ScreechRiser);
    const int steps = (int) a.scrPitch.size();
    if (uSr2 > 0 && steps > 0 && a.scrProm.size() == (size_t) steps && a.scrLvl.size() == (size_t) steps)
        for (auto& b : song.boxes)
        {
            if (! isBreak (b.type)) continue;
            int r0 = -1, r1 = -1;
            if (b.geti ("acidEnds") == 1 && b.geti ("acidLen") > 0) { r0 = b.start + b.geti ("acidLen"); r1 = b.start + b.len; }
            else if (b.include.count (1000 + uSr2) && b.geti ("srAt") > 0)
            {
                r0 = b.start + b.geti ("srAt") - 1;
                r1 = std::min (b.start + b.len, r0 + 2 + 2 * std::clamp (b.geti ("srLen"), 0, 3));
            }
            r1 = std::min (r1, steps / 16);
            if (r0 < 0 || r1 - r0 < 2) continue;
            std::vector<double> lv;
            for (int s = r0 * 16; s < r1 * 16; ++s) lv.push_back (a.scrLvl[(size_t) s]);
            const double ref = percentile (lv, 0.9);
            const double promMin = 1.0, lvlMin = 8.0;   // clearly enough pitched, near the screech's level
            std::vector<int> p ((size_t) (r1 - r0) * 16, -1);
            for (int s = r0 * 16; s < r1 * 16; ++s)
                if (a.scrPitch[(size_t) s] >= 0 && a.scrProm[(size_t) s] >= promMin && a.scrLvl[(size_t) s] >= ref - lvlMin
                    && ! (s / 16 < (int) song.learned.size() && song.learned[(size_t) (s / 16)].vocal))   // a vocal there: not the screech
                    p[(size_t) (s - r0 * 16)] = a.scrPitch[(size_t) s];
            // octave slips: a note an octave off its neighbour takes the neighbour's octave
            for (size_t s = 1; s < p.size(); ++s)
            {
                if (p[s] < 0) continue;
                const int nbp = p[s - 1] >= 0 ? p[s - 1] : (s + 1 < p.size() ? p[s + 1] : -1);
                if (nbp >= 0 && std::abs (p[s] - nbp - 12) <= 1) p[s] -= 12;
                else if (nbp >= 0 && std::abs (nbp - p[s] - 12) <= 1) p[s] += 12;
            }
            // a lone note far from both neighbours (more than 7 semitones) is something else
            {
                auto q = p;
                for (size_t s = 0; s < p.size(); ++s)
                {
                    if (p[s] < 0) continue;
                    int l = -1, r = -1;
                    for (size_t k = s; k-- > 0;) if (p[k] >= 0) { l = p[k]; break; }
                    for (size_t k = s + 1; k < p.size(); ++k) if (p[k] >= 0) { r = p[k]; break; }
                    const bool farL = l < 0 || std::abs (p[s] - l) > 7, farR = r < 0 || std::abs (p[s] - r) > 7;
                    if (farL && farR) q[s] = -1;
                }
                p = q;
            }
            int pitched = 0;
            for (int v : p) pitched += v >= 0;
            // a screech line moves smoothly (holds, steps, climbs); a jumble of notes is the mix, not the screech
            int pairs = 0, smooth = 0;
            for (size_t s2 = 1; s2 < p.size(); ++s2)
                if (p[s2] >= 0 && p[s2 - 1] >= 0) { ++pairs; smooth += std::abs (p[s2] - p[s2 - 1]) <= 2; }
            if (pitched < (int) p.size() * 3 / 10 || pairs == 0 || smooth < pairs * 7 / 10) continue;   // not clear enough: the generated screech stays
            b.include.insert (1000 + uSr2);
            b.set ("srTrans", 1);
            for (size_t s = 0; s < p.size(); ++s)
            {
                if (p[s] < 0) continue;
                const int gs = r0 * 16 + (int) s;
                const double beat = gs * 0.25;
                auto& H = song.learnedHits;
                const bool cont = s > 0 && p[s - 1] == p[s] && ! a.scrAttack[(size_t) gs] && ! H.empty() && H.back().part == Song::HitScreech
                                  && std::abs (H.back().beat + H.back().len - beat) < 1e-3;
                if (cont) H.back().len += 0.25f;
                else
                {
                    Song::LearnedHit x;
                    x.part = Song::HitScreech; x.beat = (float) beat; x.vel = 110; x.len = 0.25f; x.note = (uint8_t) std::clamp (p[s], 0, 127);
                    H.push_back (x);
                }
            }
        }
    std::sort (song.learnedHits.begin(), song.learnedHits.end(), [] (const Song::LearnedHit& x, const Song::LearnedHit& y) { return x.beat < y.beat || (! (y.beat < x.beat) && x.part < y.part); });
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
            // regular beats the loudness rule: a hat on the same step of every beat belongs to the groove even when it's
            // quiet (Time for Acid's open hat on the "e" is 11 dB under the closed hat on the "&")
            std::array<double, 4> posOn {}, posNh {};
            std::array<int, 4> posRise {};
            for (int k = 0; k < 16; ++k)
            {
                const double t = tb + k * st;
                posOn[(size_t) (k % 4)] += hatOn[(size_t) k] / 4.0;
                posNh[(size_t) (k % 4)] += (rmsDb (noise, sr, t, t + 0.02) - rmsDb (hat, sr, t, t + 0.02)) / 4.0;
                posRise[(size_t) (k % 4)] += hatRise[(size_t) k] > 1.0;
            }
            const double loud = *std::max_element (posOn.begin() + 1, posOn.end());
            std::array<bool, 4> regular {};
            for (int q = 1; q < 4; ++q)
            {
                regular[(size_t) q] = posRise[(size_t) q] >= 3 && posOn[(size_t) q] > loud - 14.0 && posOn[(size_t) q] > P.hat - 30.0;
                if (regular[(size_t) q]) for (int k = q; k < 16; k += 4) if (hatRise[(size_t) k] > 1.0) P.hatMask |= 1 << k;
            }
            // the open hat: among the off-beat hats that play every beat, the one with clearly the most body (3.5-8 kHz
            // against 8-15 kHz). An open hat choked by the next hat a 16th later can't ring, so ringing alone misses it.
            int best = -1;
            double bestNh = -1e9, second = -1e9;
            int nReg = 0;
            for (int q = 1; q < 4; ++q)
            {
                if (! regular[(size_t) q]) continue;
                ++nReg;
                if (posNh[(size_t) q] > bestNh) { second = bestNh; bestNh = posNh[(size_t) q]; best = q; }
                else second = std::max (second, posNh[(size_t) q]);
            }
            if (nReg >= 2 && best >= 0 && bestNh >= second + 2.0) P.openStep = best;

            // an open hat stacked on a closed hat: that step's hat is louder and rings on 30-50 ms after the attack,
            // against the plainest hat of the bar (the closed hat alone). Judged per hit, so a clap on 2 and 4 can't pass
            // for ringing: the plain reference is the quietest-ringing hit of its step, the stacked step has to ring in most beats.
            std::array<std::vector<double>, 4> dec, att;
            for (int k = 0; k < 16; ++k)
            {
                if (hatRise[(size_t) k] <= 1.0 && ! (k % 4 == 0 && hatOn[(size_t) k] > loud - 14.0)) continue;
                const double t = tb + k * st;
                const double a0 = rmsDb (hat, sr, t, t + 0.015);
                dec[(size_t) (k % 4)].push_back (rmsDb (hat, sr, t + 0.03, t + 0.05) - a0);
                att[(size_t) (k % 4)].push_back (a0);
            }
            int refQ = -1;
            double refDec = 1e9;
            for (int q = 0; q < 4; ++q)
                if (dec[(size_t) q].size() >= 2)
                {
                    const double m = *std::min_element (dec[(size_t) q].begin(), dec[(size_t) q].end());
                    if (m < refDec) { refDec = m; refQ = q; }
                }
            if (refQ >= 0 && st * 4.0 > 0.0 && st >= 0.06)   // needs 50 ms of room before the next 16th
            {
                auto median = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return v[v.size() / 2]; };
                auto mean = [] (const std::vector<double>& v) { double s = 0; for (double x : v) s += x; return s / (double) v.size(); };
                double bestEx = 0;
                for (int q = 1; q < 4; ++q)
                {
                    if (q == refQ || ! regular[(size_t) q] || dec[(size_t) q].size() < 3) continue;
                    const double ex = median (dec[(size_t) q]) - refDec;
                    if (ex >= 4.5 && mean (att[(size_t) q]) >= mean (att[(size_t) refQ]) + 3.0 && ex > bestEx) { bestEx = ex; P.stackStep = q; }
                }
            }
        }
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



// ---------------------------------------------------------------- transcribe single hits (for replicating breakdowns)
namespace
{
// level in dB every millisecond (RMS over 5 ms)
std::vector<float> msEnvelope (const std::vector<float>& y, double sr)
{
    const double per = sr / 1000.0;
    const int n = (int) ((double) y.size() / per);
    std::vector<double> blk ((size_t) std::max (n, 0), 0.0);
    for (int m = 0; m < n; ++m)
    {
        const long a = (long) (m * per), b = std::min ((long) y.size(), (long) ((m + 1) * per));
        double s = 0;
        for (long i = a; i < b; ++i) s += (double) y[(size_t) i] * y[(size_t) i];
        blk[(size_t) m] = s / (double) std::max (1, (int) (b - a));
    }
    std::vector<float> e ((size_t) std::max (n, 0));
    for (int m = 0; m < n; ++m)
    {
        double s = 0; int c = 0;
        for (int k = m - 2; k <= m + 2; ++k) if (k >= 0 && k < n) { s += blk[(size_t) k]; ++c; }
        e[(size_t) m] = (float) (10.0 * std::log10 (s / std::max (c, 1) + 1e-12));
    }
    return e;
}

struct Onset { double t; float pk, rise, tail; };   // t: seconds where the attack starts; tail: level 60 ms on vs the peak

std::vector<Onset> findOnsets (const std::vector<float>& e, double thr)
{
    std::vector<Onset> out;
    const int n = (int) e.size();
    for (int i = 0; i + 10 < n;)
    {
        const float d = e[(size_t) i + 10] - e[(size_t) i];
        if (d <= thr) { ++i; continue; }
        // the biggest 10 ms rise around here, then back to where the climb starts
        int j = i; float best = d;
        for (int k = i + 1; k < std::min (n - 10, i + 15); ++k) { const float dk = e[(size_t) k + 10] - e[(size_t) k]; if (dk > best) { best = dk; j = k; } }
        int s = j;
        while (s > 0 && s > j - 30 && e[(size_t) s - 1] < e[(size_t) s] - 0.3f) --s;
        // the attack starts where the level leaves its floor
        int s2 = s;
        for (int k = s; k <= j + 10 && k < n; ++k) if (e[(size_t) k] > e[(size_t) s] + 1.5f) { s2 = std::max (s, k - 1); break; }
        float pk = -200;
        for (int k = j; k < std::min (n, j + 40); ++k) pk = std::max (pk, e[(size_t) k]);
        const float tail = (s2 + 60 < n ? e[(size_t) s2 + 60] : e.back()) - pk;
        out.push_back ({ s2 / 1000.0, pk, best, tail });
        i = j + 40;
    }
    return out;
}
}

void transcribeHits (const std::vector<float>& mono, double sr, Analysis& A)
{
    A.hits.clear();
    A.risers.clear();
    if (A.bars <= 0 || A.bpm <= 0) return;
    const double beatSec = 60.0 / A.bpm, t0 = A.firstBeatSec;
    const int nb = A.bars;
    // risers: the pitched peak climbing over 2+ bars in a row
    for (int b = 0; b < nb && b < (int) A.parts.size();)
    {
        if (A.parts[(size_t) b].riseTrend < 12.0f) { ++b; continue; }
        int e = b;
        while (e + 1 < nb && A.parts[(size_t) e + 1].riseTrend >= 12.0f) ++e;
        if (e > b) A.risers.push_back ({ b, e });
        b = e + 1;
    }
    const auto eClap = msEnvelope (filt (mono, sr, 800, 2500), sr);
    const auto eSnr = msEnvelope (filt (mono, sr, 2500, 7000), sr);
    const auto eTom = msEnvelope (filt (mono, sr, 300, 800), sr);
    const auto eLow = msEnvelope (filt (mono, sr, 60, 1200), sr);
    const auto eClick = msEnvelope (filt (mono, sr, 2000, 5000), sr);
    const auto oClap = findOnsets (eClap, 4.0), oSnr = findOnsets (eSnr, 4.0), oTom = findOnsets (eTom, 4.0);
    const auto oLow = findOnsets (eLow, 5.0), oClick = findOnsets (eClick, 8.0);
    auto beatOf = [&] (double t) { return (t - t0) / beatSec; };
    // where attacks sit against the grid: the kick clicks in the drops
    {
        std::vector<double> dev;
        for (auto& o : oClick)
        {
            const double p = beatOf (o.t);
            const int bar = (int) std::floor (p / 4.0);
            if (bar < 0 || bar >= (int) A.kickMap.size() || A.kickMap[(size_t) bar] != 'K') continue;
            const double d = p - std::round (p);
            if (std::abs (d) < 0.15) dev.push_back (d);
        }
        A.hitOffset = dev.size() >= 16 ? percentile (dev, 0.5) : 0.0;
    }
    auto pos = [&] (const Onset& o) { return beatOf (o.t) - A.hitOffset; };
    auto near = [&] (const std::vector<Onset>& v, double p, double tol, double minRise)
    {
        for (auto& o : v) { const double q = pos (o); if (q > p + tol) break; if (std::abs (q - p) <= tol && o.rise >= minRise) return true; }
        return false;
    };
    auto perBar = [&] (const std::vector<Onset>& v)
    {
        std::vector<std::vector<Onset>> out ((size_t) nb);
        for (auto& o : v) { const int bar = (int) std::floor (pos (o) / 4.0 + 1.0 / 64.0); if (bar >= 0 && bar < nb) out[(size_t) bar].push_back (o); }
        return out;
    };
    const auto bClap = perBar (oClap), bSnr = perBar (oSnr), bTom = perBar (oTom), bLow = perBar (oLow);
    auto q = [] (double p, double grid) { return std::round (p / grid) * grid; };
    // a part's hits in a bar count only when its pattern comes back in a bar next to it (a groove repeats; noise doesn't)
    auto repeats = [&] (const std::vector<std::vector<double>>& at, int b)
    {
        auto steps = [] (const std::vector<double>& v) { std::set<int> s; for (double p : v) s.insert ((int) std::lround ((p - std::floor (p / 4.0) * 4.0) * 4.0) % 16); return s; };
        const auto me = steps (at[(size_t) b]);
        if (me.empty()) return false;
        for (int o : { b - 1, b + 1 })
        {
            if (o < 0 || o >= nb || at[(size_t) o].empty()) continue;
            const auto them = steps (at[(size_t) o]);
            int shared = 0;
            for (int x : me) shared += them.count (x) > 0;
            if (shared * 2 >= (int) me.size() || shared >= 4) return true;
        }
        return false;
    };
    // ---- top kicks: on the beat, the drop kick's body (300 Hz - 1 kHz) about as loud as in the drop, but no low end
    // under it (20 dB+ below the drop kick's). Intros and breakdowns often run the kick's top layer on its own
    {
        const auto eBody = msEnvelope (filt (mono, sr, 300, 1000), sr);
        const auto eSub = msEnvelope (filt (mono, sr, 30, 120), sr);
        const int nBeats = nb * 4;
        A.topKick.assign ((size_t) nBeats, false);
        std::vector<float> body ((size_t) nBeats, -200.0f), low ((size_t) nBeats, -200.0f), rise ((size_t) nBeats, 0.0f);
        for (int k = 0; k < nBeats; ++k)
        {
            const double t = t0 + (k + A.hitOffset) * beatSec;
            const int m = (int) (t * 1000.0);
            if (m - 30 < 0 || m + 130 >= (int) eBody.size() || m + 130 >= (int) eSub.size()) continue;
            float pre = 200, bp = -200, lp = -200;
            for (int i = m - 30; i < m - 8; ++i) pre = std::min (pre, eBody[(size_t) i]);
            for (int i = m - 8; i < m + 40; ++i) bp = std::max (bp, eBody[(size_t) i]);
            for (int i = m - 8; i < m + 130; ++i) lp = std::max (lp, eSub[(size_t) i]);   // a sub peaks late
            body[(size_t) k] = bp; low[(size_t) k] = lp; rise[(size_t) k] = bp - pre;
        }
        std::vector<double> rb, rl;
        for (int k = 0; k < nBeats && k < (int) A.beatCodes.size(); ++k)
            if (A.beatCodes[(size_t) k] == 2 && k / 4 < (int) A.kickMap.size() && A.kickMap[(size_t) (k / 4)] == 'K') { rb.push_back (body[(size_t) k]); rl.push_back (low[(size_t) k]); }
        if (rb.size() >= 16)
        {
            const double refBody = percentile (rb, 0.5), refLow = percentile (rl, 0.5);
            std::vector<double> topBody;
            std::vector<std::array<bool, 4>> is ((size_t) nb, { false, false, false, false });
            std::vector<bool> barOk ((size_t) nb, false);
            for (int b = 0; b < nb; ++b)
            {
                int c = 0;
                for (int j = 0; j < 4; ++j)
                {
                    const int k = b * 4 + j;
                    if (k < (int) A.beatCodes.size() && A.beatCodes[(size_t) k] == 2) continue;   // a full kick
                    is[(size_t) b][(size_t) j] = body[(size_t) k] >= refBody - 6.0 && low[(size_t) k] <= refLow - 20.0 && rise[(size_t) k] >= 8.0f;
                    c += is[(size_t) b][(size_t) j];
                }
                barOk[(size_t) b] = c >= 3;
            }
            // a beat: 3+ in the bar, and the bar next to it too (a top kick runs; a stray hit doesn't)
            for (int b = 0; b < nb; ++b)
            {
                if (! barOk[(size_t) b] || ! ((b > 0 && barOk[(size_t) b - 1]) || (b + 1 < nb && barOk[(size_t) b + 1]))) continue;
                for (int j = 0; j < 4; ++j) if (is[(size_t) b][(size_t) j]) { A.topKick[(size_t) (b * 4 + j)] = true; topBody.push_back (body[(size_t) (b * 4 + j)]); }
            }
            // 8+ bars of the same top as the drop kick (within 3 dB): the drop kick is that top with a sub under it
            A.kickTopLayer = topBody.size() >= 32 && std::abs (percentile (topBody, 0.5) - refBody) <= 3.0;
        }
    }
    auto fullKickAt = [&] (double p)
    {
        const int qb = (int) std::lround (p);
        const double d = std::abs (p - (double) qb);
        if (qb < 0) return false;
        if (d < 0.06 && qb < (int) A.beatCodes.size() && A.beatCodes[(size_t) qb] == 2) return true;
        return d < 0.13 && qb < (int) A.topKick.size() && A.topKick[(size_t) qb];   // a top kick's click lands in the clap band (its rise starts early)
    };
    // confident or nothing: a part's hits have to stand out from their band in that bar (6 dB over the bar's median
    // level on average: a groove part cuts through; a rolling bed or the mix bleeding in doesn't). Candidates that
    // repeat but don't stand out are remembered as "heard, not sure"
    A.unsure.assign ((size_t) nb, 0);
    auto barMedian = [&] (const std::vector<float>& e, int b)
    {
        const int a = std::max (0, (int) ((t0 + (b * 4 + A.hitOffset) * beatSec) * 1000.0)), z = std::min ((int) e.size(), (int) ((t0 + ((b + 1) * 4 + A.hitOffset) * beatSec) * 1000.0));
        if (z - a < 10) return -200.0;
        std::vector<float> v (e.begin() + a, e.begin() + z);
        std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
        return (double) v[v.size() / 2];
    };
    const double kClapOut = 8.0, kSnareOut = 8.0, kTomOut = 7.5;   // measured: Bounce Back's real claps 9-16 dB, toms 7.7-8.8; a rolling bed 3-5
    // ---- claps: noisy bursts in the clap band (any position: on the beat, on 2 and 4, fills). Not on a full kick
    // (its click lands in the same band)
    {
        std::vector<std::vector<double>> at ((size_t) nb);
        std::vector<std::vector<int>> vel ((size_t) nb);
        std::vector<std::vector<float>> cpk ((size_t) nb);
        // loud enough to be a clap: within 18 dB of the track's loudest hits in the band (not a bass note's overtones)
        std::vector<double> allPk;
        for (auto& o : oClap) allPk.push_back (o.pk);
        const double clapFloor = allPk.empty() ? -200.0 : percentile (allPk, 0.9) - 18.0;
        // a clap rings (its bursts and room carry on 60-90 ms, within 15 dB of its peak); a kick's click dies at once
        auto rings = [&] (const Onset& o)
        {
            const int m = (int) (o.t * 1000.0), n = (int) eClap.size();
            if (m + 95 >= n) return true;
            double sum = 0;
            for (int k = m + 60; k < m + 90; ++k) sum += eClap[(size_t) k];
            return sum / 30.0 >= o.pk - 15.0;
        };
        for (int b = 0; b < nb; ++b)
        {
            float strongMax = -200; int strong = 0;
            for (auto& o : bClap[(size_t) b]) if (o.rise >= 7.0f && o.pk >= clapFloor && ! fullKickAt (pos (o)) && rings (o)) { ++strong; strongMax = std::max (strongMax, o.pk); }
            if (strong < 2) continue;
            for (auto& o : bClap[(size_t) b])
            {
                const double p = pos (o);
                if (fullKickAt (p)) continue;
                const bool ok = o.pk >= clapFloor && rings (o) && ((o.rise >= 7.0f && o.pk >= strongMax - 9.0f) || (o.rise >= 4.0f && o.pk >= strongMax - 6.0f && near (oSnr, p, 0.06, 4.0)));
                if (ok) { at[(size_t) b].push_back (q (p, 0.125)); vel[(size_t) b].push_back (o.rise >= 7.0f ? 112 : 96); cpk[(size_t) b].push_back (o.pk); }
            }
        }
        for (int b = 0; b < nb; ++b)
        {
            if (! repeats (at, b)) continue;
            double sum = 0;
            for (float v : cpk[(size_t) b]) sum += v;
            const double prom = sum / (double) cpk[(size_t) b].size() - barMedian (eClap, b);
            if (prom < kClapOut) { A.unsure[(size_t) b] |= 1; continue; }
            for (size_t i = 0; i < at[(size_t) b].size(); ++i) A.hits.push_back ({ Song::HitClap, at[(size_t) b][i], vel[(size_t) b][i], 0.25, 60 });
        }
    }
    // ---- snares: the snare band where no clap hit (a snare under a clap can't be told apart)
    {
        std::vector<std::vector<double>> at ((size_t) nb);
        std::vector<std::vector<float>> pk ((size_t) nb);
        for (int b = 0; b < nb; ++b)
        {
            for (auto& o : bSnr[(size_t) b])
            {
                const double p = pos (o);
                if (o.rise < 6.0f || near (oClap, p, 0.06, 5.0) || fullKickAt (p)) continue;
                at[(size_t) b].push_back (q (p, 0.25));
                pk[(size_t) b].push_back (o.pk);
            }
            if (at[(size_t) b].size() < 2) { at[(size_t) b].clear(); pk[(size_t) b].clear(); }
        }
        for (int b = 0; b < nb; ++b)
        {
            if (! repeats (at, b)) continue;
            double sum = 0;
            for (float v : pk[(size_t) b]) sum += v;
            if (sum / (double) pk[(size_t) b].size() - barMedian (eSnr, b) < kSnareOut) { A.unsure[(size_t) b] |= 2; continue; }
            const float mx = *std::max_element (pk[(size_t) b].begin(), pk[(size_t) b].end());
            for (size_t i = 0; i < at[(size_t) b].size(); ++i)
                A.hits.push_back ({ Song::HitSnare, at[(size_t) b][i], std::clamp ((int) std::lround (106 + (pk[(size_t) b][i] - mx) * 2.0), 80, 110), 0.25, 60 });
        }
    }
    // ---- toms: pitched hits 300-800 Hz between the beats (the e, & and a), about as loud as each other, in a
    // pattern that repeats
    {
        std::vector<std::vector<double>> at ((size_t) nb);
        std::vector<std::vector<float>> tpk ((size_t) nb);
        for (int b = 0; b < nb; ++b)
        {
            float mx = -200;
            for (auto& o : bTom[(size_t) b]) if (o.rise >= 5.0f) mx = std::max (mx, o.pk);
            int ea = 0;
            for (auto& o : bTom[(size_t) b])
            {
                if (o.rise < 5.0f || o.pk < mx - 8.0f) continue;
                const double p = q (pos (o), 0.25), inBeat = p - std::floor (p + 1e-6);
                if (inBeat < 0.1 || (! at[(size_t) b].empty() && std::abs (at[(size_t) b].back() - p) < 0.01)) continue;   // on the beat: the kick
                at[(size_t) b].push_back (p);
                tpk[(size_t) b].push_back (o.pk);
                if (std::abs (inBeat - 0.5) > 0.1) ++ea;
            }
            if (ea < 3 || at[(size_t) b].size() < 4) { at[(size_t) b].clear(); tpk[(size_t) b].clear(); }
        }
        for (int b = 0; b < nb; ++b)
        {
            if (! repeats (at, b)) continue;
            double sum = 0;
            for (float v : tpk[(size_t) b]) sum += v;
            if (sum / (double) tpk[(size_t) b].size() - barMedian (eTom, b) < kTomOut) { A.unsure[(size_t) b] |= 4; continue; }
            for (double p : at[(size_t) b])
            {
                const double inBeat = p - std::floor (p + 1e-6);
                A.hits.push_back ({ Song::HitTom, p, std::abs (inBeat - 0.5) < 0.1 ? 100 : 55, 0.19, 56 });
            }
        }
    }
    // ---- hardcore stabs: loud low + mid hits off the beat, not a rolling bass (the same spot every beat)
    {
        std::vector<double> kickPk;
        for (auto& o : oLow)
        {
            const double p = pos (o);
            const int bar = (int) std::floor (p / 4.0);
            if (bar >= 0 && bar < (int) A.kickMap.size() && A.kickMap[(size_t) bar] == 'K' && std::abs (p - std::round (p)) < 0.08) kickPk.push_back (o.pk);
        }
        const double ref = kickPk.size() >= 16 ? percentile (kickPk, 0.5) : 0.0;
        for (int b = 0; b < nb && ! kickPk.empty(); ++b)
        {
            std::vector<double> at;
            int off = 0, perBeat[4] = { 0, 0, 0, 0 };
            for (auto& o : bLow[(size_t) b])
            {
                if (o.pk < ref - 3.5) continue;   // as loud as the drop's kicks
                const double p = q (pos (o), 0.25);
                if (! at.empty() && std::abs (p - at.back()) < 0.01) continue;
                at.push_back (p);
                const double inBeat = p - std::floor (p + 1e-6);
                if (inBeat > 0.1) { ++off; ++perBeat[std::clamp ((int) std::lround (inBeat * 4.0), 0, 3)]; }
            }
            const bool rolling = perBeat[1] >= 4 || perBeat[2] >= 4 || perBeat[3] >= 4;   // the same spot every beat: a rolling bass
            // stabs stand alone: a few big attacks, not a stream of hits (toms, rolls)
            float bigRise = 0;
            for (auto& o : bLow[(size_t) b]) bigRise = std::max (bigRise, o.rise);
            const bool sparse = bLow[(size_t) b].size() <= 10 && bigRise >= 12.0f;
            if (off < 2 || off > 5 || rolling || ! sparse) continue;
            for (size_t i = 0; i < at.size(); ++i)
            {
                const double len = i + 1 < at.size() ? std::min (0.5, at[i + 1] - at[i]) : 0.5;
                A.hits.push_back ({ Song::HitStab, at[i], 110, std::max (0.25, len), 60 });
            }
        }
    }
    // ---- the screech: its pitch every 16th (pitched, loud in 700 Hz - 6 kHz), new notes where it re-attacks
    {
        const auto band = filt (mono, sr, 700, 6000);
        const auto eB = msEnvelope (band, sr);
        const double st = beatSec / 4.0;
        const int NH = 4096;
        std::vector<double> w ((size_t) NH);
        for (int i = 0; i < NH; ++i) w[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / (NH - 1));
        const int steps = nb * 16;
        std::vector<float> lvl ((size_t) steps, -200.0f);
        auto msAt = [&] (double t) { return std::clamp ((int) (t * 1000.0), 0, (int) eB.size() - 1); };
        for (int s = 0; s < steps; ++s)
        {
            const double ta = t0 + (s + A.hitOffset * 4.0) * st;
            if (eB.empty() || ta + st > (double) mono.size() / sr) break;
            double sum = 0; int c = 0;
            for (int m = msAt (ta + 0.01); m < msAt (ta + st - 0.01); ++m) { sum += std::pow (10.0, eB[(size_t) m] / 10.0); ++c; }
            lvl[(size_t) s] = (float) (10.0 * std::log10 (sum / std::max (c, 1) + 1e-12));
        }
        std::vector<double> lv (lvl.begin(), lvl.end());
        const double ref = percentile (lv, 0.95);
        std::vector<int> pitch ((size_t) steps, -1);
        std::vector<bool> attack ((size_t) steps, false);
        std::vector<float>& prom = A.scrProm;
        prom.assign ((size_t) steps, 0.0f);
        const double df = sr / NH;
        for (int s = 0; s < steps; ++s)
        {
            if (lvl[(size_t) s] < ref - 15.0) continue;
            const double ta = t0 + (s + A.hitOffset * 4.0) * st;
            std::vector<std::complex<double>> a ((size_t) NH);
            const long i0 = (long) ((ta + st * 0.5) * sr) - NH / 2;
            for (int i = 0; i < NH; ++i) { const long k = i0 + i; a[(size_t) i] = k >= 0 && k < (long) mono.size() ? mono[(size_t) k] * w[(size_t) i] : 0.0; }
            fft (a);
            std::vector<double> lp ((size_t) NH / 2);
            for (int i = 0; i < NH / 2; ++i) lp[(size_t) i] = std::log (std::abs (a[(size_t) i]) + 1e-9);
            // harmonic product: the f0 (250-2000 Hz: a screech sits above the bass) whose first 5 harmonics are strongest; how far they stand out
            double best = -1e18; int bi = 0;
            for (int i = (int) (250 / df); i < (int) (2000 / df); ++i)
            {
                double sum = 0;
                for (int h = 1; h <= 5; ++h)
                {
                    const int j = i * h;
                    if (j + 1 >= NH / 2) break;
                    sum += std::max ({ lp[(size_t) j - 1], lp[(size_t) j], lp[(size_t) j + 1] });
                }
                if (sum > best) { best = sum; bi = i; }
            }
            std::vector<double> band2;
            for (int i = (int) (300 / df); i < (int) (6000 / df); ++i) band2.push_back (lp[(size_t) i]);
            const double med = percentile (band2, 0.5);
            prom[(size_t) s] = (float) (best / 5.0 - med);   // how far its harmonics stand out
            const double f0 = bi * df;
            pitch[(size_t) s] = (int) std::lround (69.0 + 12.0 * std::log2 (f0 / 440.0));
            // a new attack: the level dips at the start of the 16th
            const double tb = ta;
            float mn = 200, mx = -200;
            for (int m = msAt (tb - 0.012); m <= msAt (tb + 0.012); ++m) mn = std::min (mn, eB[(size_t) m]);
            for (int m = msAt (tb + 0.012); m <= msAt (tb + st * 0.7); ++m) mx = std::max (mx, eB[(size_t) m]);
            attack[(size_t) s] = mx - mn >= 2.5f;
        }
        A.scrPitch.assign (pitch.begin(), pitch.end());
        A.scrAttack.assign (attack.begin(), attack.end());
        A.scrLvl.assign (lvl.begin(), lvl.end());
    }
    // ---- the bass rhythm: attacks in 100-300 Hz on the e, & and a (the beat is the kick's, and the sidechain ducks
    // the bass there), per bar as a mask of the ones it plays on 3+ beats: e-&-a = rolling 16ths, & = off-beat, &-a ...
    {
        const auto eB = msEnvelope (filt (mono, sr, 100, 300), sr);
        const double st = beatSec / 4.0;
        const int steps = nb * 16;
        std::vector<float> pk ((size_t) steps, -200.0f), at ((size_t) steps, 0.0f);
        for (int s = 0; s < steps; ++s)
        {
            const double t = t0 + (s + A.hitOffset * 4.0) * st;
            const int m = (int) (t * 1000.0);
            if (m - 20 < 0 || m + 45 >= (int) eB.size()) continue;
            float pre = 200, p = -200;
            for (int i = m - 20; i < m + 5; ++i) pre = std::min (pre, eB[(size_t) i]);
            for (int i = m; i < m + 45; ++i) p = std::max (p, eB[(size_t) i]);
            pk[(size_t) s] = p; at[(size_t) s] = p - pre;
        }
        std::vector<double> offPk;
        for (int s = 0; s < steps; ++s) if (s % 4 != 0 && pk[(size_t) s] > -150.0f) offPk.push_back (pk[(size_t) s]);
        const double ref = offPk.empty() ? 0.0 : percentile (offPk, 0.9);
        std::set<int> tomBars;
        for (auto& h : A.hits) if (h.part == Song::HitTom) tomBars.insert ((int) std::floor (h.beat / 4.0 + 1e-6));
        A.bassBar.assign ((size_t) nb, 0);
        std::vector<int> raw ((size_t) nb, 0);
        for (int b = 0; b < nb; ++b)
        {
            int e = 0, n = 0, a = 0;
            for (int j = 0; j < 4; ++j)
            {
                auto on = [&] (int sub) { const size_t s = (size_t) (b * 16 + j * 4 + sub); return pk[s] >= ref - 12.0 && at[s] >= 3.0f; };
                e += on (1); n += on (2); a += on (3);
            }
            // toms play the e, & and a in a breakdown (not where the drop's kick runs)
            if (tomBars.count (b) && b < (int) A.kickMap.size() && A.kickMap[(size_t) b] != 'K') continue;
            // which of the e, & and a the bass plays (on 3+ of the 4 beats): a mask, e = 1, & = 2, a = 4
            const int mask = (e >= 3 ? 1 : 0) | (n >= 3 ? 2 : 0) | (a >= 3 ? 4 : 0);
            raw[(size_t) b] = (mask & 6) ? mask : 0;   // the & or the a at least (an e on its own is the kick's sub)
        }
        // a bass line runs: a bar counts when a bar next to it has the same rhythm
        for (int b = 0; b < nb; ++b)
            if (raw[(size_t) b] && ((b > 0 && raw[(size_t) b - 1] == raw[(size_t) b]) || (b + 1 < nb && raw[(size_t) b + 1] == raw[(size_t) b]))) A.bassBar[(size_t) b] = raw[(size_t) b];
    }
    // the snare roll / build read bar by bar (parts.snareMask): confident only when its hits stand out in the snare band
    A.snareSure.assign ((size_t) nb, false);
    for (int b = 0; b < nb && b < (int) A.parts.size(); ++b)
    {
        const int m = A.parts[(size_t) b].snareMask;
        if (m == 0) continue;
        double sum = 0; int c = 0;
        for (int k = 0; k < 16; ++k)
        {
            if (! ((m >> k) & 1)) continue;
            const int i = (int) ((t0 + (b * 4 + k * 0.25 + A.hitOffset) * beatSec) * 1000.0);
            if (i < 0 || i + 40 >= (int) eSnr.size()) continue;
            float p = -200;
            for (int q2 = i; q2 < i + 40; ++q2) p = std::max (p, eSnr[(size_t) q2]);
            sum += p; ++c;
        }
        A.snareSure[(size_t) b] = c > 0 && sum / c - barMedian (eSnr, b) >= kSnareOut;
        if (! A.snareSure[(size_t) b]) A.unsure[(size_t) b] |= 2;
    }
    // confident bars come in runs: a part kept in a bar only when a bar next to it kept it too (else: heard, not sure)
    {
        std::vector<std::array<bool, 3>> kept ((size_t) nb, { false, false, false });
        for (auto& h : A.hits)
            if (h.part <= Song::HitTom) { const int b = (int) std::floor (h.beat / 4.0 + 1e-6); if (b >= 0 && b < nb) kept[(size_t) b][(size_t) h.part] = true; }
        auto alone = [&] (const Analysis::Hit& h)
        {
            if (h.part > Song::HitTom) return false;
            const int b = (int) std::floor (h.beat / 4.0 + 1e-6);
            if (b < 0 || b >= nb) return true;
            const bool nbr = (b > 0 && kept[(size_t) b - 1][(size_t) h.part]) || (b + 1 < nb && kept[(size_t) b + 1][(size_t) h.part]);
            if (! nbr) A.unsure[(size_t) b] |= 1 << h.part;
            return ! nbr;
        };
        A.hits.erase (std::remove_if (A.hits.begin(), A.hits.end(), alone), A.hits.end());
    }
    // ---- the start and the end: the first sound after any noise lead-in, the first kick, the noise swell, the tail
    {
        const auto eAll = msEnvelope (mono, sr);
        if (! eAll.empty())
        {
            std::vector<double> lv;
            for (size_t i = 0; i < eAll.size(); i += 10) lv.push_back (eAll[i]);
            const double ref = percentile (lv, 0.5);
            int fs = -1;
            for (int i = 0; i < (int) eAll.size(); ++i) if (eAll[(size_t) i] >= ref - 25.0) { fs = i; break; }
            A.firstSoundSec = fs >= 0 ? fs / 1000.0 : -1.0;
            A.firstKickSec = -1;
            for (int k = 0; k < (int) A.beatCodes.size(); ++k)
                if (A.beatCodes[(size_t) k] >= 1 || (k < (int) A.topKick.size() && A.topKick[(size_t) k])) { A.firstKickSec = t0 + (k + A.hitOffset) * beatSec; break; }
            // a noise lead-in: audible (above -90 dB) for 0.2 s+ before the first sound
            A.noiseFromSec = -1;
            if (fs > 150)
            {
                int ns = -1;
                for (int i = 0; i < fs; ++i) if (eAll[(size_t) i] > -90.0f) { ns = i; break; }
                if (ns >= 0 && fs - ns >= 200) A.noiseFromSec = ns / 1000.0;
            }
            const double lastBarEnd = t0 + nb * 4 * beatSec, dur = (double) mono.size() / sr;
            A.tailSec = std::max (0.0, dur - lastBarEnd);
        }
    }
    // a bar with hardcore stabs: their ring lands in the tom band, so no toms there
    {
        std::set<int> stabBars;
        for (auto& h : A.hits) if (h.part == Song::HitStab) stabBars.insert ((int) std::floor (h.beat / 4.0 + 1e-6));
        A.hits.erase (std::remove_if (A.hits.begin(), A.hits.end(), [&] (const Analysis::Hit& h) { return h.part == Song::HitTom && stabBars.count ((int) std::floor (h.beat / 4.0 + 1e-6)); }), A.hits.end());
    }
    std::sort (A.hits.begin(), A.hits.end(), [] (const Analysis::Hit& a, const Analysis::Hit& b) { return a.beat < b.beat || (! (b.beat < a.beat) && a.part < b.part); });
}

} // namespace bb
