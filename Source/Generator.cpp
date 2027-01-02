// Breakdown Builder (WOLLER) - pattern generators.
#include "Generator.h"
#include <array>
#include <cmath>
#include <functional>

namespace bb
{
namespace
{
// ================================================================ helpers
// a fill the engine played on a lane (phrase-end snare run, tom fill, drop-out): your own pattern leaves it alone
struct FillMark { int lane; double from, to; };

struct Out
{
    std::vector<Note> v;
    std::vector<FillMark> fills;
    void add (int lane, double beat, int vel, double len = 0.25, int note = kBaseNote)
    {
        if (beat < -1e-9) return;
        Note n;
        n.lane = lane;
        n.beat = beat;
        n.len = std::max (0.05, len);
        n.vel = std::clamp (vel, 1, 127);
        n.note = std::clamp (note, 0, 127);
        v.push_back (n);
    }
    void removeIf (const std::function<bool (const Note&)>& f) { v.erase (std::remove_if (v.begin(), v.end(), f), v.end()); }
};

double gapBeatsOf (const Box& b)
{
    static const double g[5] = { 0.0, 0.25, 0.5, 1.0, 2.0 };
    return g[std::clamp (b.geti ("gap"), 0, 4)];
}

int lerpi (double a, double b, double x) { return (int) std::lround (a + (b - a) * std::clamp (x, 0.0, 1.0)); }

// roll segments: (start beat, interval). Boundaries snap to the beat so the grid stays tight.
std::vector<std::pair<double, double>> curveSegs (int curve, double from, double to)
{
    const double len = to - from;
    auto snap = [&] (double f) { return from + std::round (len * f); };
    std::vector<std::pair<double, double>> s;
    if (len <= 2.0) return { { from, 0.25 }, { snap (0.5), 0.125 } };
    if (len <= 4.0) return { { from, 0.5 }, { snap (0.5), 0.25 }, { snap (0.75), 0.125 } };
    switch (curve)
    {
        case 1:  s = { { from, 0.5 }, { snap (0.4), 0.25 }, { snap (0.8), 0.125 } }; break;                  // fast
        case 2:  s = { { from, 1.0 }, { snap (0.5), 0.5 }, { snap (0.8), 0.25 } }; break;                    // slow
        default: s = { { from, 1.0 }, { snap (0.5), 0.5 }, { snap (0.75), 0.25 }, { snap (0.9), 0.125 } };  // standard
    }
    return s;
}

// 8ths for most of it, 16ths in the last two bars, 32nds on the last beat (the Restricted roll)
std::vector<std::pair<double, double>> longRollSegs (double from, double to)
{
    const double len = to - from;
    if (len <= 8.0) return curveSegs (0, from, to);
    return { { from, 0.5 }, { to - 8.0, 0.25 }, { to - 1.0, 0.125 } };
}

void roll (Out& o, const std::vector<int>& lanes, double from, double to, const std::vector<std::pair<double, double>>& segs, int v0, int v1, double rise)
{
    if (to <= from) return;
    for (size_t k = 0; k < segs.size(); ++k)
    {
        const double a = std::max (from, segs[k].first), b = k + 1 < segs.size() ? segs[k + 1].first : to, iv = segs[k].second;
        for (double p = a; p < b - 1e-6; p += iv)
        {
            const double x = (p - from) / (to - from);
            const int vel = lerpi (v0, v1, x);
            const int note = kBaseNote + (int) std::lround (rise * x);
            for (size_t li = 0; li < lanes.size(); ++li)
                o.add (lanes[li], p, li == 0 ? vel : vel - 12, std::min (iv, 0.25), lanes[li] == BK_Toms ? note - 5 + (int) ((1.0 - x) * 10) % 3 : note);
        }
    }
}

std::vector<int> rollLanes (int sel)
{
    switch (sel)
    {
        case 0: return { BK_Snare };
        case 1: return { BK_Clap };
        case 2: return { BK_Snare, BK_Clap };
        case 3: return { BK_Snare, BK_Kick };
        default: return { BK_Snare, BK_Clap, BK_Kick };
    }
}

void pickup (Out& o, int kind, double T, double gap)
{
    const double end = T - gap;
    if (kind == 1) o.add (BK_Kick, end - 0.5, 118, 0.25);
    else if (kind == 2) { o.add (BK_Kick, end - 0.75, 112, 0.25); o.add (BK_Kick, end - 0.5, 120, 0.25); }
}

// common last steps for every breakdown: pause knob, space before the drop, crash on the drop, swing, humanise
void finishBreak (Out& o, const Box& b, double T, Rng& rng, double rollStart, const std::vector<int>& rollL)
{
    double gap = gapBeatsOf (b);
    const double pause = b.get ("pause") / 100.0;
    if (pause >= 0.2) gap = std::max (gap, pause >= 0.35 ? 1.0 : 0.5);   // a pause right before the drop
    if (pause >= 0.45 && rollStart >= 0.0)
    {
        // stop-start: the roll cuts out on beat 4 of each of its last two bars (not the final bar)
        for (double barStart = std::max (rollStart, T - 12.0); barStart < T - 4.0 - 1e-6; barStart += 4.0)
        {
            const double a = barStart + 3.0, e = barStart + 4.0;
            o.removeIf ([&] (const Note& n) { return std::find (rollL.begin(), rollL.end(), n.lane) != rollL.end() && n.beat >= a && n.beat < e; });
        }
    }
    if (pause >= 0.7 && T >= 8.0)
    {
        // pause before the final push: half a bar of silence, then the last bar bursts back in
        const double a = T - 6.0, e = T - 4.0;
        o.removeIf ([&] (const Note& n) { return n.lane != BK_Riser && n.lane != BK_RevCrash && n.lane != BK_Down && n.beat >= a && n.beat < e; });
    }
    const double end = T - gap;
    o.removeIf ([&] (const Note& n) { return n.lane != BK_Riser && n.lane != BK_Down && n.beat >= end - 1e-6 && ! (n.lane == BK_Crash && n.beat >= T - 1e-6); });
    for (auto& n : o.v)
        if (n.beat < end && n.beat + n.len > end && n.lane != BK_Down) n.len = std::max (0.05, end - n.beat);
    if (b.geti ("crashDrop") == 1) o.add (BK_Crash, T, 120, 1.0);
    const double swing = b.get ("swing") / 100.0, hum = b.get ("humanize") / 100.0;
    for (auto& n : o.v)
    {
        if (n.lane == BK_Crash || n.lane >= BK_Riser) continue;
        const double frac = n.beat - std::floor (n.beat);
        if (swing > 0 && (std::abs (frac - 0.25) < 1e-6 || std::abs (frac - 0.75) < 1e-6)) n.beat += swing * 0.25 * 0.66;
        if (hum > 0)
        {
            n.vel = std::clamp (n.vel + (int) std::lround ((rng.uni() - 0.5) * 2.0 * hum * 16.0), 1, 127);
            if (n.lane != BK_Kick && n.beat > 0.01) n.beat += (rng.uni() - 0.5) * 2.0 * hum * 0.012;
        }
    }
}

// ================================================================ Small mini / Mini
struct Groove { const char* k; const char* s; const char* h; const char* t; };
const Groove& grooveFor (int style)
{
    static const Groove g[6] = {
        { "x.........x.....", "....x.......x...", "x.x.x.x.x.x.x.x.", "................" },   // two-step
        { "x.x.......xx....", "....x..g.g..x..g", "x.x.x.x.x.x.x.x.", "................" },   // amen
        { "x.....x.........", "........x.....g.", "x...x...x...x...", "................" },   // half-time
        { "x.....x...x.....", "..g.x....g..x.g.", "xxxxxxxxxxxxxxxx", "................" },   // rolling 16ths
        { "x..x....x.x.....", "....x..x....x...", "..x...x...x...x.", "................" },   // broken
        { "x.......x.......", "....x.......x...", "x...x...x...x...", "..x..x....x..x.." },   // tom groove
    };
    return g[std::clamp (style, 0, 5)];
}

void genMini (Out& o, const Box& b, Rng& rng, bool small)
{
    const double T = b.len * 4.0;
    static const double fillOpt[3] = { 2.0, 4.0, 8.0 };
    double fill = std::min (fillOpt[std::clamp (b.geti ("fillLen"), 0, 2)], T);
    if (small && b.len == 1 && b.geti ("fillLen") >= 1) fill = T;
    const double fillStart = T - fill;
    if (b.geti ("crashStart") == 1) o.add (BK_Crash, 0.0, 115, 1.0);
    const double ghosts = b.get ("ghosts") / 100.0;
    if (b.geti ("mode") == 0)
    {
        const Groove& g = grooveFor (b.geti ("style"));
        for (int bar = 0; bar * 4.0 < fillStart - 1e-6; ++bar)
        {
            const bool varBar = rng.chance (0.35);
            for (int st = 0; st < 16; ++st)
            {
                const double beat = bar * 4.0 + st * 0.25;
                if (beat >= fillStart - 1e-6) break;
                const int hv = (st % 4 == 0) ? 92 : 72;
                if (g.k[st] == 'x' && ! (varBar && st == 10 && rng.chance (0.5))) o.add (BK_Kick, beat, 118);
                if (g.s[st] == 'x') o.add (BK_Snare, beat, 112);
                if (g.s[st] == 'g' && rng.chance (0.3 + 0.7 * ghosts)) o.add (BK_Snare, beat, 42 + rng.range (0, 14));
                if (g.h[st] == 'x') o.add (BK_CHat, beat, hv + rng.range (-6, 6));
                if (g.t[st] == 'x') o.add (BK_Toms, beat, 96, 0.25, kBaseNote + (st < 8 ? 3 : -4));
                // extra ghost notes on the offbeat 16ths
                if (g.s[st] == '.' && st % 2 == 1 && rng.chance (ghosts * 0.22)) o.add (BK_Snare, beat, 38 + rng.range (0, 12));
            }
            if (varBar && rng.chance (0.5)) o.add (BK_Kick, bar * 4.0 + 3.5, 100);
        }
        // the fill
        const int shape = b.geti ("fillShape");
        for (double p = fillStart; p < T - 1e-6; p += 0.25)
        {
            const double x = fill > 0 ? (p - fillStart) / fill : 1.0;
            const int vel = lerpi (70, 127, x);
            const int i16 = (int) std::lround ((p - fillStart) / 0.25);
            switch (shape)
            {
                case 1: o.add (i16 % 2 == 0 ? BK_Kick : BK_Snare, p, vel); break;
                case 2:
                    if (i16 % 2 == 0) { o.add (BK_Snare, std::max (0.0, p - 0.06), 50); o.add (BK_Snare, p, vel); }
                    else if (x > 0.6) o.add (BK_Snare, p, vel - 10);
                    break;
                case 3: o.add (BK_Toms, p, vel, 0.25, kBaseNote + 7 - (int) std::lround (x * 12.0)); break;
                default: o.add (BK_Snare, p, (i16 % 4 == 0) ? std::min (127, vel + 8) : vel); break;
            }
        }
        if (fill >= 2.0 && shape != 3) roll (o, { BK_Snare }, T - 1.0, T, { { T - 1.0, 0.125 } }, 100, 127, 0.0);
        if (fill >= 4.0) o.add (BK_Kick, fillStart, 118);
    }
    else
    {
        // mini build: a quick roll in the last 1-2 bars
        const double rl = std::min (T, b.len >= 3 ? 8.0 : 4.0);
        roll (o, { BK_Snare, BK_Clap }, T - rl, T, curveSegs (0, T - rl, T), 64, 127, 0.0);
        if (T - rl > 0)
            for (double p = 0.5; p < T - rl; p += 1.0) o.add (BK_CHat, p, 70);
    }
    pickup (o, b.geti ("pickup"), T, gapBeatsOf (b));
    finishBreak (o, b, T, rng, -1.0, {});
}

// ================================================================ Filler
void genFiller (Out& o, const Box& b, Rng& rng)
{
    const double T = b.len * 4.0;
    static const int rlOpt[3] = { 2, 4, 6 };
    const int R = std::max (1, std::min (rlOpt[std::clamp (b.geti ("rollLen"), 0, 2)], b.len - 1));
    const double rollStart = T - R * 4.0;
    if (b.geti ("crashStart") == 1) { o.add (BK_Crash, 0.0, 118, 1.0); o.add (BK_Kick, 0.0, 120); }
    const int pat = b.geti ("pattern");
    for (double bar = 4.0; bar < rollStart - 1e-6; bar += 4.0)
    {
        if (pat == 1 || pat == 3)
        {
            for (double p = 0.5; p < 4.0; p += 1.0) o.add (BK_CHat, bar + p, 74 + rng.range (-5, 5));
            if (((int) (bar / 4.0)) % 2 == 1) o.add (BK_OHat, bar + 3.5, 80, 0.5);
        }
        if (pat == 2 || pat == 3) { o.add (BK_Clap, bar + 1.0, 105); o.add (BK_Clap, bar + 3.0, 110); }
    }
    const auto lanes = rollLanes (b.geti ("rollLanes"));
    const int v0 = 127 - (int) std::lround (b.get ("velRamp") * 0.9);
    roll (o, lanes, rollStart, T, curveSegs (b.geti ("rollCurve"), rollStart, T), v0, 127, b.get ("rise"));
    if (b.geti ("rollLanes") == 4)   // everything: toms run down on the last beat
        for (int i = 0; i < 4; ++i) o.add (BK_Toms, T - 1.0 + i * 0.25, 115, 0.25, kBaseNote + 5 - i * 3);
    pickup (o, b.geti ("pickup"), T, gapBeatsOf (b));
    finishBreak (o, b, T, rng, rollStart, lanes);
}

// ================================================================ Full breakdown
// the plan is one character per bar: I impact, . breathe, K fake-drop kick, k thin kick, b broken kick,
// s silent, R roll, F fill, P broken pickups
std::string writeLayout (const Box& b, Rng& rng)
{
    const int L = b.len;
    const double e = b.get ("extreme") / 100.0;
    std::string lay ((size_t) L, '.');
    lay[0] = 'I';
    if (L < 3) return lay;
    static const int rlOpt[5] = { 0, 2, 4, 6, 8 };
    int R = rlOpt[std::clamp (b.geti ("rollLen"), 0, 4)];
    if (R == 0) R = std::max (2, (int) std::lround (2.0 + 6.0 * e));
    if (L >= 16 && R % 2) ++R;
    R = std::min (R, std::max (1, L / 3));
    struct Tok { char c; int n; };
    std::vector<Tok> seq;   // in playing order, ends at the drop
    int firstReturn = 0, altPairs = 0, fake2 = 0;
    bool fill = false, thinTail = false, silent1 = false, silent2 = false;
    int P = e >= 0.75 ? 2 : 0;
    if (e >= 0.45) firstReturn = e >= 0.9 ? rng.range (5, 7) : rng.range (2, 4);
    if (e >= 0.6) fill = rng.chance (0.4 + 0.6 * e);
    if (e >= 0.75) { altPairs = rng.range (2, 4); fake2 = rng.range (2, 3); silent1 = true; }
    if (e >= 0.9) { thinTail = true; silent2 = true; }
    const bool altFirst = e >= 0.75 && rng.chance (0.35);
    const int minBreathe = std::max (2, (int) (L * 0.2));
    auto need = [&] { return firstReturn + (fill ? 1 : 0) + altPairs * 2 + R + (silent1 ? 1 : 0) + fake2 + (silent2 ? 1 : 0) + (thinTail ? 2 : 0) + P; };
    while (need() > L - 1 - minBreathe)
    {
        if (altPairs > 1) --altPairs;
        else if (firstReturn > 2) --firstReturn;
        else if (R > 2) --R;
        else if (thinTail) { thinTail = false; silent2 = false; }
        else if (altPairs > 0) altPairs = 0;
        else if (fill) fill = false;
        else if (fake2 > 0) { fake2 = 0; silent1 = false; }
        else if (firstReturn > 0) firstReturn = 0;
        else if (P > 1) --P;
        else if (R > 1) --R;
        else break;
    }
    auto pushReturn = [&] (int n, bool brokenEnd)
    {
        for (int i = 0; i < n; ++i) seq.push_back ({ (brokenEnd && n >= 4 && i >= n - 2 && rng.chance (0.6)) ? 'b' : 'K', 1 });
    };
    auto pushAlt = [&] { for (int i = 0; i < altPairs; ++i) { seq.push_back ({ 'K', 1 }); seq.push_back ({ 'k', 1 }); } };
    if (altFirst) pushAlt();
    if (firstReturn > 0) pushReturn (firstReturn, e >= 0.75);
    if (fill) seq.push_back ({ 'F', 1 });
    if (! altFirst) pushAlt();
    seq.push_back ({ 'R', R });
    if (silent1) seq.push_back ({ 's', 1 });
    if (fake2 > 0) pushReturn (fake2, false);
    if (silent2) seq.push_back ({ 's', 1 });
    if (thinTail) { seq.push_back ({ 'k', 1 }); seq.push_back ({ 'b', 1 }); }
    if (P > 0) seq.push_back ({ 'P', P });
    int total = 0;
    for (auto& t : seq) total += t.n;
    int pos = std::max (1, L - total);
    for (auto& t : seq)
        for (int i = 0; i < t.n && pos < L; ++i) lay[(size_t) pos++] = t.c;
    return lay;
}

std::string followLayout (const Box& b, const std::string& kick, Rng&)
{
    const int L = b.len;
    const double e = b.get ("extreme") / 100.0;
    std::string lay ((size_t) L, '.');
    for (int i = 0; i < L && i < (int) kick.size(); ++i)
    {
        const char c = kick[(size_t) i];
        lay[(size_t) i] = (c == 'K' || c == 'k') ? c : c == 's' ? 's' : '.';
    }
    lay[0] = (lay[0] == 'K' || lay[0] == 'k') ? lay[0] : 'I';
    // a fill or short roll into each of your kick returns
    for (int i = 2; i < L; ++i)
        if ((lay[(size_t) i] == 'K' || lay[(size_t) i] == 'k') && lay[(size_t) i - 1] == '.') lay[(size_t) i - 1] = e >= 0.5 ? 'R' : 'F';
    // the final build into the drop, over bars that are free
    static const int rlOpt[5] = { 0, 2, 4, 6, 8 };
    int R = rlOpt[std::clamp (b.geti ("rollLen"), 0, 4)];
    if (R == 0) R = std::max (2, (int) std::lround (2.0 + 4.0 * e));
    const int P = e >= 0.75 ? 2 : 0;
    for (int i = L - 1, placedP = 0, placedR = 0; i >= 1 && placedR < R; --i)
    {
        if (lay[(size_t) i] != '.' && lay[(size_t) i] != 'F') { if (placedR > 0) break; else continue; }
        if (placedP < P) { lay[(size_t) i] = 'P'; ++placedP; }
        else { lay[(size_t) i] = 'R'; ++placedR; }
    }
    return lay;
}

std::string shapeLayout (const Box& b, const Shape& sh)
{
    const int L = b.len;
    std::string lay ((size_t) L, '.');
    if (sh.bars.empty()) return lay;
    const int n = (int) sh.bars.size();
    for (int i = 0; i < L; ++i)
    {
        // the start and the end of the shape stay put; the middle stretches
        int j;
        if (i < std::min (8, L / 4)) j = std::min (i, n - 1);
        else if (L - i <= std::min (n / 2, L / 2)) j = n - (L - i);
        else j = (int) std::lround ((double) i * (n - 1) / std::max (1, L - 1));
        lay[(size_t) i] = sh.bars[(size_t) std::clamp (j, 0, n - 1)];
    }
    if (lay[0] == '.' || lay[0] == 's') lay[0] = 'I';
    return lay;
}

void renderLayout (Out& o, const Box& b, const std::string& lay, bool followKicks, Rng& rng, const GenOptions& opt)
{
    const int L = b.len;
    const double T = L * 4.0, e = b.get ("extreme") / 100.0;
    const auto lanes = rollLanes (b.geti ("rollLanes"));
    const int v0 = 127 - (int) std::lround (b.get ("velRamp") * 0.9);
    const double rise = b.get ("rise");
    auto isKickBar = [&] (int i) { return i >= 0 && i < L && (lay[(size_t) i] == 'K' || lay[(size_t) i] == 'k' || lay[(size_t) i] == 'b'); };
    double lastRollStart = -1.0;
    for (int i = 0; i < L; ++i)
    {
        const char c = lay[(size_t) i];
        const double bar = i * 4.0;
        switch (c)
        {
            case 'I':
                if (b.geti ("crashStart") == 1) o.add (BK_Crash, bar, 118, 1.0);
                if (! followKicks) o.add (BK_Kick, bar, 120);
                if (b.geti ("fx") == 1) o.add (BK_Down, bar, 100, 4.0);
                break;
            case 'K':
                if (! isKickBar (i - 1)) o.add (BK_Crash, bar, 112, 1.0);
                if (! followKicks) for (int k = 0; k < 4; ++k) o.add (BK_Kick, bar + k, 118);
                if (e >= 0.5) for (int k = 0; k < 4; ++k) o.add (BK_CHat, bar + k + 0.5, 76);
                break;
            case 'k':
                if (! isKickBar (i - 1)) o.add (BK_Crash, bar, 100, 1.0);
                if (! followKicks)
                {
                    for (int k = 0; k < 4; ++k) o.add (BK_KickThin, bar + k, 108);
                    o.add (BK_Kick, bar + 3.75, 88);   // low pickup into the next bar
                }
                break;
            case 'b':
                if (! followKicks)
                {
                    int a = rng.range (0, 3), bb2 = (a + rng.range (1, 3)) % 4;
                    o.add (BK_Kick, bar + a, 116);
                    o.add (BK_Kick, bar + bb2, 116);
                    if (rng.chance (0.5)) o.add (BK_Snare, bar + 2.5, 96);
                }
                break;
            case 'F':
            {
                static const std::vector<double> cand { 1.75, 2.5, 2.75, 3.0, 3.25, 3.5, 3.75 };
                const int nHits = rng.range (4, 5);
                for (int h = 0; h < nHits; ++h)
                {
                    const double p = cand[(size_t) rng.range (0, (int) cand.size() - 1)];
                    o.add (rng.chance (0.6) ? BK_Snare : BK_Kick, bar + p, 96 + rng.range (0, 25));
                }
                break;
            }
            case 'R':
                if (i == 0 || lay[(size_t) i - 1] != 'R')
                {
                    int j = i;
                    while (j < L && lay[(size_t) j] == 'R') ++j;
                    const double a = bar, z = j * 4.0;
                    roll (o, lanes, a, z, e >= 0.6 ? longRollSegs (a, z) : curveSegs (0, a, z), v0, 127, rise);
                    lastRollStart = a;
                }
                break;
            case 'P':
            {
                const bool last = i == L - 1 || lay[(size_t) i + 1] != 'P';
                const int nHits = last ? rng.range (5, 6) : rng.range (2, 3);
                static const std::vector<double> pos { 0.75, 1.25, 1.75, 2.25, 2.5, 2.75, 3.0, 3.25, 3.5 };
                static const int laneSet[4] = { BK_Kick, BK_Snare, BK_Clap, BK_KickThin };
                for (int h = 0; h < nHits; ++h) o.add (laneSet[rng.range (0, 3)], bar + pos[(size_t) rng.range (0, (int) pos.size() - 1)], 98 + rng.range (0, 26));
                break;
            }
            case 's':
                break;
            default:   // breathe
                if (e >= 0.25 && (i + 1) % 4 == 0 && ! followKicks) o.add (BK_KickThin, bar + 3.75, 72);
                break;
        }
        // strip-down hats over the first two bars
        if (b.geti ("hats") == 1 && i < 2 && (c == 'I' || c == '.'))
            for (int s16 = 0; s16 < 16; ++s16)
            {
                const double x = (i * 16 + s16) / 32.0;
                o.add (BK_CHat, bar + s16 * 0.25, lerpi (88, 18, x) + (s16 % 2 ? -10 : 0));
            }
    }
    const double gap = gapBeatsOf (b);
    if (b.geti ("fx") == 1)
    {
        // riser over the final roll; reverse crash ends exactly where the drop (or the gap) starts
        double rStart = lastRollStart >= 0 ? lastRollStart : std::max (0.0, T - 16.0);
        o.add (BK_Riser, rStart, 100, std::max (1.0, T - gap - rStart));
        o.add (BK_RevCrash, std::max (0.0, T - gap - opt.revCrashBeats), 110, opt.revCrashBeats);
    }
    bool hasP = false;
    for (int i = std::max (0, L - 2); i < L; ++i) hasP = hasP || lay[(size_t) i] == 'P';
    if (! hasP) pickup (o, b.geti ("pickup"), T, gap);
    finishBreak (o, b, T, rng, lastRollStart, lanes);
}

// ================================================================ Intro Half
void genIntroHalf (Out& o, const Box& b, Rng& rng)
{
    const double T = b.len * 4.0;
    int zone = b.geti ("buildZone") == 1 ? 4 : b.geti ("buildZone") == 2 ? 8 : (b.len >= 12 ? 8 : 4);
    zone = std::min (zone, b.len);
    const double z0 = T - zone * 4.0;
    const int before = b.geti ("before");
    for (double bar = std::max (0.0, std::floor (b.len / 2.0) * 4.0); bar < z0 - 1e-6; bar += 4.0)
    {
        if (before >= 1) for (double p = 0.5; p < 4.0; p += 1.0) o.add (BK_CHat, bar + p, 70 + rng.range (-5, 5));
        if (before == 2) { o.add (BK_Clap, bar + 1.0, 100); o.add (BK_Clap, bar + 3.0, 104); }
    }
    if (b.geti ("crashZone") == 1) o.add (BK_Crash, z0, 112, 1.0);
    const int v0 = 127 - (int) std::lround (b.get ("velRamp") * 0.9);
    const double rise = b.get ("rise");
    const auto segs = curveSegs (b.geti ("rollCurve"), z0, T);
    std::vector<int> lanes;
    switch (b.geti ("buildType"))
    {
        case 1: lanes = { BK_Clap }; roll (o, lanes, z0, T, segs, v0, 127, rise); break;
        case 2: lanes = { BK_Kick }; roll (o, lanes, z0, T, segs, v0, 127, rise); break;
        case 3:
            lanes = { BK_CHat };
            roll (o, lanes, z0, T, { { z0, 0.5 }, { z0 + std::round ((T - z0) * 0.5), 0.25 } }, 50, 120, 0.0);
            for (double p = z0 + 0.5; p < T; p += 1.0) o.add (BK_OHat, p, lerpi (50, 110, (p - z0) / (T - z0)), 0.5);
            break;
        case 4:
            lanes = { BK_Snare };
            roll (o, lanes, z0, T - 4.0, curveSegs (b.geti ("rollCurve"), z0, T - 4.0), v0, 120, rise);
            for (double p = T - 4.0; p < T; p += 0.25) o.add (BK_Toms, p, lerpi (90, 127, (p - (T - 4.0)) / 4.0), 0.25, kBaseNote + 7 - (int) ((p - (T - 4.0)) * 3.0));
            break;
        default: lanes = { BK_Snare }; roll (o, lanes, z0, T, segs, v0, 127, rise); break;
    }
    pickup (o, b.geti ("pickup"), T, gapBeatsOf (b));
    finishBreak (o, b, T, rng, z0, lanes);
}

// ================================================================ drops
struct Tier { int tier; double thr; };
Tier tierFor (Role r, int style)
{
    const bool ind = style == 1, groove = style == 2, schranz = style == 3;
    if (isKickRole (r)) return { 0, 0.0 };
    switch ((int) r)
    {
        case (int) Role::Kick:       return { 0, 0.0 };
        case (int) Role::ClosedHat:  return { 0, 0.0 };
        case (int) Role::Clap:       return { 0, 0.0 };
        case (int) Role::OpenHat:    return { 1, 0.3 };
        case (int) Role::Rim:        return { 1, ind ? 0.3 : 0.4 };
        case (int) Role::Shaker:     return { 1, groove ? 0.3 : 0.45 };
        case (int) Role::Ride:       return { 2, schranz ? 0.4 : 0.55 };
        case (int) Role::GhostSnare: return { 2, 0.5 };
        case (int) Role::Conga:      return { 2, groove ? 0.4 : 0.65 };
        case (int) Role::Tambourine: return { 3, groove ? 0.5 : 0.7 };
        case (int) Role::Cowbell:    return { 3, groove ? 0.6 : 0.8 };
        case (int) Role::MetalHit:   return { 3, ind ? 0.4 : 0.6 };
        case (int) Role::Stab:       return { 3, 0.5 };
        case (int) Role::HardcoreStab: return { 3, 0.5 };
        case (int) Role::Snare:      return { 2, 0.85 };
        default:               return { 0, 0.0 };
    }
}

// ---------------------------------------------------------------- Screech Riser (from Crowd Operator - Restricted, bars 33-38)
// offsets from the key root: the pump sits a minor third up, the drop-out slides from a tone above to the root,
// the riser climbs a semitone at a time to a semitone under the octave
enum class ScrPhase { Pump, DropOut, Riser, Fall };
static void screechBar (Out& o, int lane, double at, int root, ScrPhase ph, Rng& r, bool variantB)
{
    switch (ph)
    {
        case ScrPhase::Pump:
            for (int b = 0; b < 4; ++b)
            {
                o.add (lane, at + b, 112, 0.375, root + 3);
                if (b > 0 && (! variantB || r.uni() < 0.75)) o.add (lane, at + b + 0.5, 84, 0.25, root + 3);
            }
            break;
        case ScrPhase::DropOut:
            for (int b = 0; b < 4; ++b)
            {
                o.add (lane, at + b, 112, 0.16, root + 2);
                o.add (lane, at + b + 0.16, 108, 0.21, root + 1);
                o.add (lane, at + b + 0.375, 104, 0.5, root);
            }
            break;
        case ScrPhase::Riser:
        {
            // A: Restricted's climb (B4 C5 | A#4 B4 C5 | C5 C#5 D5 | D5 D#5 E5 in F); B: one semitone per 16th, all the way up
            static const double posA[] = { 0.5, 0.75, 1.25, 1.5, 1.75, 2.25, 2.5, 2.75, 3.25, 3.5, 3.75 };
            static const int offA[] = { 6, 7, 5, 6, 7, 7, 8, 9, 9, 10, 11 };
            for (int b = 0; b < 4; ++b) o.add (lane, at + b, 112, 0.2, root + 3);
            for (int k = 0; k < 11; ++k)
                o.add (lane, at + posA[k], 84 + k * 3, 0.2, root + (variantB ? 1 + k : offA[k]));
            break;
        }
        case ScrPhase::Fall:
        {
            // Restricted bar 24: the beat stays, the 16ths in between step down into the breakdown
            static const int offF[] = { 3, 3, 3, 1, 3, 0, 3, -1, -3, 1, -1, -3 };
            int k = 0;
            for (int b = 0; b < 4; ++b)
            {
                o.add (lane, at + b, 112, 0.2, root + 3);
                for (int s = 1; s < 4; ++s, ++k) o.add (lane, at + b + s * 0.25, 90 + (variantB ? r.range (-6, 6) : 0), 0.2, root + offF[k]);
            }
            break;
        }
    }
}

// the phases of a Screech Riser window of w bars: Pump..., Drop-out, Pump, Riser (6 bars: P P P D P R)
static ScrPhase screechPhase (int barInWindow, int w)
{
    if (barInWindow == w - 1) return ScrPhase::Riser;
    if (w == 2) return ScrPhase::DropOut;
    if (barInWindow == w - 3) return ScrPhase::DropOut;
    return ScrPhase::Pump;
}

// ---------------------------------------------------------------- Acid
// notes for one box: lane is the lane number in this box's lane space; root is the lane's key note (drops) or
// kBaseNote (breakdowns, where notes are relative); loopNote is the note that plays a loop at its own pitch (C3)
struct AcidOut { std::vector<int> responseBars; std::vector<std::vector<int>> lineBar; };
static AcidOut genAcid (Out& o, const Box& b, int lane, int root, int loopNote, int scale, bool endsHere, uint32_t seed)
{
    AcidOut res;
    const int style = b.geti ("acidStyle"), cr = b.geti ("acidCR");
    const int len = b.geti ("acidLen") > 0 ? std::min (b.len, b.geti ("acidLen")) : b.len;
    const int A = cr == 0 ? 0 : (cr == 3 ? 8 : cr == 2 ? 8 : 4), R = cr == 0 ? 0 : (cr == 2 ? 4 : cr == 3 ? 8 : 4);
    auto kind = [&] (int bar)   // 0 acid, 1 gap, 2 screech answers
    {
        if (A == 0) return 0;
        const int p = bar % (A + R);
        return p < A - 1 ? 0 : p == A - 1 ? 1 : 2;
    };
    const bool climb = b.geti ("acidClimb") == 1 && (endsHere || b.geti ("acidLen") > 0) && len >= 4;
    auto climbStep = [&] (int bar) { return climb && bar >= len - 3 ? bar - (len - 3) + 1 : 0; };   // 1..3 in the last 3 bars
    // the line: a 16-step 303 pattern from the box's dice, varied every 4 bars
    Rng r (seed);
    const auto& sc = scaleSteps (scale);
    std::vector<int> pool { 0, 0, 0, 12, sc[2], sc[4], sc[6], sc[3] };
    std::vector<std::vector<std::array<int, 4>>> pats (2, std::vector<std::array<int, 4>> (16));
    for (auto& pt : pats)
        for (int s = 0; s < 16; ++s)
            pt[(size_t) s] = { r.uni() < 0.72 ? 1 : 0, pool[(size_t) r.range (0, (int) pool.size() - 1)], r.uni() < 0.3 ? 1 : 0, r.uni() < 0.2 ? 1 : 0 };
    static const int climbOff[4] = { 0, 3, 7, 12 };
    int runStart = -1;
    auto flushLoop = [&] (int from, int to)   // Loop / Phrase notes over acid bars [from, to)
    {
        if (from < 0 || to <= from) return;
        if (style == 0) o.add (lane, from * 4.0, 104, (to - from) * 4.0 - 0.05, loopNote);
        else for (int bar = from; bar < to; bar += 4) o.add (lane, bar * 4.0, 104, std::min (4, to - bar) * 4.0 - 0.05, loopNote);
    };
    for (int bar = 0; bar < len; ++bar)
    {
        const int k = kind (bar), cs = climbStep (bar);
        if (k == 2) res.responseBars.push_back (bar);
        if (style == 2)
        {
            if (k != 0) continue;
            const auto& pt = pats[(size_t) ((bar / 4) % 2)];
            std::vector<int> offs;
            for (int s = 0; s < 16; ++s)
            {
                const auto& st = pt[(size_t) s];
                if (! st[0]) continue;
                const int off = st[1] + climbOff[cs];
                o.add (lane, bar * 4.0 + s * 0.25, st[2] ? 120 : 92, st[3] ? 0.32 : 0.2, root + off);
                offs.push_back (off);
            }
            res.lineBar.push_back (offs);
            continue;
        }
        // Loop / Phrase: runs of acid bars; the climb bars get their own notes, a step higher each bar
        const bool plain = k == 0 && cs == 0;
        if (plain && runStart < 0) runStart = bar;
        if (! plain) { flushLoop (runStart, bar); runStart = -1; }
        if (k == 0 && cs > 0) o.add (lane, bar * 4.0, 108, 3.95, loopNote + climbOff[cs]);
    }
    flushLoop (runStart, len);
    return res;
}

// the Vocal lane: Section (a long C3 note per vocal section, for a vocal loop or phrase), Shots (a shot on beats 1
// and 3 of each vocal bar) or Fill (shots in the pauses). On learned tracks it plays the bars where vocals were heard.
static void genVocal (Out& o, const Song& song, const Box& b, int lane, int note, const std::vector<bool>& quiet)
{
    const int style = b.geti ("vocalStyle");
    const bool learnedTrack = ! song.scratch() && (int) song.learned.size() >= b.start + b.len;
    std::vector<bool> on ((size_t) b.len, false);
    for (int i = 0; i < b.len; ++i)
    {
        if (style == 2) on[(size_t) i] = learnedTrack ? song.learned[(size_t) (b.start + i)].gap || song.learned[(size_t) (b.start + i)].vocal
                                                      : (i < (int) quiet.size() && quiet[(size_t) i]);
        else on[(size_t) i] = learnedTrack ? song.learned[(size_t) (b.start + i)].vocal : true;
    }
    for (int i = 0; i < b.len;)
    {
        if (! on[(size_t) i]) { ++i; continue; }
        int e = i;
        while (e + 1 < b.len && on[(size_t) e + 1]) ++e;
        if (style == 0) o.add (lane, i * 4.0, 104, (e - i + 1) * 4.0 - 0.05, note);
        else for (int q = i; q <= e; ++q) { o.add (lane, q * 4.0, 110, 1.5, note); o.add (lane, q * 4.0 + 2.0, 100, 1.5, note); }
        i = e + 1;
    }
}

// screech stabs scattered after the acid: sparse and high, denser and climbing towards the drop, the last bar left empty
static void genScatter (Out& o, int lane, int root, int fromBar, int toBar, uint32_t seed)
{
    Rng r (seed);
    const int last = toBar - 1;   // empty
    const int span = std::max (1, last - fromBar);
    for (int bar = fromBar; bar < last; ++bar)
    {
        const double p = (double) (bar - fromBar + 1) / span;   // 0..1 through the section
        const int hits = 1 + (int) std::lround (p * p * 6.0);
        std::set<int> steps;
        while ((int) steps.size() < hits) steps.insert (r.range (0, 15));
        int k = 0;
        for (int s : steps)
        {
            const int up = 12 + (int) std::lround (p * 12.0) + (p > 0.7 ? k : 0);   // climbs up to two octaves over the root
            o.add (lane, bar * 4.0 + s * 0.25, 96 + (int) std::lround (p * 24.0), 0.2, root + up);
            ++k;
        }
    }
}

struct Ctx
{
    double energy = 0.7;
    int groupOffset = 0, groupLen = 8, indexInGroup = 0;
    bool afterBreak = false, afterBigBreak = false, beforeBreak = false, beforeDrop = false, isMain = false, scratch = false;
    bool acidContinues = false;   // the next box has the Acid lane IN too
    int scale = 0;
};

// 16-step pattern for one role in one bar. vel: x accent, o normal, g ghost
const char* patternFor (Role r, int style, int variant, double energy)
{
    const bool B = variant % 2 == 1;
    switch ((int) r)
    {
        case (int) Role::Kick: return "x...x...x...x...";
        case (int) Role::ClosedHat:
            if (style == 3) return B ? "goxogoxxgoxogoxo" : "goxogoxogoxogoxo";
            if (style == 1) return B ? "..x.o.x...x.o.xo" : "..x...x.o.x...xo";
            if (style == 2) return B ? "o.xoo.xoo.xoo.xg" : "o.xo..xoo.xo..xo";
            return (B || energy > 0.85) ? "goxogoxogoxogoxo" : "..x...x...x...x.";
        case (int) Role::OpenHat:    return B ? "..x...x...x...xo" : "..x...x...x.....";
        case (int) Role::Ride:       return B ? "x...o...x...o.o." : "o.o.o.o.o.o.o.o.";
        case (int) Role::Clap:
            if (style == 3 && energy > 0.8) return B ? "....x.......x..x" : "....x.......x...";
            if (style == 2) return B ? "....x.......x.g." : "....x.......x...";
            return B ? "....x.......x..g" : "....x.......x...";
        case (int) Role::Snare:      return "............x...";
        case (int) Role::Rim:        return B ? "...o...o.o....o." : ".o.....o...o.o..";
        case (int) Role::Shaker:     return "gogogogogogogogo";
        case (int) Role::Conga:      return B ? "o..o..o...o.o..." : "..o..o....o..o..";
        case (int) Role::Cowbell:    return B ? ".......o.....o.." : "...o......o.....";
        case (int) Role::Tambourine: return "..o...o...o...o.";
        default:               return "................";
    }
}

// the standard groove for one bar of a lane: (beat in bar, velocity, note offset, length)
struct Hit { double beat; int vel; int off; double len; };
std::vector<Hit> standardBar (Role r, int bar, bool hat16)
{
    std::vector<Hit> h;
    auto steps = [&] (std::initializer_list<int> st, int vel, double len = 0.25, int off = 0) { for (int x : st) h.push_back ({ x * 0.25, vel, off, len }); };
    switch ((int) r)
    {
        case (int) Role::Kick:       steps ({ 0, 4, 8, 12 }, 120); break;
        case (int) Role::KickThin:   steps ({ 0, 4, 8, 12 }, 100); break;
        case (int) Role::Clap:       steps ({ 4, 12 }, 112); break;
        case (int) Role::Snare:      steps ({ 4, 12 }, 100); break;
        case (int) Role::ClosedHat:
            if (hat16) for (int x = 0; x < 16; ++x) h.push_back ({ x * 0.25, x % 4 == 2 ? 110 : 78, 0, 0.25 });
            else steps ({ 2, 6, 10, 14 }, 100);
            break;
        case (int) Role::OpenHat:    steps ({ 2, 6, 10, 14 }, 100, 0.5); break;
        case (int) Role::Ride:       steps ({ 0, 4, 8, 12 }, 84); break;
        case (int) Role::GhostSnare: steps ({ 5, 15 }, 48); break;
        case (int) Role::Rim:        steps ({ 3, 11 }, 92); break;
        case (int) Role::Shaker:     for (int x = 0; x < 16; ++x) h.push_back ({ x * 0.25, x % 2 ? 70 : 52, 0, 0.25 }); break;
        case (int) Role::Conga:      h.push_back ({ 1.5, 92, 0, 0.25 }); h.push_back ({ 3.5, 92, -5, 0.25 }); break;
        case (int) Role::Cowbell:    steps ({ 6, 14 }, 90); break;
        case (int) Role::Tambourine: steps ({ 2, 6, 10, 14 }, 80); break;
        case (int) Role::MetalHit:   if (bar % 2 == 0) steps ({ 8 }, 100); break;
        case (int) Role::Toms:       if (bar % 2 == 1) { h.push_back ({ 3.0, 108, 5, 0.25 }); h.push_back ({ 3.25, 108, 2, 0.25 }); h.push_back ({ 3.5, 110, -2, 0.25 }); h.push_back ({ 3.75, 112, -5, 0.25 }); } break;
        case (int) Role::Crash:      if (bar % 4 == 0) steps ({ 0 }, 112, 1.0); break;
        case (int) Role::Impact:     if (bar == 0) steps ({ 0 }, 120, 2.0); break;
        case (int) Role::Stab:       if (bar % 2 == 0) steps ({ 6 }, 108, 0.5); break;
        case (int) Role::HardcoreStab: if (bar % 2 == 0) steps ({ 0, 10 }, 112, 0.25); break;
        case (int) Role::Bass:       steps ({ 2, 6, 10, 14 }, 110, 0.25); break;
        case (int) Role::MidBass:    steps ({ 2, 6, 10, 14 }, 104, 0.25); break;
        case (int) Role::BassPunchy: steps ({ 2, 6, 10, 14 }, 112, 0.19); break;
        case (int) Role::Riser:      if (bar % 8 == 4) steps ({ 0 }, 96, 16.0); break;
        case (int) Role::RevCrash:   if (bar % 4 == 3) steps ({ 0 }, 104, 4.0); break;
        case (int) Role::Downlifter: if (bar % 4 == 0) steps ({ 0 }, 96, 4.0); break;
        default: break;
    }
    return h;
}

void genDrop (Out& o, const Song& song, const Box& b, const Ctx& c)
{
    const int style = b.geti ("style");
    const double e = c.energy, variation = b.get ("variation") / 100.0, fills = b.get ("fills") / 100.0, stabs = b.get ("stabs") / 100.0;
    static const int rates[3] = { 4, 8, 16 };
    int rate = rates[std::clamp (b.geti ("buildRate"), 0, 2)];
    if (b.type == BoxType::IntroFull) rate = std::max (rate, 8);
    const bool outro = b.type == BoxType::Outro;
    Rng rng (b.seed);
    const int baseVariant = c.indexInGroup + (int) (b.seed & 1u);
    const std::set<int> diced = diceLaneChoice (song, b, e);
    const bool diceOn = b.geti ("diceLanes") == 1;
    for (size_t li = 0; li < song.dropLanes.size(); ++li)
    {
        const DropLane& lane = song.dropLanes[li];
        if (! lane.enabled) continue;
        const Role r = lane.role;
        const int L = (int) li;
        if (isKickRole (r))
        {
            // the section's Kick choice picks the lane: Primary, Secondary, or Rolling (Kick Third + the rolling hits)
            const int sel = b.geti ("kick");
            const bool active = (sel == 0 && r == Role::Kick) || (sel == 1 && r == Role::KickSecondary) || (sel == 2 && (r == Role::KickThird || r == Role::KickRolling));
            if (! active) continue;
            if (r == Role::KickRolling)
            {
                const auto steps = rollingSteps (b.geti ("rollPattern"));
                for (int bar = 0; bar < b.len; ++bar)
                    for (auto& st : steps) o.add (L, bar * 4.0 + st.first * 0.25, st.second, 0.25, lane.note);
                continue;
            }
            for (int bar = 0; bar < b.len; ++bar)
                for (int k = 0; k < 4; ++k) o.add (L, bar * 4.0 + k, 120, 0.25, lane.note);
            continue;
        }
        if (r == Role::VocalChop) continue;   // an empty lane for now
        if (r == Role::KickTop) continue;     // layered on the kicks afterwards (Kick Top: Layer)
        if (r == Role::Noise) continue;       // the lead-in swell and the tail (added on their own)
        if (r == Role::Vocal)
        {
            if (! b.include.count (lane.uid)) continue;
            std::vector<bool> quiet ((size_t) b.len, false);
            if (b.len > 0) quiet[(size_t) b.len - 1] = true;   // Fill in a drop: the last bar, into what comes next
            genVocal (o, song, b, L, lane.note, quiet);
            continue;
        }
        if (r == Role::Acid)
        {
            if (! b.include.count (lane.uid)) continue;
            const auto res = genAcid (o, b, L, lane.note, kBaseNote, c.scale, ! c.acidContinues, mix32 (b.seed, (uint32_t) lane.uid * 41u + 9u));
            // call & response: the screech answers on the Screech Stab lane
            int stabL = -1;
            for (size_t k = 0; k < song.dropLanes.size(); ++k) if (song.dropLanes[k].enabled && song.dropLanes[k].role == Role::Stab) { stabL = (int) k; break; }
            if (stabL >= 0)
            {
                Rng rr (b.seed);
                for (int bar : res.responseBars)
                {
                    const int sn = song.dropLanes[(size_t) stabL].note;
                    if (b.geti ("acidStyle") == 2 && ! res.lineBar.empty())
                    {
                        const auto& offs = res.lineBar.back();
                        for (size_t q = 0; q < offs.size() && q < 16; ++q) o.add (stabL, bar * 4.0 + (double) q * (16.0 / (double) offs.size()) * 0.25, 100, 0.2, sn + offs[q]);
                    }
                    else screechBar (o, stabL, bar * 4.0, sn, ScrPhase::Pump, rr, false);
                }
            }
            continue;
        }
        if (r == Role::Rumble)
        {
            // rumble triggers: every beat on the root (the pumping comes from your sidechain in Ableton)
            for (int bar = 0; bar < b.len; ++bar)
                for (int k = 0; k < 4; ++k) o.add (L, bar * 4.0 + k, 110, 0.25, lane.note);
            continue;
        }
        if (r == Role::ScreechRiser)
        {
            // IN only: tension at the end of the drop - Fall into a breakdown, Climb into another drop
            if (! b.include.count (lane.uid) || b.len < 1) continue;
            Rng sr (mix32 (b.seed, (uint32_t) lane.uid * 29u + 5u));
            const bool varB = (b.seed >> 3) & 1u;
            const int bars = std::min (b.len, 1 + b.geti ("srTension"));
            for (int k = 0; k < bars; ++k)
            {
                const int bar = b.len - bars + k;
                const bool last = k == bars - 1;
                const ScrPhase ph = ! last ? ScrPhase::Pump : (c.beforeDrop ? ScrPhase::Riser : ScrPhase::Fall);
                screechBar (o, L, bar * 4.0, lane.note, ph, sr, varB);
            }
            continue;
        }
        if (isBassRole (r))
        {
            // off-beat bass under the kick, in every bar a kick plays (every bar of a drop)
            for (int bar = 0; bar < b.len; ++bar)
                for (auto& h : standardBar (r, bar, true)) o.add (L, bar * 4.0 + h.beat, h.vel, h.len, lane.note);
            continue;
        }
        Rng lr (mix32 (b.seed, (uint32_t) lane.uid * 7u + 3u));
        const int note = lane.note;
        const Tier t = tierFor (r, style);
        const bool marker = isMarkerRole (r);
        // IN: plays from bar 1 whatever the energy or tier, and stays to the end of an outro.
        // Dice lanes: the dice picks which optional lanes play; picked lanes come in from bar 1 too.
        const bool inTick = b.include.count (lane.uid) > 0;
        if (diceOn && ! inTick && isDiceOptional (r) && ! diced.count ((int) li)) continue;
        const bool forceIn = inTick || (diceOn && diced.count ((int) li) > 0);
        if (inTick && r == Role::Toms)
        {
            for (int bar = 0; bar < b.len; ++bar)
                for (auto& h : standardBar (r, c.groupOffset + bar, true)) o.add (L, bar * 4.0 + h.beat, h.vel, h.len, note + h.off);
            continue;
        }
        if (b.standard.count (lane.uid))
        {
            // standard groove: fixed pattern, still following the build-up, the energy and the outro
            const bool hat16 = b.geti ("hatStd") == 0;
            if (r == Role::Impact) { if (c.afterBreak || c.indexInGroup == 0) o.add (L, 0.0, 120, 2.0, note); continue; }
            if (r == Role::Crash && (c.afterBreak || (c.indexInGroup == 0 && b.start > 0))) o.add (L, 0.0, 118, 1.0, note);
            if (! marker && e < t.thr && ! forceIn) continue;
            for (int bar = 0; bar < b.len; ++bar)
            {
                const int gbar = c.groupOffset + bar;
                if (outro)
                {
                    static const double exitFrac[4] = { 0.9, 0.75, 0.5, 0.25 };
                    if (! inTick && ! marker && gbar >= (int) std::lround (c.groupLen * exitFrac[std::clamp (t.tier, 0, 3)])) continue;
                }
                else if (! marker && ! forceIn && gbar < t.tier * rate) continue;
                if (b.type == BoxType::IntroFull && r == Role::Clap && gbar < 8 && ! forceIn) continue;
                for (auto& h : standardBar (r, gbar, hat16))
                    if (! (r == Role::Crash && bar == 0 && h.beat == 0.0 && (c.afterBreak || (c.indexInGroup == 0 && b.start > 0))))
                        o.add (L, bar * 4.0 + h.beat, h.vel, h.len, note + h.off);
            }
            continue;
        }
        // ---- markers
        if (r == Role::Crash)
        {
            if (c.afterBreak || (c.indexInGroup == 0 && b.start > 0)) o.add (L, 0.0, 118, 1.0, note);
            const int every = e >= 0.6 ? 8 : 16;
            for (int bar = 1; bar < b.len; ++bar)
                if ((c.groupOffset + bar) % every == 0) o.add (L, bar * 4.0, 104, 1.0, note);
            if (outro) o.add (L, 0.0, 100, 1.0, note);
            continue;
        }
        if (r == Role::Impact)
        {
            if (c.afterBigBreak || (c.isMain && c.indexInGroup == 0)) o.add (L, 0.0, 120, 2.0, note);
            continue;
        }
        if (r == Role::Toms)
        {
            // toms only in fills (see below)
        }
        if (r == Role::HardcoreStab)
        {
            // hardcore kick stabs: a hit on the 1 every 4 bars at low energy, more stab rhythms as energy rises
            if (! forceIn && (stabs <= 0.0 || e < t.thr || b.type == BoxType::IntroFull)) continue;
            for (int bar = 0; bar < b.len; ++bar)
            {
                const int gbar = c.groupOffset + bar;
                if (! outro && ! forceIn && gbar < t.tier * rate) continue;
                if (outro && ! inTick && bar >= b.len / 2) continue;
                Rng pr (mix32 (b.seed, (uint32_t) gbar * 53u + (uint32_t) lane.uid));
                const double busy = std::clamp ((e - 0.5) * 2.0, 0.0, 1.0) * std::max (stabs, forceIn ? 0.4 : 0.0) * 1.6;
                if (gbar % 4 == 0) o.add (L, bar * 4.0, 118, 0.25, note);
                static const std::vector<std::vector<int>> rhythms { { 10 }, { 3, 6 }, { 10, 14 }, { 6, 7 }, { 13, 14, 15 }, { 2, 10 } };
                if (pr.uni() < busy)
                {
                    const auto& rh = rhythms[(size_t) pr.range (0, (int) rhythms.size() - 1)];
                    for (int st : rh) o.add (L, bar * 4.0 + st * 0.25, 100 + pr.range (0, 18), 0.25, note);
                }
            }
            continue;
        }
        if (r == Role::Stab)
        {
            if (! forceIn && (stabs <= 0.0 || e < t.thr || b.type == BoxType::IntroFull)) continue;
            for (int ph = 0; ph * 4 < b.len; ++ph)
            {
                const int gbar = c.groupOffset + ph * 4;
                if (! outro && ! forceIn && gbar < t.tier * rate) continue;
                if (outro && ! inTick && ph * 4 >= b.len / 2) continue;
                static const std::vector<std::pair<int, int>> cand { { 1, 6 }, { 1, 14 }, { 3, 11 }, { 3, 6 }, { 2, 14 }, { 3, 14 } };
                const int n = 1 + (int) std::lround (std::max (stabs, forceIn ? 0.4 : 0.0) * 3.0);
                Rng pr (mix32 (b.seed, (uint32_t) ph * 31u + (uint32_t) lane.uid));
                for (int k = 0; k < n; ++k)
                {
                    const auto& cp = cand[(size_t) pr.range (0, (int) cand.size() - 1)];
                    const int bar = ph * 4 + cp.first;
                    if (bar < b.len) o.add (L, bar * 4.0 + cp.second * 0.25, 100 + pr.range (0, 20), 0.5, note + (pr.chance (0.3) ? 12 : 0));
                }
            }
            continue;
        }
        if (marker) continue;
        // ---- grooves
        if (e < t.thr && ! forceIn) continue;
        for (int bar = 0; bar < b.len; ++bar)
        {
            const int gbar = c.groupOffset + bar;
            if (outro)
            {
                if (! inTick)
                {
                    static const double exitFrac[4] = { 0.9, 0.75, 0.5, 0.25 };
                    if (gbar >= (int) std::lround (c.groupLen * exitFrac[std::clamp (t.tier, 0, 3)])) continue;
                }
            }
            else if (gbar < t.tier * rate && ! forceIn) continue;
            if (b.type == BoxType::IntroFull && r == Role::Clap && gbar < 8 && ! forceIn) continue;
            {
                // standard first: most bars play the lane's standard groove; Variation brings in changes, mostly at the phrase ends
                const bool phraseEnd = gbar % 4 == 3;
                Rng vr (mix32 (b.seed, (uint32_t) gbar * 977u + (uint32_t) lane.uid * 13u));
                const double vchance = variation * (phraseEnd ? 1.6 : 0.5);
                if (r != Role::GhostSnare && r != Role::MetalHit && vr.uni() >= vchance)
                {
                    if (r == Role::Snare && gbar % 2 == 0) continue;   // the snare backs the clap every other bar
                    for (auto& h : standardBar (r, gbar, b.geti ("hatStd") == 0)) o.add (L, bar * 4.0 + h.beat, std::clamp (h.vel + lr.range (-3, 3), 1, 127), h.len, note + h.off);
                    continue;
                }
            }
            int variant = baseVariant + ((variation > 0.3 && (gbar / 8) % 2 == 1) ? 1 : 0) + ((variation > 0.7 && gbar >= 16) ? 1 : 0);
            const char* pat = patternFor (r, style, variant, e);
            for (int st = 0; st < 16; ++st)
            {
                const char ch = pat[st];
                if (ch == '.') continue;
                int vel = ch == 'x' ? 116 : ch == 'o' ? 94 : 56;
                if (r == Role::Kick) vel = 120;
                if (r == Role::Shaker || r == Role::Ride) vel -= 14;
                int nn = note;
                if (r == Role::Conga) { static const int off[4] = { 0, -5, 0, 2 }; nn = note + off[(st / 2) % 4]; }
                if (r == Role::Snare && gbar % 2 == 0) continue;   // snare backs the clap every other bar
                o.add (L, bar * 4.0 + st * 0.25, vel + lr.range (-4, 4), r == Role::OpenHat ? 0.5 : 0.25, nn);
            }
            if (r == Role::GhostSnare)
            {
                static const std::vector<int> cand { 3, 7, 9, 11, 14, 15 };
                Rng pr (mix32 (b.seed, (uint32_t) (gbar / 4) * 13u + (uint32_t) lane.uid));
                const int n = pr.range (2, 4);
                for (int k = 0; k < n; ++k) o.add (L, bar * 4.0 + cand[(size_t) pr.range (0, (int) cand.size() - 1)] * 0.25, 40 + pr.range (0, 18), 0.25, note);
            }
            if (r == Role::MetalHit)
            {
                if (style == 1) o.add (L, bar * 4.0 + (gbar % 2 ? 3.5 : 1.5), 100, 0.25, note);
                else if (gbar % 2 == 1) o.add (L, bar * 4.0 + 1.5, 96, 0.25, note);
            }
            // small variations: move or add a hit now and then
            if (variation > 0 && (r == Role::ClosedHat || r == Role::Rim || r == Role::Shaker || r == Role::Conga) && lr.chance (variation * 0.2))
                o.add (L, bar * 4.0 + lr.range (0, 15) * 0.25, 60, 0.25, note);
        }
    }
    // ---- fills at phrase ends and before a break
    auto laneOf = [&] (Role r) { for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].enabled && song.dropLanes[i].role == r) return (int) i; return -1; };
    int snareL = laneOf (Role::Snare), tomsL = laneOf (Role::Toms), clapL = laneOf (Role::Clap);
    auto isStd = [&] (int li) { return li >= 0 && b.standard.count (song.dropLanes[(size_t) li].uid) > 0; };
    if (isStd (snareL)) snareL = -1;
    if (isStd (tomsL)) tomsL = -1;
    if (isStd (clapL)) clapL = -1;
    const double fillAmt = b.type == BoxType::IntroFull ? fills * 0.5 : outro ? fills * 0.5 : fills;
    for (int bar = 0; bar < b.len; ++bar)
    {
        const int gbar = c.groupOffset + bar;
        const bool phraseEnd = gbar % 8 == 7, boxEnd = bar == b.len - 1 && c.beforeBreak;
        if (! (phraseEnd || boxEnd)) continue;
        if (b.type == BoxType::IntroFull && bar < b.len - 1) continue;
        Rng fr (mix32 (b.seed, (uint32_t) gbar * 101u + 17u));
        if (! fr.chance (boxEnd ? std::max (fillAmt, 0.5) : fillAmt)) continue;
        const double a = bar * 4.0 + (fillAmt >= 0.8 ? 2.0 : 3.0);
        const int kind = fr.range (0, 2);
        if (kind == 0 && snareL >= 0)
        {
            for (double p = a; p < bar * 4.0 + 4.0 - 1e-6; p += 0.25) o.add (snareL, p, lerpi (80, 124, (p - a) / (bar * 4.0 + 4.0 - a)), 0.25, song.dropLanes[(size_t) snareL].note);
            o.fills.push_back ({ snareL, a, bar * 4.0 + 4.0 });
        }
        else if (kind == 1 && tomsL >= 0)
        {
            for (int i = 0; i < 4; ++i) o.add (tomsL, bar * 4.0 + 3.0 + i * 0.25, 110, 0.25, song.dropLanes[(size_t) tomsL].note + 5 - i * 3);
            o.fills.push_back ({ tomsL, bar * 4.0 + 3.0, bar * 4.0 + 4.0 });
        }
        else
        {
            // drop-out: hats and percussion stop for the last beat, a clap answers on the last 16th
            const double s0 = bar * 4.0 + 3.0, s1 = bar * 4.0 + 4.0;
            o.removeIf ([&] (const Note& n)
            {
                const Role r = song.dropLanes[(size_t) n.lane].role;
                return ! isStd (n.lane) && n.beat >= s0 && n.beat < s1 && (r == Role::ClosedHat || r == Role::OpenHat || r == Role::Ride || r == Role::Shaker || r == Role::Tambourine);
            });
            if (clapL >= 0) { o.add (clapL, s1 - 0.25, 110, 0.25, song.dropLanes[(size_t) clapL].note); o.fills.push_back ({ clapL, s1 - 0.25, s1 }); }
            for (size_t li = 0; li < song.dropLanes.size(); ++li)
            {
                const Role r = song.dropLanes[li].role;
                if (! isStd ((int) li) && (r == Role::ClosedHat || r == Role::OpenHat || r == Role::Ride || r == Role::Shaker || r == Role::Tambourine))
                    o.fills.push_back ({ (int) li, s0, s1 });
            }
        }
    }
    // ---- swing and humanise
    const double swing = b.get ("swing") / 100.0, hum = b.get ("humanize") / 100.0;
    for (auto& n : o.v)
    {
        const Role r = song.dropLanes[(size_t) n.lane].role;
        if (r == Role::Crash || r == Role::Impact) continue;
        const double frac = n.beat - std::floor (n.beat);
        if (swing > 0 && (std::abs (frac - 0.25) < 1e-6 || std::abs (frac - 0.75) < 1e-6)) n.beat += swing * 0.25 * 0.66;
        if (hum > 0 && ! isKickRole (r) && ! isBassRole (r) && r != Role::ScreechRiser && r != Role::Rumble && r != Role::Acid && r != Role::Vocal)
        {
            if (isStd (n.lane))
            {
                Rng sr (mix32 ((uint32_t) song.dropLanes[(size_t) n.lane].uid * 977u, (uint32_t) std::lround (n.beat * 16.0)));
                n.vel = std::clamp (n.vel + (int) std::lround ((sr.uni() - 0.5) * 2.0 * hum * 14.0), 1, 127);
                continue;
            }
            n.vel = std::clamp (n.vel + (int) std::lround ((rng.uni() - 0.5) * 2.0 * hum * 14.0), 1, 127);
            if (n.beat > 0.01) n.beat += (rng.uni() - 0.5) * 2.0 * hum * 0.01;
        }
    }
}

// ================================================================ mix check: every drop lane at once, for balancing
void genMixCheck (Out& o, const Song& song, const Box& b)
{
    const double variation = b.get ("variation") / 100.0, swing = b.get ("swing") / 100.0, hum = b.get ("humanize") / 100.0;
    const bool hat16 = b.geti ("hatStd") == 0;
    const int style = b.geti ("style");
    for (size_t li = 0; li < song.dropLanes.size(); ++li)
    {
        const DropLane& lane = song.dropLanes[li];
        if (! lane.enabled) continue;
        const Role r = lane.role;
        if (isBassRole (r))
        {
            for (int bar = 0; bar < b.len; ++bar)
                for (auto& h : standardBar (r, bar, true)) o.add ((int) li, bar * 4.0 + h.beat, h.vel, h.len, lane.note);
            continue;
        }
        if (r == Role::Rumble)
        {
            for (int bar = 0; bar < b.len; ++bar)
                for (int k = 0; k < 4; ++k) o.add ((int) li, bar * 4.0 + k, 110, 0.25, lane.note);
            continue;
        }
        if (r == Role::VocalChop) continue;   // an empty lane for now
        if (r == Role::KickTop)
        {
            for (int bar = 0; bar < b.len; ++bar)
                for (int k = 0; k < 4; ++k) o.add ((int) li, bar * 4.0 + k, 112, 0.25, lane.note);
            continue;
        }
        if (r == Role::Noise) { o.add ((int) li, 0.0, 100, std::max (1.0, b.len * 4.0 - 0.05), lane.note); continue; }
        if (r == Role::Acid || r == Role::Vocal)
        {
            o.add ((int) li, 0.0, 104, b.len * 4.0 - 0.05, kBaseNote);   // your acid loop / vocal all through (C3: at its own pitch)
            continue;
        }
        if (r == Role::ScreechRiser)
        {
            // the pump all through, so its level can be set against the rest
            Rng sr (b.seed);
            for (int bar = 0; bar < b.len; ++bar) screechBar (o, (int) li, bar * 4.0, lane.note, ScrPhase::Pump, sr, false);
            continue;
        }
        if (isKickRole (r))
        {
            // the kicks take turns, 2 bars each: Primary, Secondary, Third + Rolling
            const auto roll = rollingSteps (b.geti ("rollPattern"));
            for (int bar = 0; bar < b.len; ++bar)
            {
                const int turn = (bar / 2) % 3;
                const bool on = (turn == 0 && r == Role::Kick) || (turn == 1 && r == Role::KickSecondary) || (turn == 2 && (r == Role::KickThird || r == Role::KickRolling));
                if (! on) continue;
                if (r == Role::KickRolling) for (auto& st : roll) o.add ((int) li, bar * 4.0 + st.first * 0.25, st.second, 0.25, lane.note);
                else for (int k = 0; k < 4; ++k) o.add ((int) li, bar * 4.0 + k, 120, 0.25, lane.note);
            }
            continue;
        }
        const bool std = variation <= 0.0 || b.standard.count (lane.uid) > 0;
        const bool marker = r == Role::Crash || r == Role::Impact || r == Role::Toms || r == Role::Riser || r == Role::RevCrash || r == Role::Downlifter
                            || r == Role::Stab || r == Role::HardcoreStab || r == Role::MetalHit || r == Role::KickThin;
        Rng lr (std ? mix32 ((uint32_t) lane.uid * 977u, 5u) : mix32 (b.seed, (uint32_t) lane.uid * 7u + 3u));
        for (int bar = 0; bar < b.len; ++bar)
        {
            if (std || marker)
            {
                for (auto& h : standardBar (r, bar, hat16)) o.add ((int) li, bar * 4.0 + h.beat, h.vel, h.len, lane.note + h.off);
                continue;
            }
            const int variant = (int) (b.seed & 1u) + ((variation > 0.3 && (bar / 4) % 2 == 1) ? 1 : 0);
            const char* pat = patternFor (r, style, variant, 1.0);
            for (int st = 0; st < 16; ++st)
            {
                const char ch = pat[st];
                if (ch == '.') continue;
                int vel = ch == 'x' ? 116 : ch == 'o' ? 94 : 56;
                if (r == Role::Kick) vel = 120;
                if (r == Role::Shaker || r == Role::Ride) vel -= 14;
                int nn = lane.note;
                if (r == Role::Conga) { static const int off[4] = { 0, -5, 0, 2 }; nn = lane.note + off[(st / 2) % 4]; }
                o.add ((int) li, bar * 4.0 + st * 0.25, vel, r == Role::OpenHat ? 0.5 : 0.25, nn);
            }
            if (r == Role::GhostSnare)
            {
                static const std::vector<int> cand { 3, 7, 9, 11, 14, 15 };
                const int n = lr.range (2, 4);
                for (int k = 0; k < n; ++k) o.add ((int) li, bar * 4.0 + cand[(size_t) lr.range (0, (int) cand.size() - 1)] * 0.25, 40 + lr.range (0, 18), 0.25, lane.note);
            }
            if ((r == Role::ClosedHat || r == Role::Rim || r == Role::Shaker || r == Role::Conga) && lr.chance (variation * 0.2))
                o.add ((int) li, bar * 4.0 + lr.range (0, 15) * 0.25, 60, 0.25, lane.note);
        }
    }
    Rng rng (b.seed);
    for (auto& n : o.v)
    {
        const Role r = song.dropLanes[(size_t) n.lane].role;
        if (r == Role::Crash || r == Role::Impact) continue;
        const double frac = n.beat - std::floor (n.beat);
        if (swing > 0 && (std::abs (frac - 0.25) < 1e-6 || std::abs (frac - 0.75) < 1e-6)) n.beat += swing * 0.25 * 0.66;
        if (hum > 0 && ! isKickRole (r) && ! isBassRole (r) && r != Role::ScreechRiser && r != Role::Rumble) n.vel = std::clamp (n.vel + (int) std::lround ((rng.uni() - 0.5) * 2.0 * hum * 14.0), 1, 127);
    }
}

// groups: drop boxes joined by small minis share their phrase count and energy
struct GroupInfo { int group = -1, offset = 0, len = 0, index = 0; };
std::vector<GroupInfo> groups (const Song& song, std::vector<std::pair<int, int>>* groupSpans = nullptr)
{
    std::vector<GroupInfo> gi (song.boxes.size());
    int g = -1, gStart = 0, idx = 0;
    std::vector<std::pair<int, int>> spans;
    for (size_t i = 0; i < song.boxes.size(); ++i)
    {
        const Box& b = song.boxes[i];
        if (b.type != BoxType::Drop) continue;
        bool cont = false;
        if (g >= 0)
        {
            // continues the group if only small minis sit between this drop and the previous one
            int j = (int) i - 1;
            while (j >= 0 && song.boxes[(size_t) j].type == BoxType::SmallMini) --j;
            cont = j >= 0 && song.boxes[(size_t) j].type == BoxType::Drop && gi[(size_t) j].group == g;
        }
        if (! cont) { ++g; gStart = b.start; idx = 0; spans.push_back ({ b.start, b.end() }); }
        gi[i] = { g, b.start - gStart, 0, idx++ };
        spans.back().second = b.end();
    }
    for (size_t i = 0; i < song.boxes.size(); ++i)
        if (gi[i].group >= 0) gi[i].len = spans[(size_t) gi[i].group].second - spans[(size_t) gi[i].group].first;
    if (groupSpans != nullptr) *groupSpans = spans;
    return gi;
}

int mainGroup (const Song& song, const std::vector<std::pair<int, int>>& spans)
{
    if (spans.empty()) return -1;
    // the drop right after the longest full breakdown (or the longest break)
    int bestLen = 0, bestEnd = -1;
    for (auto& b : song.boxes)
        if ((b.type == BoxType::Full || b.type == BoxType::Filler) && b.len + (b.type == BoxType::Full ? 1000 : 0) >= bestLen)
        {
            bestLen = b.len + (b.type == BoxType::Full ? 1000 : 0);
            bestEnd = b.end();
        }
    if (bestEnd < 0) return (int) spans.size() - 1;
    for (size_t k = 0; k < spans.size(); ++k)
        if (spans[k].first >= bestEnd) return (int) k;
    return (int) spans.size() - 1;
}
} // namespace

// ================================================================ public
double boxEnergy (const Song& song, int index)
{
    if (index < 0 || index >= (int) song.boxes.size()) return 0.0;
    const Box& b = song.boxes[(size_t) index];
    if (! isDropType (b.type)) return 0.0;
    if (b.geti ("energyAuto") == 1) return b.get ("energy") / 100.0;
    if (b.type == BoxType::IntroFull) return 0.35;
    if (b.type == BoxType::MixCheck) return 1.0;
    if (b.type == BoxType::Outro) return 0.45;
    std::vector<std::pair<int, int>> spans;
    const auto gi = groups (song, &spans);
    const int main = mainGroup (song, spans), g = gi[(size_t) index].group;
    if (g < 0 || main < 0) return 0.7;
    if (g == main) return 1.0;
    if (g < main) return main == 0 ? 1.0 : 0.55 + 0.30 * g / std::max (1, main);
    return 0.85;
}

int mainDropStart (const Song& song)
{
    std::vector<std::pair<int, int>> spans;
    groups (song, &spans);
    const int m = mainGroup (song, spans);
    return m >= 0 ? spans[(size_t) m].first : -1;
}

std::string fullMode (const Song& song, int index)
{
    const Box& b = song.boxes[(size_t) index];
    const int m = b.geti ("mode");
    if (m == 1) return "write";
    if (m == 2) return "follow";
    if (m == 3) return song.shapes.empty() ? "write" : "shape";
    // auto: follow your kicks when the learned track has kick returns inside this breakdown
    if (! song.scratch())
        for (int i = b.start; i < b.end() && i < (int) song.kickMap.size(); ++i)
            if (song.kickMap[(size_t) i] == 'K' || song.kickMap[(size_t) i] == 'k') return "follow";
    return "write";
}

std::string fullLayout (const Song& song, int index, const GenOptions&)
{
    const Box& b = song.boxes[(size_t) index];
    Rng rng (b.seed);
    const std::string mode = fullMode (song, index);
    if (mode == "follow")
    {
        std::string slice;
        for (int i = b.start; i < b.end(); ++i) slice += i < (int) song.kickMap.size() ? song.kickMap[(size_t) i] : '.';
        return followLayout (b, slice, rng);
    }
    if (mode == "shape") return shapeLayout (b, song.shapes[(size_t) std::clamp (b.geti ("shape"), 0, (int) song.shapes.size() - 1)]);
    return writeLayout (b, rng);
}

// ---------------------------------------------------------------- breakdowns: the drop lanes ticked IN
int numBreakRows (const Song& song) { return kNumBreakLanes + (int) song.dropLanes.size(); }

static int engineLaneForRole (Role r)
{
    for (int l = 0; l < kNumBreakLanes; ++l) if (breakLaneRole (l) == r) return l;
    return -1;
}

bool isExtraBreakLane (const Song& song, int lane)
{
    const int d = lane - kNumBreakLanes;
    if (d < 0 || d >= (int) song.dropLanes.size()) return false;
    const Role r = song.dropLanes[(size_t) d].role;
    return ! isKickRole (r) && engineLaneForRole (r) < 0;
}

Role breakRowRole (const Song& song, int lane)
{
    if (lane >= 0 && lane < kNumBreakLanes) return breakLaneRole (lane);
    const int d = lane - kNumBreakLanes;
    return d >= 0 && d < (int) song.dropLanes.size() ? song.dropLanes[(size_t) d].role : Role::Snare;
}

std::string breakRowName (const Song& song, int lane)
{
    if (lane >= 0 && lane < kNumBreakLanes) return breakLaneName (lane);
    const int d = lane - kNumBreakLanes;
    return d >= 0 && d < (int) song.dropLanes.size() ? song.dropLanes[(size_t) d].name : std::string ("?");
}

std::vector<int> breakRowOrder (const Song& song)
{
    // the same order as the tracks: the kick block (the engine's one kick lane), Kick Thin, then every drop lane
    // (engine lanes where the engine covers that sound), then the breakdown-only sounds
    std::vector<int> out;
    std::set<int> shown;
    bool kickDone = false;
    for (int i = 0; i < (int) song.dropLanes.size(); ++i)
    {
        const auto& dl = song.dropLanes[(size_t) i];
        if (! dl.enabled) continue;
        if (isKickRole (dl.role))
        {
            if (! kickDone) { out.push_back (BK_Kick); out.push_back (BK_KickThin); shown.insert (BK_Kick); shown.insert (BK_KickThin); kickDone = true; }
            continue;
        }
        const int el = engineLaneForRole (dl.role);
        if (el >= 0) { if (! shown.count (el)) { out.push_back (el); shown.insert (el); } }
        else out.push_back (kNumBreakLanes + i);
    }
    for (int l = 0; l < kNumBreakLanes; ++l) if (! shown.count (l)) out.push_back (l);
    return out;
}

bool defaultBreakIn (Role r, BoxType t) { return r == Role::HardcoreStab && (t == BoxType::SmallMini || t == BoxType::Mini); }

static void genBreakExtras (Out& o, const Song& song, int index)
{
    const Box& b = song.boxes[(size_t) index];
    const double total = b.len * 4.0;
    // ---- the Screech Riser window: the fake drop (Pump..., Drop-out, Pump, Riser)
    int srLane = -1, rumbleLane = -1, srUid = 0;
    for (int li = 0; li < (int) song.dropLanes.size(); ++li)
    {
        const auto& dl = song.dropLanes[(size_t) li];
        if (! dl.enabled) continue;
        if (dl.role == Role::ScreechRiser && srLane < 0) { srLane = kNumBreakLanes + li; srUid = dl.uid; }
        if (dl.role == Role::Rumble && rumbleLane < 0) rumbleLane = kNumBreakLanes + li;
    }
    int wStart = -1, wLen = 0, dropOutBar = -1;
    if (srLane >= 0 && b.include.count (1000 + srUid) && b.len <= 2)
    {
        // a small mini: screech tension - Fall into a breakdown, Climb into a drop (Restricted's bar 24)
        Rng sr (mix32 (b.seed, (uint32_t) srUid * 29u + 5u));
        bool intoDrop = true;
        if (index + 1 < (int) song.boxes.size()) intoDrop = isDropType (song.boxes[(size_t) index + 1].type);
        for (int k = 0; k < b.len; ++k)
            screechBar (o, srLane, k * 4.0, kBaseNote, k < b.len - 1 ? ScrPhase::Pump : (intoDrop ? ScrPhase::Riser : ScrPhase::Fall), sr, (b.seed >> 3) & 1u);
    }
    else if (srLane >= 0 && b.include.count (1000 + srUid))
    {
        // line up with the breakdown's own fake drop (a run of 2+ bars of 4/4 kicks that isn't the build into the drop) ...
        std::vector<int> kicksPerBar ((size_t) b.len, 0);
        for (auto& n : o.v) if (n.lane == BK_Kick || n.lane == BK_KickThin) kicksPerBar[(size_t) std::clamp ((int) (n.beat / 4.0), 0, b.len - 1)]++;
        // groups of kick bars (a one-bar gap - the drop-out - stays inside the group), not the build into the drop
        int runStart = -1, lastKick = -1;
        for (int bar = 0; bar <= b.len; ++bar)
        {
            const bool k = bar < b.len && kicksPerBar[(size_t) bar] >= 3;
            if (k) { if (runStart < 0) runStart = bar; lastKick = bar; continue; }
            if (runStart >= 0 && (bar - lastKick > 1 || bar == b.len))
            {
                const int len = lastKick - runStart + 1;
                if (len >= 3 && lastKick <= b.len - 2) { wStart = runStart; wLen = std::min (8, len); }
                runStart = -1;
            }
        }
        // ... or where the track has it (learned), or make the window: Screech Riser Length bars, ending 2 bars before the drop
        if (b.geti ("srAt") > 0)
        {
            wStart = std::min (b.len - 1, b.geti ("srAt") - 1);
            wLen = std::min (2 + 2 * std::clamp (b.geti ("srLen"), 0, 3), b.len - wStart);
        }
        if (wStart < 0)
        {
            const int L = 2 + 2 * std::clamp (b.geti ("srLen"), 0, 3);
            const int end = b.len >= L + 2 ? b.len - 2 : b.len;
            wStart = std::max (0, end - L);
            wLen = end - wStart;
        }
        if (wLen > 0)
        {
            const int note = kBaseNote;
            Rng sr (mix32 (b.seed, (uint32_t) srUid * 29u + 5u));
            const bool varB = (b.seed >> 3) & 1u;
            const int srDrop = b.geti ("srDrop");   // learned: 0 = the usual place, -1 = no drop-out, n = at window bar n
            for (int k = 0; k < wLen; ++k)
            {
                ScrPhase ph = screechPhase (k, wLen);
                if (srDrop != 0 && ph == ScrPhase::DropOut) ph = ScrPhase::Pump;
                if (srDrop > 0 && k == srDrop - 1 && k < wLen - 1) ph = ScrPhase::DropOut;
                if (ph == ScrPhase::DropOut) dropOutBar = wStart + k;
                screechBar (o, srLane, (wStart + k) * 4.0, note, ph, sr, varB);
            }
            const double a = wStart * 4.0, e = (wStart + wLen) * 4.0;
            if (b.geti ("srKicks") == 0)   // the pumping rumble does the kick's job in the fake drop
                o.removeIf ([&] (const Note& n) { return (n.lane == BK_Kick || n.lane == BK_KickThin) && n.beat >= a - 1e-6 && n.beat < e - 1e-6; });
            if (rumbleLane >= 0)
                for (int k = 0; k < wLen; ++k)
                    if (wStart + k != dropOutBar)
                        for (int q = 0; q < 4; ++q) o.add (rumbleLane, (wStart + k) * 4.0 + q, 110, 0.25, note);
            if (b.geti ("srSweeps") == 1)
            {
                // a sweep on the Riser lane in the 2 bars before and the 2 bars after (where they fit)
                auto sweep = [&] (double from, double to)
                {
                    if (to - from < 1.0) return;
                    o.removeIf ([&] (const Note& n) { return n.lane == BK_Riser && n.beat < to - 1e-6 && n.beat + n.len > from + 1e-6; });
                    o.add (BK_Riser, from, 108, to - from - 0.05);
                };
                sweep (std::max (0.0, a - 8.0), a);
                sweep (e, std::min (total, e + 8.0));
            }
        }
    }
    // the breakdown's shape, from what the engine wrote: hits per 16th, busyness per bar
    std::vector<int> grid ((size_t) b.len * 16 + 1, 0);
    std::vector<double> kicks;
    for (auto& n : o.v)
    {
        if (n.lane == BK_Riser || n.lane == BK_RevCrash || n.lane == BK_Down || n.lane == BK_Crash || n.lane >= kNumBreakLanes) continue;
        const int st = std::clamp ((int) std::lround (n.beat * 4.0), 0, (int) grid.size() - 1);
        grid[(size_t) st] += 1 + (n.vel > 100 ? 1 : 0);
        if (n.lane == BK_Kick || n.lane == BK_KickThin) kicks.push_back (n.beat);
    }
    std::vector<double> barBusy ((size_t) b.len, 0.0);
    double maxBusy = 0.0;
    for (int bar = 0; bar < b.len; ++bar)
    {
        for (int st = 0; st < 16; ++st) barBusy[(size_t) bar] += grid[(size_t) (bar * 16 + st)] > 0 ? 1.0 : 0.0;
        maxBusy = std::max (maxBusy, barBusy[(size_t) bar]);
    }
    auto activeNear = [&] (int st)
    {
        // the breakdown is playing within a beat of this 16th (so pauses and the gap before the drop stay quiet)
        for (int d = -4; d <= 2; ++d)
        {
            const int q = st + d;
            if (q >= 0 && q < (int) grid.size() && grid[(size_t) q] > 0) return true;
        }
        return false;
    };
    // ---- acid in a breakdown, and the screech stabs that can take over from it
    int acidLane = -1, acidUid = 0, stabLane = -1, stabUid = 0, acidNote = 0;
    for (int li = 0; li < (int) song.dropLanes.size(); ++li)
    {
        const auto& dl = song.dropLanes[(size_t) li];
        if (! dl.enabled) continue;
        if (dl.role == Role::Acid && acidLane < 0) { acidLane = kNumBreakLanes + li; acidUid = dl.uid; acidNote = dl.note; }
        if (dl.role == Role::Stab && stabLane < 0) { stabLane = kNumBreakLanes + li; stabUid = dl.uid; }
    }
    int scatterFrom = -1;
    if (acidLane >= 0 && b.include.count (1000 + acidUid))
    {
        bool cont = false;
        if (index + 1 < (int) song.boxes.size())
        {
            const Box& nx = song.boxes[(size_t) index + 1];
            cont = nx.include.count (isDropType (nx.type) ? acidUid : 1000 + acidUid) > 0;
        }
        const auto res = genAcid (o, b, acidLane, kBaseNote, kBaseNote + (kBaseNote - acidNote), song.scale, ! cont, mix32 (b.seed, (uint32_t) acidUid * 41u + 9u));
        if (stabLane >= 0)
        {
            Rng rr (b.seed);
            for (int bar : res.responseBars)
            {
                if (b.geti ("acidStyle") == 2 && ! res.lineBar.empty())
                {
                    const auto& offs = res.lineBar.back();
                    for (size_t q = 0; q < offs.size() && q < 16; ++q) o.add (stabLane, bar * 4.0 + (double) q * (16.0 / (double) offs.size()) * 0.25, 100, 0.2, kBaseNote + offs[q]);
                }
                else screechBar (o, stabLane, bar * 4.0, kBaseNote, ScrPhase::Pump, rr, false);
            }
        }
        if (b.geti ("acidEnds") == 1 && b.geti ("acidLen") > 0 && b.geti ("acidLen") < b.len - 1) scatterFrom = b.geti ("acidLen");
    }
    if (scatterFrom < 0 && index > 0 && acidLane >= 0)
    {
        // the acid ran to the end of the box before and was set to end into screech stabs
        const Box& pv = song.boxes[(size_t) index - 1];
        if (pv.include.count (isDropType (pv.type) ? acidUid : 1000 + acidUid) && pv.geti ("acidEnds") == 1 && pv.geti ("acidLen") <= 0) scatterFrom = 0;
    }
    if (scatterFrom < 0 && stabLane >= 0 && b.geti ("stabStyle") == 1 && b.include.count (1000 + stabUid)) scatterFrom = 0;
    if (scatterFrom >= 0 && stabLane >= 0 && b.len - scatterFrom >= 2) genScatter (o, stabLane, kBaseNote, scatterFrom, b.len, mix32 (b.seed, (uint32_t) stabUid * 37u));

    for (int li = 0; li < (int) song.dropLanes.size(); ++li)
    {
        const auto& dl = song.dropLanes[(size_t) li];
        const int lane = kNumBreakLanes + li;
        if (! dl.enabled || ! isExtraBreakLane (song, lane)) continue;
        const int key = 1000 + dl.uid;
        const bool in = defaultBreakIn (dl.role, b.type) ? ! b.notIncluded.count (key) : b.include.count (key) > 0;
        if (! in) continue;
        const Role r = dl.role;
        if (r == Role::ScreechRiser || r == Role::Acid) continue;   // the window above / the acid below
        if (r == Role::VocalChop) continue;                         // an empty lane for now
        if (r == Role::Noise) continue;                             // the lead-in swell and the tail
        if (r == Role::Vocal)
        {
            if (! b.include.count (1000 + dl.uid)) continue;
            // Fill: the bars where the breakdown plays nothing, and the space before the drop
            std::vector<bool> quiet ((size_t) b.len, false);
            for (int q = 0; q < b.len; ++q) quiet[(size_t) q] = maxBusy <= 0.0 || barBusy[(size_t) q] <= 0.0;
            if (b.len > 0) quiet[(size_t) b.len - 1] = true;
            genVocal (o, song, b, lane, kBaseNote + (kBaseNote - dl.note), quiet);
            continue;
        }
        if (r == Role::Stab && scatterFrom >= 0) continue;          // scattered below
        Rng lr (mix32 (b.seed ^ ((uint32_t) dl.uid * 2654435761u), (uint32_t) dl.uid * 191u + 17u));
        if (r == Role::Rumble)
        {
            // ticked IN: every beat where the breakdown plays (inside a Screech Riser window it's already there)
            for (int bar = 0; bar < b.len; ++bar)
            {
                if (bar >= wStart && bar < wStart + wLen) continue;
                if (maxBusy <= 0.0 || barBusy[(size_t) bar] <= 0.0) continue;
                for (int q = 0; q < 4; ++q) o.add (lane, bar * 4.0 + q, 110, 0.25, kBaseNote);
            }
            continue;
        }
        if (isBassRole (r))
        {
            // bass under the breakdown's kick hits: the off-beat after each kick
            for (double k : kicks)
                if (k + 0.5 < total - 1e-6) o.add (lane, k + 0.5, r == Role::Bass ? 110 : 104, 0.25, kBaseNote);
            continue;
        }
        const bool stab = r == Role::Stab || r == Role::HardcoreStab || r == Role::Impact || r == Role::MetalHit;
        for (int bar = 0; bar < b.len; ++bar)
        {
            if (maxBusy <= 0.0) break;
            const double a = barBusy[(size_t) bar] / maxBusy;
            if (a <= 0.0 && ! stab) continue;
            std::vector<std::pair<double, int>> cand;   // (beat in box, velocity)
            if (stab)
            {
                // stabs land on the breakdown's accents (8th-note hits), busier where the breakdown is busier
                for (int st = 0; st < 16; st += 2)
                {
                    const int q = bar * 16 + st;
                    if (grid[(size_t) q] > 0) cand.push_back ({ q * 0.25, 104 + std::min (20, grid[(size_t) q] * 6) });
                }
                if (cand.empty() && a > 0.0 && activeNear (bar * 16)) cand.push_back ({ bar * 4.0, 110 });
            }
            else
                for (auto& h : standardBar (r, bar, true))
                {
                    const int q = bar * 16 + (int) std::lround (h.beat * 4.0);
                    if (activeNear (q)) cand.push_back ({ bar * 4.0 + h.beat, h.vel });
                }
            if (stab)
            {
                // a few accents per bar: more where the breakdown is busier and in the last bar; the last hit before the drop always
                if (cand.empty()) continue;
                const bool lastBar = bar == b.len - 1;
                int n = (int) std::lround (1.0 + a * 2.0) + (lastBar ? 1 : 0);
                n = std::min (n, (int) cand.size());
                std::vector<bool> take (cand.size(), false);
                if (lastBar) { take.back() = true; --n; }
                for (int k = 0; k < n; ++k)
                {
                    double tot = 0.0;
                    for (size_t i = 0; i < cand.size(); ++i) if (! take[i]) tot += cand[i].second - 90.0;
                    double pick = lr.uni() * tot;
                    for (size_t i = 0; i < cand.size(); ++i)
                    {
                        if (take[i]) continue;
                        pick -= cand[i].second - 90.0;
                        if (pick <= 0.0) { take[i] = true; break; }
                    }
                }
                for (size_t i = 0; i < cand.size(); ++i)
                    if (take[i]) o.add (lane, cand[i].first, std::clamp ((int) std::lround (cand[i].second * (0.85 + 0.15 * a)), 40, 127), 0.25, kBaseNote);
                continue;
            }
            const double keep = 0.35 + 0.65 * a;
            for (auto& cnd : cand)
                if (lr.uni() < keep)
                    o.add (lane, cnd.first, std::clamp ((int) std::lround (cnd.second * (0.8 + 0.2 * a)), 40, 127), 0.25, kBaseNote);
        }
    }
    if (dropOutBar >= 0 && b.geti ("srMute") == 1)
    {
        // the drop-out bar: only the screech (everything else drops out, as in Restricted bar 36)
        const double a = dropOutBar * 4.0, e = a + 4.0;
        o.removeIf ([&] (const Note& n) { return n.lane != srLane && n.beat >= a - 1e-6 && n.beat < e - 1e-6; });
    }
}

// ---------------------------------------------------------------- learned breakdowns: what the track plays
// kicks beat by beat (full, thin on thin bars, nothing where the track has none), snare rolls and builds, hats and
// open hats, and the pauses - the rest stays as the breakdown engine makes it
static void replicateLearned (Out& o, const Song& song, const Box& b)
{
    if (song.scratch() || b.geti ("replicate") != 1) return;
    const bool beats = (int) song.kickBeats.size() >= (b.start + b.len) * 4;
    const bool bars = (int) song.learned.size() >= b.start + b.len;
    auto inBar = [] (const Note& n, int bar) { const int q = (int) std::floor (n.beat / 4.0 + 1e-6); return q == bar; };
    if (beats)
    {
        o.removeIf ([] (const Note& n) { return n.lane == BK_Kick || n.lane == BK_KickThin; });
        for (int i = 0; i < b.len; ++i)
        {
            const int g = b.start + i;
            const char bc = g < (int) song.kickMap.size() ? song.kickMap[(size_t) g] : '.';
            // a bar heard as no kick can still have quiet low kicks on every beat (learned as thin)
            const bool thinBar = bc == 'k' || ((bc == '.' || bc == 's') && g < (int) song.learned.size() && song.learned[(size_t) g].thin);
            for (int j = 0; j < 4; ++j)
            {
                const char c = song.kickBeats[(size_t) (g * 4 + j)];
                const size_t q = (size_t) (g * 4 + j);
                if (q < song.topBeats.size() && song.topBeats[q] == '1') { o.add (BK_KickTop, i * 4.0 + j, 112); continue; }   // the kick's top layer alone
                if (thinBar && c >= '1') o.add (BK_KickThin, i * 4.0 + j, 108);
                else if (c == '2') o.add (BK_Kick, i * 4.0 + j, 118);
            }
        }
    }
    if (! bars) return;
    // the track's own hits (claps, snares, toms) replace the engine's in the bars where they were heard
    {
        const double from = b.start * 4.0, to = (b.start + b.len) * 4.0;
        const int lanes[3] = { BK_Clap, BK_Snare, BK_Toms };
        std::vector<std::array<bool, 3>> heard ((size_t) b.len, { false, false, false });
        // a snare roll / build found bar by bar (L.snare) is the better reading where there is one
        auto maskBar = [&] (const Song::LearnedHit& h) { const int g = (int) std::floor (h.beat / 4.0 + 1e-6); return h.part == Song::HitSnare && g >= 0 && g < (int) song.learned.size() && song.learned[(size_t) g].snare != 0; };
        for (auto& h : song.learnedHits)
            if (h.part <= Song::HitTom && h.beat >= from - 1e-3 && h.beat < to - 1e-3 && ! maskBar (h))
                heard[(size_t) std::clamp ((int) std::floor ((h.beat - from) / 4.0 + 1e-6), 0, b.len - 1)][(size_t) h.part] = true;
        for (int part = 0; part < 3; ++part)
        {
            const int L = lanes[part];
            o.removeIf ([&] (const Note& n) { const int i = std::clamp ((int) std::floor (n.beat / 4.0 + 1e-6), 0, b.len - 1); return n.lane == L && heard[(size_t) i][(size_t) part]; });
            if (part == Song::HitClap)   // a clap heard in a bar: the snare engine's clap doubling goes too
                o.removeIf ([&] (const Note& n) { const int i = std::clamp ((int) std::floor (n.beat / 4.0 + 1e-6), 0, b.len - 1); return n.lane == BK_Snare && heard[(size_t) i][0] && ! heard[(size_t) i][1]; });
        }
        for (auto& h : song.learnedHits)
            if (h.part <= Song::HitTom && h.beat >= from - 1e-3 && h.beat < to - 1e-3 && ! maskBar (h))
                o.add (lanes[h.part], h.beat - from, h.vel, h.len);
    }
    // risers: where the track's riser climbs (from the bar it starts to the end of the bar it peaks)
    {
        std::vector<std::pair<int, int>> runs;
        for (int i = 0; i < b.len; ++i)
        {
            if (! song.learned[(size_t) (b.start + i)].riser) continue;
            int e = i;
            while (e + 1 < b.len && song.learned[(size_t) (b.start + e + 1)].riser) ++e;
            runs.push_back ({ i, e });
            i = e;
        }
        if (! runs.empty())
        {
            o.removeIf ([] (const Note& n) { return n.lane == BK_Riser; });
            for (auto& r : runs) o.add (BK_Riser, r.first * 4.0, 108, (r.second - r.first + 1) * 4.0 - 0.05);
        }
    }
    int hatHits = 0;
    for (int i = 0; i < b.len; ++i) for (int k = 0; k < 16; ++k) hatHits += (song.learned[(size_t) (b.start + i)].hat >> k) & 1;
    for (int i = 0; i < b.len; ++i)
    {
        const auto& L = song.learned[(size_t) (b.start + i)];
        if (L.snare != 0)
        {
            // a roll or build: the track's own hits, getting louder through the bar
            bool clapHeard = false;
            for (auto& h : song.learnedHits) if (h.part == Song::HitClap && h.beat >= (b.start + i) * 4.0 - 1e-3 && h.beat < (b.start + i + 1) * 4.0 - 1e-3) { clapHeard = true; break; }
            o.removeIf ([&] (const Note& n) { return (n.lane == BK_Snare || (n.lane == BK_Clap && ! clapHeard)) && inBar (n, i); });
            for (int k = 0; k < 16; ++k) if ((L.snare >> k) & 1) o.add (BK_Snare, i * 4.0 + k * 0.25, 96 + k);
        }
        if (hatHits >= 8)
        {
            o.removeIf ([&] (const Note& n) { return (n.lane == BK_CHat || n.lane == BK_OHat) && inBar (n, i); });
            for (int k = 0; k < 16; ++k)
                if ((L.hat >> k) & 1) o.add (BK_CHat, i * 4.0 + k * 0.25, k % 4 == 0 ? 96 : 84);
            if (L.open) for (int q = 0; q < 4; ++q) o.add (BK_OHat, i * 4.0 + q + L.openStep * 0.25, 100, 0.5);
        }
        if (L.gap)   // the track pauses: the drums rest (the sweeps and effects stay)
            o.removeIf ([&] (const Note& n) { return inBar (n, i) && n.lane < kNumBreakLanes && n.lane != BK_Riser && n.lane != BK_RevCrash && n.lane != BK_Down; });
    }
}

// the IN lanes the track plays in a learned breakdown: hardcore stabs (heard as hits, not kicks) and the screech
// riser's own notes (exact pitches, its rhythm, re-triggered where it pulses)
static void replicateLearnedExtras (Out& o, const Song& song, const Box& b)
{
    if (song.scratch() || b.geti ("replicate") != 1 || song.learnedHits.empty()) return;
    const double from = b.start * 4.0, to = (b.start + b.len) * 4.0;
    int stabL = -1, srL = -1, stabRow = -1;
    for (int i = 0; i < (int) song.dropLanes.size(); ++i)
    {
        const auto& dl = song.dropLanes[(size_t) i];
        if (! dl.enabled) continue;
        const int key = 1000 + dl.uid;
        const bool in = defaultBreakIn (dl.role, b.type) ? ! b.notIncluded.count (key) : b.include.count (key) > 0;
        if (dl.role == Role::HardcoreStab && in) stabL = kNumBreakLanes + i;
        if (dl.role == Role::ScreechRiser && in) srL = kNumBreakLanes + i;
        if (dl.role == Role::Stab) stabRow = kNumBreakLanes + i;
    }
    // hardcore stabs: the track's hits, and no kick where a stab was heard (its low end read as a kick)
    if (stabL >= 0)
    {
        std::vector<bool> stabBar ((size_t) b.len, false);
        for (auto& h : song.learnedHits)
            if (h.part == Song::HitStab && h.beat >= from - 1e-3 && h.beat < to - 1e-3)
                stabBar[(size_t) std::clamp ((int) std::floor ((h.beat - from) / 4.0 + 1e-6), 0, b.len - 1)] = true;
        // heard in this breakdown: only the track's stabs (none from the engine in the other bars)
        if (std::find (stabBar.begin(), stabBar.end(), true) != stabBar.end()) o.removeIf ([&] (const Note& n) { return n.lane == stabL; });
        for (auto& h : song.learnedHits)
        {
            if (h.part != Song::HitStab || h.beat < from - 1e-3 || h.beat >= to - 1e-3) continue;
            const double at = h.beat - from;
            o.removeIf ([&] (const Note& n) { return (n.lane == BK_Kick || n.lane == BK_KickThin) && std::abs (n.beat - at) < 0.06; });
            o.add (stabL, at, h.vel, h.len, kBaseNote);
        }
    }
    // the screech: where it was transcribed, the track's notes take the place of the generated ones
    if (srL >= 0 && b.geti ("srTrans") == 1)
    {
        const auto& dl = song.dropLanes[(size_t) (srL - kNumBreakLanes)];
        std::vector<bool> bar ((size_t) b.len, false);
        bool any = false;
        for (auto& h : song.learnedHits)
            if (h.part == Song::HitScreech && h.beat >= from - 1e-3 && h.beat < to - 1e-3)
            { bar[(size_t) std::clamp ((int) std::floor ((h.beat - from) / 4.0 + 1e-6), 0, b.len - 1)] = true; any = true; }
        if (any)
        {
            o.removeIf ([&] (const Note& n) { return n.lane == srL; });
            if (stabRow >= 0) o.removeIf ([&] (const Note& n) { return n.lane == stabRow && bar[(size_t) std::clamp ((int) std::floor (n.beat / 4.0 + 1e-6), 0, b.len - 1)]; });
            for (auto& h : song.learnedHits)
                if (h.part == Song::HitScreech && h.beat >= from - 1e-3 && h.beat < to - 1e-3)
                    o.add (srL, h.beat - from, h.vel, std::max (0.05, h.len - 0.02), std::clamp (h.note - dl.note + kBaseNote, 0, 127));   // played back at the track's pitch
        }
    }
}

// the learned bass rhythm on the three bass layers, in the track's key. A rolling bass (the & and a heard): Bass Full
// and Bass Wide play every 16th (Wide's beat softer), Bass Punchy the steps heard (e, & and a: not the beat, which
// is the kick's). An off-beat bass: all three on the &. In drops the bars it wasn't heard keep the generated bass;
// in breakdowns the bass lanes play only where it was heard (they're ticked IN there)
static void replicateBass (Out& o, const Song& song, const Box& b)
{
    if (song.scratch() || song.bassBars.empty() || b.type == BoxType::MixCheck || b.type == BoxType::Empty) return;
    if (isBreak (b.type) && b.geti ("replicate") != 1) return;
    const bool drop = isDropType (b.type);
    struct L { int lane; Role role; int note; };
    std::vector<L> lanes;
    for (int i = 0; i < (int) song.dropLanes.size(); ++i)
    {
        const auto& dl = song.dropLanes[(size_t) i];
        if (! dl.enabled || ! isBassRole (dl.role)) continue;
        if (! drop)
        {
            const int key = 1000 + dl.uid;
            const bool in = defaultBreakIn (dl.role, b.type) ? ! b.notIncluded.count (key) : b.include.count (key) > 0;
            if (! in) continue;
        }
        lanes.push_back ({ drop ? i : kNumBreakLanes + i, dl.role, drop ? dl.note : kBaseNote });
    }
    if (lanes.empty()) return;
    auto maskAt = [&] (int bar) { const int g = b.start + bar; return g >= 0 && g < (int) song.bassBars.size() ? song.bassBars[(size_t) g] - '0' : 0; };
    bool any = false;
    for (int bar = 0; bar < b.len; ++bar) any = any || maskAt (bar) > 0;
    if (! any) return;
    for (auto& l : lanes)
        o.removeIf ([&] (const Note& n) { return n.lane == l.lane && (! drop || maskAt (std::clamp ((int) std::floor (n.beat / 4.0 + 1e-6), 0, b.len - 1)) > 0); });
    for (int bar = 0; bar < b.len; ++bar)
    {
        const int m = maskAt (bar);
        if (m <= 0) continue;
        const bool rolling = (m & 6) == 6;
        for (int k = 0; k < 16; ++k)
        {
            const int sub = k % 4;
            const bool heard = sub > 0 && (m & (1 << (sub - 1)));
            for (auto& l : lanes)
            {
                bool play = false; int vel = 120;
                if (l.role == Role::BassPunchy) play = heard;
                else if (rolling) { play = true; if (l.role == Role::MidBass && sub == 0) vel = 99; }   // Full and Wide roll through
                else play = heard;
                if (play) o.add (l.lane, bar * 4.0 + k * 0.25, vel, 0.1875, l.note);
            }
        }
    }
}

// Kick Top: drops "Layer" (the kick's top layer on its own track, on every kick); breakdowns "Every beat" (a top
// kick on each beat no other kick plays, not in the pauses) or "Replaces kicks" (the box's kicks play as top kicks)
static void applyKickTop (Out& o, const Song& song, const Box& b)
{
    const int mode = b.geti ("kickTop");
    if (mode <= 0) return;
    if (isDropType (b.type))
    {
        int top = -1;
        for (int i = 0; i < (int) song.dropLanes.size(); ++i) if (song.dropLanes[(size_t) i].role == Role::KickTop && song.dropLanes[(size_t) i].enabled) top = i;
        if (top < 0) return;
        std::vector<Note> add;
        for (auto& n : o.v)
            if (n.lane >= 0 && n.lane < (int) song.dropLanes.size() && isKickRole (song.dropLanes[(size_t) n.lane].role))
            {
                Note x = n; x.lane = top; x.note = song.dropLanes[(size_t) top].note; x.vel = std::min (127, n.vel); x.len = 0.25;
                add.push_back (x);
            }
        for (auto& x : add) o.v.push_back (x);
        return;
    }
    if (! isBreak (b.type)) return;
    if (mode == 2)
    {
        for (auto& n : o.v) if (n.lane == BK_Kick || n.lane == BK_KickThin) n.lane = BK_KickTop;
        return;
    }
    for (int k = 0; k < b.len * 4; ++k)
    {
        bool kick = false, busy = false;
        for (auto& n : o.v)
        {
            if (std::abs (n.beat - k) < 0.05 && (n.lane == BK_Kick || n.lane == BK_KickThin || n.lane == BK_KickTop)) kick = true;
            if (n.lane != BK_Riser && n.lane != BK_RevCrash && n.lane != BK_Down && n.beat < k + 1.0 && n.beat + n.len > k - 0.5) busy = true;
        }
        if (! kick && busy) o.add (BK_KickTop, (double) k, 110);
    }
}

// outros: Strip-down (the lanes leave in stages), Low-cut fade (everything stays, the low end fades and the kick
// thins out), Kick out, hats ride (the hats carry the last bars) or Hard stop (everything to the end) - learned from
// the track (Auto) or chosen
static void genOutro (Out& o, const Song& song, const Box& b, const Ctx& c)
{
    int style = b.geti ("outroStyle");
    if (style == 0) style = b.geti ("oStyle") > 0 ? b.geti ("oStyle") : 1;
    const int sound = b.geti ("oSound") > 0 ? std::min (b.len, b.geti ("oSound")) : b.len;
    if (style == 2) genDrop (o, song, b, c);
    else
    {
        Box full = b;
        full.type = BoxType::Drop;   // the full groove, at the outro's lighter energy
        genDrop (o, song, full, c);
    }
    auto roleOf = [&] (int lane) { return lane >= 0 && lane < (int) song.dropLanes.size() ? song.dropLanes[(size_t) lane].role : Role::Count; };
    o.removeIf ([&] (const Note& n) { return n.beat >= sound * 4.0 - 1e-6; });
    if (style == 3)
    {
        const int kick = b.geti ("oKick") > 0 ? std::min (sound, b.geti ("oKick")) : std::max (1, sound / 2);
        o.removeIf ([&] (const Note& n)
        {
            const Role r = roleOf (n.lane);
            return n.beat >= kick * 4.0 - 1e-6 && r != Role::ClosedHat && r != Role::OpenHat;
        });
    }
    if (style == 1)
    {
        const int fade = b.geti ("oFade") > 0 ? std::min (sound - 1, b.geti ("oFade") - 1) : std::max (0, sound - 4);
        const int span = std::max (1, sound - fade);
        for (auto& n : o.v)
        {
            const int bar = (int) (n.beat / 4.0);
            if (bar < fade) continue;
            const double f = 1.0 - (double) (bar - fade + 1) / (span + 1);
            const Role r = roleOf (n.lane);
            if (isBassRole (r) || r == Role::Rumble) n.vel = (int) std::lround (n.vel * f);
            if (isKickRole (r) && f < 0.35) n.lane = kDropKickThin;   // the low end is gone: the thin kick
        }
        o.removeIf ([&] (const Note& n) { return n.vel < 12; });
    }
}

static std::vector<Note> generateRaw (const Song& song, int index, const GenOptions& opt, std::vector<FillMark>* fillsOut = nullptr)
{
    Out o;
    const Box& b = song.boxes[(size_t) index];
    Rng rng (b.seed);
    switch (b.type)
    {
        case BoxType::SmallMini: genMini (o, b, rng, true); break;
        case BoxType::Mini:      genMini (o, b, rng, false); break;
        case BoxType::Filler:    genFiller (o, b, rng); break;
        case BoxType::IntroHalf: genIntroHalf (o, b, rng); break;
        case BoxType::Full:
        {
            const std::string lay = fullLayout (song, index, opt);
            Rng r2 (mix32 (b.seed, 99u));
            renderLayout (o, b, lay, false, r2, opt);   // follow mode writes your kick returns too (full on K bars, thin on k bars)

            break;
        }
        case BoxType::Drop:
        case BoxType::IntroFull:
        case BoxType::Outro:
        {
            // outros are made on learned tracks too (their style learned from the track)
            Ctx c;
            c.energy = boxEnergy (song, index);
            c.scratch = song.scratch();
            const auto gi = groups (song);
            if (gi[(size_t) index].group >= 0) { c.groupOffset = gi[(size_t) index].offset; c.groupLen = gi[(size_t) index].len; c.indexInGroup = gi[(size_t) index].index; }
            else { c.groupOffset = 0; c.groupLen = b.len; }
            if (index > 0)
            {
                const BoxType p = song.boxes[(size_t) index - 1].type;
                c.afterBreak = isBreak (p);
                c.afterBigBreak = p == BoxType::Mini || p == BoxType::Filler || p == BoxType::Full || p == BoxType::IntroHalf;
            }
            if (index + 1 < (int) song.boxes.size())
            {
                c.beforeBreak = isBreak (song.boxes[(size_t) index + 1].type);
                const BoxType nx = song.boxes[(size_t) index + 1].type;
                c.beforeDrop = nx == BoxType::Drop || nx == BoxType::IntroFull;
            }
            c.isMain = b.type == BoxType::Drop && b.start == mainDropStart (song);
            c.scale = song.scale;
            if (index + 1 < (int) song.boxes.size())
                for (auto& dl : song.dropLanes)
                    if (dl.role == Role::Acid)
                    {
                        const Box& nx = song.boxes[(size_t) index + 1];
                        c.acidContinues = nx.include.count (isDropType (nx.type) ? dl.uid : 1000 + dl.uid) > 0;
                    }
            if (b.type == BoxType::Outro)
            {
                genOutro (o, song, b, c);
                break;
            }
            genDrop (o, song, b, c);
            break;
        }
        case BoxType::MixCheck: genMixCheck (o, song, b); break;
        case BoxType::Empty: break;
    }
    if (isBreak (b.type)) replicateLearned (o, song, b);
    if (isBreak (b.type)) genBreakExtras (o, song, index);
    if (isBreak (b.type)) replicateLearnedExtras (o, song, b);
    replicateBass (o, song, b);
    applyKickTop (o, song, b);
    // the track's noise swell into its first kick (learned), on the Noise lane
    if (! song.scratch() && song.noiseToBeat > song.noiseFromBeat && song.noiseFromBeat >= 0)
    {
        const double from = std::max (song.noiseFromBeat, b.start * 4.0), to = std::min (song.noiseToBeat, (b.start + b.len) * 4.0);
        if (to > from + 0.1)
            for (int i = 0; i < (int) song.dropLanes.size(); ++i)
                if (song.dropLanes[(size_t) i].role == Role::Noise && song.dropLanes[(size_t) i].enabled)
                    o.add (isDropType (b.type) ? i : kNumBreakLanes + i, from - b.start * 4.0, 100, to - from - 0.02, isDropType (b.type) ? song.dropLanes[(size_t) i].note : kBaseNote);
    }
    std::sort (o.v.begin(), o.v.end(), [] (const Note& x, const Note& y) { return x.beat < y.beat || (! (y.beat < x.beat) && x.lane < y.lane); });
    if (fillsOut != nullptr) *fillsOut = o.fills;
    return o.v;
}

// drop lanes are stored by uid (stable when lanes are reordered); breakdown lanes by their index
static int laneKey (const Song& song, const Box& b, int lane)
{
    if (isDropType (b.type)) return lane >= 0 && lane < (int) song.dropLanes.size() ? song.dropLanes[(size_t) lane].uid : -1;
    if (lane >= kNumBreakLanes) { const int d = lane - kNumBreakLanes; return d < (int) song.dropLanes.size() ? 1000 + song.dropLanes[(size_t) d].uid : -1; }
    return lane;
}

static int laneOfKey (const Song& song, const Box& b, int key)
{
    if (! isDropType (b.type))
    {
        if (key >= 0 && key < kNumBreakLanes) return key;
        for (size_t i = 0; i < song.dropLanes.size(); ++i) if (1000 + song.dropLanes[i].uid == key) return kNumBreakLanes + (int) i;
        return -1;
    }
    for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].uid == key) return (int) i;
    return -1;
}

// density: below 100 the weaker hits go first, above 100 ghost 16ths join in the bars the lane plays
static void applyDensity (std::vector<Note>& v, int lane, int density, uint32_t seed)
{
    if (density == 100) return;
    std::vector<size_t> idx;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].lane == lane) idx.push_back (i);
    if (idx.empty()) return;
    Rng r (mix32 (seed, (uint32_t) lane * 131u + 77u));
    if (density < 100)
    {
        const int remove = (int) std::lround ((double) idx.size() * (100 - density) / 100.0);
        std::vector<std::pair<double, size_t>> order;
        for (auto i : idx) order.push_back ({ v[i].vel + r.uni() * 0.9, i });
        std::sort (order.begin(), order.end());
        std::vector<bool> drop (v.size(), false);
        for (int k = 0; k < remove && k < (int) order.size(); ++k) drop[order[(size_t) k].second] = true;
        std::vector<Note> keep;
        for (size_t i = 0; i < v.size(); ++i) if (! drop[i]) keep.push_back (v[i]);
        v.swap (keep);
        return;
    }
    std::set<int> used, bars;
    for (auto i : idx) { used.insert ((int) std::lround (v[i].beat * 4.0)); bars.insert ((int) (v[i].beat / 4.0)); }
    std::vector<int> free;
    for (int bar : bars) for (int st = 0; st < 16; ++st) if (! used.count (bar * 16 + st)) free.push_back (bar * 16 + st);
    const int add = std::min ((int) free.size(), (int) std::lround ((double) idx.size() * (density - 100) / 100.0));
    const int note = v[idx[0]].note;
    for (int k = 0; k < add; ++k)
    {
        const int pick = r.range (k, (int) free.size() - 1);
        std::swap (free[(size_t) k], free[(size_t) pick]);
        v.push_back ({ lane, free[(size_t) k] * 0.25, 0.25, note, 40 + r.range (0, 18) });
    }
}

// Rate: the lane plays a fixed grid in the bars it plays (1/4, 8ths off-beat, 1/8, 1/16, 1/32); note length follows the rate
static void applyRate (std::vector<Note>& v, int lane, int rate)
{
    if (rate <= 0) return;
    std::map<int, std::vector<Note>> bars;
    for (auto& n : v) if (n.lane == lane) bars[(int) std::floor (n.beat / 4.0 + 1e-9)].push_back (n);
    if (bars.empty()) return;
    v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.lane == lane; }), v.end());
    const double step = rate == 1 ? 1.0 : rate == 2 ? 1.0 : rate == 3 ? 0.5 : rate == 4 ? 0.25 : 0.125;
    const double first = rate == 2 ? 0.5 : 0.0;
    for (auto& kv : bars)
    {
        double vel = 0.0;
        std::map<int, int> notes;
        for (auto& n : kv.second) { vel += n.vel; notes[n.note]++; }
        vel /= (double) kv.second.size();
        int pitch = kv.second.front().note, most = 0;
        for (auto& nc : notes) if (nc.second > most) { most = nc.second; pitch = nc.first; }
        for (double t = first; t < 4.0 - 1e-9; t += step)
        {
            const bool onBeat = std::abs (t - std::round (t)) < 1e-9, onEighth = std::abs (t * 2.0 - std::round (t * 2.0)) < 1e-9;
            double vv = vel;
            if (rate >= 3) vv += onBeat ? 8.0 : onEighth ? 0.0 : -14.0;
            v.push_back ({ lane, kv.first * 4.0 + t, rate == 2 ? 0.5 : step, pitch, std::clamp ((int) std::lround (vv), 30, 127) });
        }
    }
}

// under an off-beat open hat: the closed hat skips the "&" (or moves to the "e" and the "a"), the ride goes on the beat, the rim moves off the "&"
static void clearOffbeat (std::vector<Note>& v, const Song& song, const Box& b)
{
    auto laneOf = [&] (Role r) { for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].enabled && song.dropLanes[i].role == r) return (int) i; return -1; };
    const int oh = laneOf (Role::OpenHat), ch = laneOf (Role::ClosedHat), ride = laneOf (Role::Ride), rim = laneOf (Role::Rim);
    if (oh < 0 || b.muted.count (song.dropLanes[(size_t) oh].uid)) return;   // a muted open hat leaves the others alone
    if (b.geti ("ohStack") == 1) return;   // learned: the open hat is stacked on the closed hat, both play
    std::set<long> open;
    for (auto& n : v) if (n.lane == oh) open.insert (std::lround (n.beat * 4.0));
    if (open.empty()) return;
    auto isAnd = [] (double beat, long& st) { st = std::lround (beat * 4.0); return std::abs (beat * 4.0 - (double) st) < 0.2 && ((st % 4) + 4) % 4 == 2; };
    std::set<long> hatSteps;
    for (auto& n : v) if (n.lane == ch) hatSteps.insert (std::lround (n.beat * 4.0));
    // an open hat on the e or the a: the closed hat just leaves that step to it
    v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n)
    {
        long st = 0;
        if (n.lane != ch || isAnd (n.beat, st)) return false;
        st = std::lround (n.beat * 4.0);
        return std::abs (n.beat * 4.0 - (double) st) < 0.2 && open.count (st) > 0;
    }), v.end());
    std::vector<Note> add;
    for (auto it = v.begin(); it != v.end();)
    {
        long st = 0;
        if (it->lane == ch && isAnd (it->beat, st) && open.count (st))
        {
            // 16ths: just leave the "&" out; off-beat 8ths: move to the "e" and the "a"
            if (! hatSteps.count (st - 1) && ! hatSteps.count (st + 1))
            {
                Note e = *it, a = *it;
                e.beat = (double) (st - 1) * 0.25; a.beat = (double) (st + 1) * 0.25;
                e.vel = a.vel = std::max (40, it->vel - 16);
                add.push_back (e); add.push_back (a);
            }
            it = v.erase (it);
            continue;
        }
        if (it->lane == ride && isAnd (it->beat, st) && open.count (st)) it->beat = (double) (st - 2) * 0.25;
        else if (it->lane == rim && isAnd (it->beat, st) && open.count (st)) it->beat = (double) (st + 1) * 0.25;
        ++it;
    }
    v.insert (v.end(), add.begin(), add.end());
}

// key-following lanes: every interval in their patterns moved into the song's scale
static void snapLanesToKey (std::vector<Note>& v, const Song& song, const Box& b)
{
    const bool drop = isDropType (b.type);
    for (auto& n : v)
    {
        int d = -1, root = 0;
        if (drop) { d = n.lane; root = d >= 0 && d < (int) song.dropLanes.size() ? song.dropLanes[(size_t) d].note : 0; }
        else if (n.lane >= kNumBreakLanes) { d = n.lane - kNumBreakLanes; root = kBaseNote; }
        if (d < 0 || d >= (int) song.dropLanes.size() || ! song.dropLanes[(size_t) d].followsKey) continue;
        if (song.dropLanes[(size_t) d].role == Role::ScreechRiser || song.dropLanes[(size_t) d].role == Role::Acid) continue;   // chromatic climb / already in key
        n.note = std::clamp (root + snapToScale (n.note - root, song.scale), 0, 127);
    }
}

// ---------------------------------------------------------------- velocity shapes
// On top of the lane's notes (generated, learned or your own pattern), in time with the song (a 4-bar wave lines up
// with the 4-bar phrases whatever box it's in). Humanised = the notes as they are.
double waveValue (int shape, double ph, uint32_t seed)
{
    ph -= std::floor (ph);
    switch (shape)
    {
        case 1: return ph < 0.5 ? ph * 2.0 : 2.0 - ph * 2.0;                 // triangle
        case 2: return ph;                                                   // saw: builds, then drops back
        case 3:
        {
            // random smooth: cosine steps between random points, a new point each quarter cycle
            const double t = ph * 4.0;
            const int k = (int) std::floor (t);
            auto rnd = [&] (int i) { Rng r (mix32 (seed, (uint32_t) (i & 3) + 17u)); return r.uni(); };
            const double a = rnd (k), c = rnd (k + 1), f = (1.0 - std::cos ((t - k) * 3.14159265358979)) * 0.5;
            return a + (c - a) * f;
        }
        default: return 0.5 - 0.5 * std::cos (ph * 6.28318530717959);             // sine (0 at the start, 1 half-way)
    }
}

static void applyVelocityShape (std::vector<Note>& v, const Box& b, int lane, const LaneSet& ls)
{
    if (lane < 0 || ls.velShape <= 0) return;
    std::vector<Note*> ns;
    for (auto& n : v) if (n.lane == lane) ns.push_back (&n);
    if (ns.empty()) return;
    std::sort (ns.begin(), ns.end(), [] (const Note* a, const Note* c) { return a->beat < c->beat; });
    const double depth = std::clamp (ls.velDepth, 0, 100) / 100.0;
    if (ls.velShape == 1)
    {
        double sum = 0;
        for (auto* n : ns) sum += n->vel;
        const int flat = std::clamp ((int) std::lround (sum / (double) ns.size()), 1, 127);
        for (auto* n : ns) n->vel = flat;
        return;
    }
    static const double rateBeats[6] = { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
    const double total = std::max (1.0, b.len * 4.0);
    for (size_t i = 0; i < ns.size(); ++i)
    {
        Note& n = *ns[i];
        const double songBeat = b.start * 4.0 + n.beat;
        double f = 1.0;
        switch (ls.velShape)
        {
            case 2: f = 1.0 - depth * (1.0 - waveValue (ls.velWave, songBeat / rateBeats[std::clamp (ls.velRate, 0, 5)] + ls.velPhase / 100.0, (uint32_t) lane * 977u + 5u)); break;
            case 3: f = 1.0 - depth * (1.0 - std::clamp (n.beat / total, 0.0, 1.0)); break;
            case 4: f = 1.0 - depth * std::clamp (n.beat / total, 0.0, 1.0); break;
            case 5:
                if (! ls.accent.empty())
                {
                    const long st = (long) std::floor (songBeat * 4.0 + 0.02);
                    f = std::clamp (ls.accent[(size_t) (st % (long) ls.accent.size())], 0, 100) / 100.0;
                }
                break;
            case 6:
            {
                static const double unit[5] = { 0.0, 0.25, 0.5, 1.0, 4.0 };
                const long k = ls.altEvery <= 0 ? (long) i : (long) std::floor (songBeat / unit[std::clamp (ls.altEvery, 1, 4)] + 0.02);
                const bool soft = ((k % 2) == 0) == ls.altSoftFirst;
                f = soft ? std::clamp (ls.altSoft, 0, 100) / 100.0 : 1.0;
                break;
            }
            default: break;
        }
        double vel = n.vel * f;
        if (ls.velHum > 0)
        {
            Rng r (mix32 (b.seed ^ ((uint32_t) lane * 2654435761u), (uint32_t) std::lround (songBeat * 96.0) + 3u));
            vel += (r.uni() - 0.5) * 2.0 * ls.velHum / 100.0 * 12.0;
        }
        n.vel = std::clamp ((int) std::lround (vel), 1, 127);
    }
}

// accent presets built in (16 steps, %)
const std::vector<std::pair<std::string, std::vector<int>>>& accentPresets()
{
    static const std::vector<std::pair<std::string, std::vector<int>>> p {
        { "On-beat accents", { 100, 60, 75, 60, 100, 60, 75, 60, 100, 60, 75, 60, 100, 60, 75, 60 } },
        { "Off-beat accents", { 60, 70, 100, 70, 60, 70, 100, 70, 60, 70, 100, 70, 60, 70, 100, 70 } },
        { "Chiggity", { 80, 55, 100, 65, 80, 55, 100, 65, 80, 55, 100, 65, 80, 55, 100, 65 } },
        { "3 over 4", { 100, 60, 60, 100, 60, 60, 100, 60, 60, 100, 60, 60, 100, 60, 60, 100 } },
        { "Build", { 55, 58, 61, 64, 67, 70, 73, 76, 79, 82, 85, 88, 91, 94, 97, 100 } },
    };
    return p;
}

// ---------------------------------------------------------------- your own patterns
// The engine still decides where the lane plays; your pattern is what it plays there. Bars the lane plays
// (counting its notes outside fills) get your pattern; a bar it comes into in its second half, or leaves
// before its last beat, gets your pattern only for that part. Fills stay as the engine played them.
static bool userPatternLaneOk (const Song& song, const Box& b, int lane)
{
    if (b.type == BoxType::Empty || b.type == BoxType::MixCheck) return false;
    if (isDropType (b.type)) return lane >= 0 && lane < (int) song.dropLanes.size();
    return lane >= kNumBreakLanes && isExtraBreakLane (song, lane);
}

static void applyUserPattern (std::vector<Note>& v, const Song& song, const Box& b, int lane, int patIndex, const std::vector<FillMark>& allFills)
{
    if (patIndex < 0 || patIndex >= (int) song.patterns.size() || ! userPatternLaneOk (song, b, lane)) return;
    const auto& pat = song.patterns[(size_t) patIndex];
    if (pat.notes.empty() || b.len <= 0) return;
    const bool drop = isDropType (b.type);
    const auto& dl = song.dropLanes[(size_t) (drop ? lane : lane - kNumBreakLanes)];
    std::vector<FillMark> fills;
    for (auto& f : allFills) if (f.lane == lane) fills.push_back (f);
    auto inFill = [&] (double beat) { for (auto& f : fills) if (beat >= f.from - 1e-6 && beat < f.to - 1e-6) return true; return false; };
    // where the lane plays, bar by bar
    const int n = b.len;
    std::vector<int> cnt ((size_t) n, 0);
    std::vector<double> first ((size_t) n, 99.0), last ((size_t) n, -1.0);
    for (auto& x : v)
    {
        if (x.lane != lane || inFill (x.beat)) continue;
        const int b0 = std::clamp ((int) std::floor (x.beat / 4.0 + 1e-6), 0, n - 1);
        const int b1 = std::clamp ((int) std::floor ((x.beat + x.len - 1e-3) / 4.0), b0, n - 1);
        for (int k = b0; k <= b1; ++k)
        {
            const double s = std::max (x.beat - k * 4.0, 0.0);
            ++cnt[(size_t) k];
            first[(size_t) k] = std::min (first[(size_t) k], s);
            last[(size_t) k] = std::max (last[(size_t) k], k == b1 && b1 == b0 ? s : 3.99);
        }
    }
    std::vector<double> from ((size_t) n, 0.0), to ((size_t) n, 0.0);
    for (int k = 0; k < n; ++k)
    {
        if (cnt[(size_t) k] == 0) continue;
        const bool prevOn = k > 0 && cnt[(size_t) k - 1] > 0, nextOn = k + 1 < n && cnt[(size_t) k + 1] > 0;
        from[(size_t) k] = ! prevOn && first[(size_t) k] >= 2.0 - 1e-6 ? std::floor (first[(size_t) k] + 1e-6) : 0.0;
        to[(size_t) k] = ! nextOn && last[(size_t) k] < 3.0 - 1e-6 ? std::floor (last[(size_t) k] + 1e-6) + 1.0 : 4.0;
    }
    // the end of each run of playing bars (a long note doesn't ring past it)
    std::vector<double> runEnd ((size_t) n, 0.0);
    for (int k = n - 1; k >= 0; --k)
        runEnd[(size_t) k] = cnt[(size_t) k] == 0 ? 0.0 : (to[(size_t) k] < 4.0 || k + 1 >= n || cnt[(size_t) k + 1] == 0 || from[(size_t) k + 1] > 0.0) ? k * 4.0 + to[(size_t) k] : runEnd[(size_t) k + 1];
    // the engine's notes go (fills stay), yours come in
    v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& x) { return x.lane == lane && ! inFill (x.beat); }), v.end());
    const bool keyed = dl.followsKey && dl.role != Role::Vocal;
    const int drumNote = drop ? dl.note : (dl.role == Role::Vocal ? kBaseNote + (kBaseNote - dl.note) : kBaseNote);
    const int root = drop ? dl.note : kBaseNote;
    const double hum = pat.humanise > 0 ? std::clamp (b.get ("humanize") / 100.0, 0.0, 1.0) : 0.0;
    const int pbars = std::max (1, pat.bars);
    for (int k = 0; k < n; ++k)
    {
        if (cnt[(size_t) k] == 0) continue;
        const int pb = k % pbars;
        for (auto& p : pat.notes)
        {
            const double off = p.beat - pb * 4.0;
            if (off < -1e-6 || off >= 4.0 - 1e-6) continue;
            if (off < from[(size_t) k] - 1e-6 || off >= to[(size_t) k] - 1e-6) continue;
            const double at = k * 4.0 + off;
            if (inFill (at)) continue;
            Note x;
            x.lane = lane;
            x.beat = at;
            x.len = std::max (1.0 / 64.0, std::min (p.len, runEnd[(size_t) k] - at));
            x.vel = p.vel;
            x.note = std::clamp (keyed ? root + (p.note - pat.baseNote) : drumNote, 0, 127);
            if (hum > 0)
            {
                // the groove on top: accents on the beat, softer off-beats and 16ths, a little life
                Rng hr (mix32 (b.seed ^ ((uint32_t) dl.uid * 2654435761u), (uint32_t) std::lround (at * 96.0) + 7u));
                const double fr = off - std::floor (off + 1e-6);
                double d = std::abs (fr) < 0.02 ? (off < 0.02 ? hum * 8.0 : 0.0) : std::abs (fr - 0.5) < 0.02 ? -hum * 30.0 : -hum * 50.0;
                d += (hr.uni() - 0.5) * 2.0 * hum * 14.0;
                x.vel = std::clamp ((int) std::lround (x.vel + d), 1, 127);
                if (pat.humanise == 2 && x.beat > 0.01) x.beat += (hr.uni() - 0.5) * 2.0 * hum * 0.012;
            }
            v.push_back (x);
        }
    }
}

std::vector<Note> applyUserPatternTo (std::vector<Note> v, const Song& song, int boxIndex, int lane, int pat)
{
    if (boxIndex >= 0 && boxIndex < (int) song.boxes.size()) applyUserPattern (v, song, song.boxes[(size_t) boxIndex], lane, pat, {});
    return v;
}

int userPatternFor (const Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return -1;
    const Box& b = song.boxes[(size_t) boxIndex];
    auto it = b.userPat.find (laneKey (song, b, lane));
    return it == b.userPat.end() || it->second >= (int) song.patterns.size() ? -1 : it->second;
}

bool userPatternAllowed (const Song& song, int boxIndex, int lane)
{
    return boxIndex >= 0 && boxIndex < (int) song.boxes.size() && userPatternLaneOk (song, song.boxes[(size_t) boxIndex], lane);
}

int setUserPattern (Song& song, int boxIndex, int lane, int patIndex, int scope)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return 0;
    const Box& sel = song.boxes[(size_t) boxIndex];
    // the drop lane this row stands for (the same lane in drops and breakdowns)
    const int d = isDropType (sel.type) ? lane : lane - kNumBreakLanes;
    if (d < 0 || d >= (int) song.dropLanes.size()) return 0;
    int changed = 0;
    for (int i = 0; i < (int) song.boxes.size(); ++i)
    {
        Box& b = song.boxes[(size_t) i];
        const bool dropBox = isDropType (b.type);
        const bool wanted = scope == 0 ? i == boxIndex : scope == 1 ? dropBox : scope == 2 ? isBreak (b.type) : (dropBox || isBreak (b.type));
        if (! wanted) continue;
        const int l = dropBox ? d : kNumBreakLanes + d;
        if (! userPatternLaneOk (song, b, l)) continue;
        const int key = laneKey (song, b, l);
        if (patIndex < 0) { if (b.userPat.erase (key)) ++changed; }
        else { b.userPat[key] = patIndex; ++changed; }
    }
    return changed;
}

int addUserPattern (Song& song, const Song::UserPattern& p)
{
    for (size_t i = 0; i < song.patterns.size(); ++i)
    {
        const auto& q = song.patterns[i];
        if (q.name != p.name || q.bars != p.bars || q.notes.size() != p.notes.size()) continue;
        bool same = true;
        for (size_t k = 0; k < q.notes.size() && same; ++k)
            same = std::abs (q.notes[k].beat - p.notes[k].beat) < 1e-4 && q.notes[k].note == p.notes[k].note && q.notes[k].vel == p.notes[k].vel;
        if (same) { song.patterns[i].humanise = p.humanise; return (int) i; }
    }
    song.patterns.push_back (p);
    return (int) song.patterns.size() - 1;
}

Song::UserPattern makeUserPattern (const std::string& name, std::vector<Note> notes, double clipBeats)
{
    Song::UserPattern p;
    p.name = name;
    std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.beat < b.beat || (! (b.beat < a.beat) && a.note < b.note); });
    if (! notes.empty())
    {
        // start from the first bar with a note (a clip dragged from later in the song)
        const double shift = std::floor (notes.front().beat / 4.0 + 1e-6) * 4.0;
        for (auto& n : notes) n.beat -= shift;
        if (clipBeats > 0) clipBeats -= shift;
    }
    double len = 0;
    int low = 127;
    for (auto& n : notes) { len = std::max (len, n.beat + 0.001); low = std::min (low, n.note); }
    if (clipBeats > 0 && clipBeats <= 32.0 + 1e-3) len = std::max (len, clipBeats - 1e-3);
    p.bars = len <= 4.0 ? 1 : len <= 8.0 ? 2 : len <= 16.0 ? 4 : 8;
    for (auto& n : notes) if (n.beat < p.bars * 4.0 - 1e-6) p.notes.push_back (n);
    p.baseNote = p.notes.empty() ? 60 : (low / 12) * 12;   // written in C: the C at or below the lowest note is the root
    p.humanise = patternHumaniseDefault (p.notes);
    return p;
}

// every note at the same velocity, all on the 16th grid: not humanised yet (Velocity); otherwise as written (Off)
int patternHumaniseDefault (const std::vector<Note>& notes)
{
    if (notes.empty()) return 0;
    for (auto& n : notes)
    {
        if (n.vel != notes.front().vel) return 0;
        const double st = n.beat * 4.0;
        if (std::abs (st - std::round (st)) > 0.02) return 0;
    }
    return 1;
}

// raw notes + the lane panel's pattern settings + locks and mutes (level and pitch come on top, in generateBox)
static std::vector<Note> generateCore (const Song& song, int index, const GenOptions& opt)
{
    if (index < 0 || index >= (int) song.boxes.size()) return {};
    const Box& b = song.boxes[(size_t) index];
    std::vector<FillMark> fills;
    std::vector<Note> v = generateRaw (song, index, opt, &fills);
    const bool dropLike = isDropType (b.type) && b.type != BoxType::MixCheck;
    for (auto& kv : b.laneSets)
    {
        const int key = kv.first;
        const LaneSet& ls = kv.second;
        const int lane = laneOfKey (song, b, key);
        if (lane < 0) continue;
        const bool std = isDropType (b.type) && b.standard.count (key) > 0;
        const bool ov = ! std && (ls.seed != 0 || (dropLike && (ls.energy >= 0 || ls.entry > 0)) || (ls.variation >= 0 && hasParam (b.type, "variation")));
        if (ov)
        {
            // the same box made again with this lane's own dice / energy / variation; only this lane's notes are kept
            Song s2 = song;
            Box& b2 = s2.boxes[(size_t) index];
            b2.laneSets.clear();
            if (ls.seed != 0) b2.seed = mix32 (b.seed, ls.seed);
            if (dropLike && ls.energy >= 0) { b2.set ("energyAuto", 1); b2.set ("energy", ls.energy); }
            if (dropLike && (ls.entry > 0 || ls.energy >= 85)) b2.include.insert (key);   // high lane energy: in from bar 1, whatever the build-up
            if (ls.variation >= 0 && hasParam (b.type, "variation")) b2.set ("variation", ls.variation);
            std::vector<FillMark> altFills;
            const auto alt = generateRaw (s2, index, opt, &altFills);
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.lane == lane; }), v.end());
            for (auto& n : alt) if (n.lane == lane) v.push_back (n);
            fills.erase (std::remove_if (fills.begin(), fills.end(), [&] (const FillMark& f) { return f.lane == lane; }), fills.end());
            for (auto& f : altFills) if (f.lane == lane) fills.push_back (f);
        }
        if ((dropLike || (isBreak (b.type) && lane >= kNumBreakLanes)) && ls.entry > 1)
        {
            // comes in at bar n: earlier hits go; a long note (a loop) that runs past that bar starts there instead
            const double cut = (ls.entry - 1) * 4.0;
            for (auto& n : v)
                if (n.lane == lane && n.beat < cut - 1e-6 && n.beat + n.len > cut + 0.25) { n.len -= cut - n.beat; n.beat = cut; }
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.lane == lane && n.beat < cut - 1e-6; }), v.end());
        }
        // Rate keeps the bars the lane plays (energy, Comes In At) and sets the grid; density then thins or fills it
        if (ls.rate > 0 && (isDropType (b.type) || lane >= kNumBreakLanes)) applyRate (v, lane, ls.rate);
        if (! std || ls.rate > 0) applyDensity (v, lane, ls.density, b.seed ^ ls.seed);
    }
    if (isDropType (b.type))
    {
        // learned: the open hat on the e (or the a) instead of the &, and the closed hat on the & and the a
        const int ohStep = b.geti ("ohStep");
        auto laneOfR = [&] (Role r) { for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].enabled && song.dropLanes[i].role == r) return (int) i; return -1; };
        const int ohL = laneOfR (Role::OpenHat), chL = laneOfR (Role::ClosedHat);
        if ((ohStep == 1 || ohStep == 3) && ohL >= 0)
            for (auto& n : v)
                if (n.lane == ohL) { const long s16 = std::lround (n.beat * 4.0); if (std::abs (n.beat * 4.0 - (double) s16) < 0.2 && ((s16 % 4) + 4) % 4 == 2) n.beat += (ohStep - 2) * 0.25; }
        const auto chSet = chL >= 0 ? b.laneSets.find (song.dropLanes[(size_t) chL].uid) : b.laneSets.end();
        if (b.geti ("hatStd") == 2 && chL >= 0 && (chSet == b.laneSets.end() || chSet->second.rate == 0))
        {
            std::vector<Note> add;
            for (auto& n : v)
                if (n.lane == chL) { const long s16 = std::lround (n.beat * 4.0); if (std::abs (n.beat * 4.0 - (double) s16) < 0.2 && ((s16 % 4) + 4) % 4 == 2) { Note a = n; a.beat += 0.25; a.vel = std::max (40, n.vel - 10); add.push_back (a); } }
            v.insert (v.end(), add.begin(), add.end());
        }
        clearOffbeat (v, song, b);
    }
    snapLanesToKey (v, song, b);
    for (auto& kv : b.userPat) applyUserPattern (v, song, b, laneOfKey (song, b, kv.first), kv.second, fills);
    for (auto& kv : b.laneSets) if (! kv.second.velDefault()) applyVelocityShape (v, b, laneOfKey (song, b, kv.first), kv.second);
    const int nLanes = isDropType (b.type) ? (int) song.dropLanes.size() : numBreakRows (song);
    for (int lane = 0; lane < nLanes; ++lane)
    {
        const int key = laneKey (song, b, lane);
        auto it = b.locked.find (key);
        if (it != b.locked.end())
        {
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.lane == lane; }), v.end());
            for (Note n : it->second)
                if (n.beat < b.len * 4.0 + 1.0) { n.lane = lane; v.push_back (n); }
        }
        if (b.muted.count (key))
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.lane == lane; }), v.end());
    }
    std::sort (v.begin(), v.end(), [] (const Note& x, const Note& y) { return x.beat < y.beat || (! (y.beat < x.beat) && x.lane < y.lane); });
    return v;
}

// clean MIDI: per lane and pitch, hits closer than 1/48 beat are one hit (the louder stays), every note ends
// at least 1 tick (1/960 beat) before the next note on that pitch, and no note is shorter than a 64th unless
// the next hit comes sooner than that
static void cleanUpNotes (std::vector<Note>& v)
{
    constexpr double tick = 1.0 / 960.0, same = 1.0 / 48.0, minLen = 1.0 / 16.0;
    std::sort (v.begin(), v.end(), [] (const Note& x, const Note& y)
    {
        if (x.lane != y.lane) return x.lane < y.lane;
        if (x.note != y.note) return x.note < y.note;
        return x.beat < y.beat;
    });
    std::vector<Note> out;
    out.reserve (v.size());
    for (auto& n : v)
    {
        if (! out.empty() && out.back().lane == n.lane && out.back().note == n.note && n.beat - out.back().beat < same)
        {
            if (n.vel > out.back().vel) { out.back().vel = n.vel; out.back().len = std::max (out.back().len, n.len); }
            continue;
        }
        out.push_back (n);
    }
    for (size_t i = 0; i < out.size(); ++i)
    {
        Note& n = out[i];
        n.len = std::max (n.len, minLen);
        if (i + 1 < out.size() && out[i + 1].lane == n.lane && out[i + 1].note == n.note)
            n.len = std::min (n.len, out[i + 1].beat - n.beat - 2.0 * tick);   // 2 ticks so rounding to the file's grid still leaves a gap
        n.len = std::max (n.len, tick);
    }
    std::sort (out.begin(), out.end(), [] (const Note& x, const Note& y) { return x.beat < y.beat || (! (y.beat < x.beat) && x.lane < y.lane); });
    v.swap (out);
}

std::vector<Note> generateBox (const Song& song, int index, const GenOptions& opt)
{
    std::vector<Note> v = generateCore (song, index, opt);
    if (v.empty()) return v;

    const Box& b = song.boxes[(size_t) index];
    for (auto& kv : b.laneSets)
    {
        const LaneSet& ls = kv.second;
        if (ls.level == 100 && ls.pitch == 0) continue;
        const int lane = laneOfKey (song, b, kv.first);
        for (auto& n : v)
            if (n.lane == lane)
            {
                n.vel = std::clamp ((int) std::lround (n.vel * ls.level / 100.0), 1, 127);
                n.note = std::clamp (n.note + ls.pitch, 0, 127);
            }
    }
    if (b.repMode != 0 && ! opt.noRepair)
    {
        // REPAIR on top: the hits it took out go, the ones it filled in come in (not on a lane muted, locked or
        // playing your own pattern since)
        auto frozen = [&] (int lane) { const int key = laneKey (song, b, lane); return b.muted.count (key) || b.locked.count (key) || b.userPat.count (key); };
        for (auto& d : b.repDel)
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.lane == d.lane && std::abs (n.beat - d.beat) < 1e-3 && ! frozen (n.lane); }), v.end());
        for (auto& a : b.repAdd) if (! frozen (a.lane)) v.push_back (a);
    }
    if (b.lockOn && ! opt.noLock)
    {
        auto frozen = [&] (int lane) { const int key = laneKey (song, b, lane); return b.muted.count (key) || b.locked.count (key) || b.userPat.count (key); };
        for (auto& d : b.lockDel)
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.lane == d.lane && std::abs (n.beat - d.beat) < 1e-3 && ! frozen (n.lane); }), v.end());
        for (auto& a : b.lockAdd) if (! frozen (a.lane)) v.push_back (a);
    }
    cleanUpNotes (v);
    return v;
}

// ---------------------------------------------------------------- REPAIR
// Each lane's groove, made solid: the bars of a box are lined up (in a 1-, 2- or 4-bar cycle) and every 32nd step
// gets a vote. Fill Gaps: a step most bars play but this bar missed is filled in (the velocity following the lane's
// build), a hit only this bar plays is taken out; phrase ends (every 4th bar, the last bar) keep their fills.
// Straighten: every bar plays the main pattern. Across lanes: no closed hat on the open hat's step, no kick on a
// hardcore stab.
static bool repairableRole (Role r)
{
    return ! (r == Role::Riser || r == Role::RevCrash || r == Role::Downlifter || r == Role::Crash || r == Role::Impact
              || r == Role::ScreechRiser || r == Role::Acid || r == Role::Vocal || r == Role::VocalChop);
}

int repairBox (Song& song, int index, bool straighten)
{
    if (index < 0 || index >= (int) song.boxes.size()) return 0;
    Box& b = song.boxes[(size_t) index];
    b.repAdd.clear(); b.repDel.clear(); b.repMode = 0;
    if (b.type == BoxType::Empty || b.type == BoxType::MixCheck || b.len < 3) return 0;
    GenOptions o2;
    o2.noRepair = true;
    o2.noLock = true;
    const std::vector<Note> v = generateBox (song, index, o2);
    const bool drop = isDropType (b.type);
    const int nLanes = drop ? (int) song.dropLanes.size() : numBreakRows (song);
    const int n = b.len;
    auto isFill = [&] (int bar) { return bar % 4 == 3 || bar == n - 1; };
    std::vector<Note> add, del;
    for (int lane = 0; lane < nLanes; ++lane)
    {
        const Role r = drop ? song.dropLanes[(size_t) lane].role : breakRowRole (song, lane);
        if (! repairableRole (r)) continue;
        const int key = laneKey (song, b, lane);
        if (b.muted.count (key) || b.locked.count (key) || b.userPat.count (key)) continue;
        // the lane's hits, bar by bar, on a 32nd grid
        std::vector<std::map<int, Note>> bars ((size_t) n);
        for (auto& x : v)
        {
            if (x.lane != lane) continue;
            const int bar = std::clamp ((int) std::floor (x.beat / 4.0 + 1.0 / 64.0), 0, n - 1);
            const int st = std::clamp ((int) std::lround ((x.beat - bar * 4.0) * 8.0), 0, 31);
            bars[(size_t) bar].emplace (st, x);
        }
        std::vector<int> voters;
        for (int bar = 0; bar < n; ++bar) if (! bars[(size_t) bar].empty() && ! isFill (bar)) voters.push_back (bar);
        if (voters.size() < 3) continue;
        // the cycle: the shortest of 1, 2, 4 bars that agrees about as well as the best
        auto agreement = [&] (int L, bool& ok)
        {
            double agree = 0, total = 0;
            ok = true;
            for (int p = 0; p < L; ++p)
            {
                std::vector<int> grp;
                for (int bar : voters) if (bar % L == p) grp.push_back (bar);
                if (grp.size() < 2) { ok = false; continue; }
                for (int st = 0; st < 32; ++st)
                {
                    int c = 0;
                    for (int bar : grp) c += bars[(size_t) bar].count (st) > 0;
                    agree += std::max (c, (int) grp.size() - c);
                    total += (double) grp.size();
                }
            }
            return total > 0 ? agree / total : 0.0;
        };
        int cycle = 1; double best = 0;
        std::map<int, double> ag;
        for (int L : { 1, 2, 4 }) { bool ok; const double a = agreement (L, ok); if (ok) { ag[L] = a; best = std::max (best, a); } }
        for (int L : { 1, 2, 4 }) if (ag.count (L) && ag[L] >= best - 0.02) { cycle = L; break; }
        for (int bar = 0; bar < n; ++bar)
        {
            if (bars[(size_t) bar].empty() || isFill (bar)) continue;   // a bar the lane rests in stays resting; fills stay
            // the vote: the other bars of this 8-bar phrase (a breakdown changes groove from phrase to phrase)
            std::vector<int> grp;
            for (int o : voters) if (o % cycle == bar % cycle && o != bar && o / 8 == bar / 8) grp.push_back (o);
            if (grp.size() < 2) continue;
            // hits no other bar of the phrase plays: one on its own is a stray, several together are a fill
            int odd = 0;
            for (auto& kv : bars[(size_t) bar])
            {
                bool elsewhere = false;
                for (int o : grp) elsewhere = elsewhere || bars[(size_t) o].count (kv.first) > 0;
                odd += ! elsewhere;
            }
            for (int st = 0; st < 32; ++st)
            {
                std::vector<int> with;
                for (int o : grp) if (bars[(size_t) o].count (st)) with.push_back (o);
                const double share = (double) with.size() / (double) grp.size();
                const bool has = bars[(size_t) bar].count (st) > 0;
                const bool want = straighten ? share >= 0.5 : share >= 0.6 && with.size() >= 2;
                const bool drop2 = straighten ? share < 0.5 : share <= 0.0 && odd == 1 && grp.size() >= 2;
                if (! has && want)
                {
                    // fill it in: the velocity between the nearest bars that play it (a build keeps building)
                    int before = -1, after = -1;
                    for (int o : with) { if (o < bar) before = o; if (o > bar && after < 0) after = o; }
                    const Note& ref = bars[(size_t) (before >= 0 ? before : after)].at (st);
                    Note x = ref;
                    x.beat = bar * 4.0 + st / 8.0;
                    if (before >= 0 && after >= 0)
                    {
                        const int v0 = bars[(size_t) before].at (st).vel, v1 = bars[(size_t) after].at (st).vel;
                        x.vel = (int) std::lround (v0 + (v1 - v0) * (double) (bar - before) / (double) (after - before));
                    }
                    x.lane = lane;
                    add.push_back (x);
                }
                else if (has && drop2) del.push_back (bars[(size_t) bar].at (st));
            }
        }
    }
    // across lanes
    auto laneOfRole = [&] (Role r) { for (int l = 0; l < nLanes; ++l) if ((drop ? song.dropLanes[(size_t) l].role : breakRowRole (song, l)) == r) return l; return -1; };
    auto plays = [&] (int lane, double beat)
    {
        for (auto& x : v) if (x.lane == lane && std::abs (x.beat - beat) < 1.0 / 32.0) { bool gone = false; for (auto& d : del) gone = gone || (d.lane == lane && std::abs (d.beat - x.beat) < 1e-3); if (! gone) return true; }
        for (auto& x : add) if (x.lane == lane && std::abs (x.beat - beat) < 1.0 / 32.0) return true;
        return false;
    };
    const int ch = drop ? laneOfRole (Role::ClosedHat) : BK_CHat, oh = drop ? laneOfRole (Role::OpenHat) : BK_OHat;
    const int stab = laneOfRole (Role::HardcoreStab);
    auto lanesOf = [&] (int lane, std::vector<Note> notes) { std::vector<Note> out; for (auto& x : notes) if (x.lane == lane) out.push_back (x); return out; };
    std::vector<Note> all = v;
    for (auto& x : add) all.push_back (x);
    for (auto& x : all)
    {
        const bool gone = std::any_of (del.begin(), del.end(), [&] (const Note& d) { return d.lane == x.lane && std::abs (d.beat - x.beat) < 1e-3; });
        if (gone) continue;
        bool kill = false;
        if (ch >= 0 && oh >= 0 && x.lane == ch && plays (oh, x.beat)) kill = true;                           // the open hat's step: no closed hat
        if (! drop && stab >= 0 && (x.lane == BK_Kick || x.lane == BK_KickThin) && plays (stab, x.beat)) kill = true;   // a stab, not a kick
        if (! kill) continue;
        const auto it = std::find_if (add.begin(), add.end(), [&] (const Note& a) { return a.lane == x.lane && std::abs (a.beat - x.beat) < 1e-3; });
        if (it != add.end()) add.erase (it); else del.push_back (x);
    }
    (void) lanesOf;
    b.repAdd = add; b.repDel = del;
    b.repMode = straighten ? 2 : 1;
    return (int) (add.size() + del.size());
}

// ---------------------------------------------------------------- GROOVE LOCK
// Every 8-bar section becomes one groove all lanes follow (it may change from section to section): each lane plays
// the pattern most bars of the section agree on (phrase ends keep their fills), hits off the grid snap to the 16th,
// and the lanes lock together: no closed hat on the open hat's step, no percussion on the kick's click, an open hat
// that sits on the kick (70 %+ of its hits) moves to the off-beat, no kick under a hardcore stab.
int grooveLockBox (Song& song, int index)
{
    if (index < 0 || index >= (int) song.boxes.size()) return 0;
    Box& b = song.boxes[(size_t) index];
    b.lockAdd.clear(); b.lockDel.clear(); b.lockOn = false;
    if (b.type == BoxType::Empty || b.type == BoxType::MixCheck || b.len < 2) return 0;
    GenOptions o2;
    o2.noLock = true;
    const std::vector<Note> v = generateBox (song, index, o2);   // with its REPAIR, if any
    const bool drop = isDropType (b.type);
    const int nLanes = drop ? (int) song.dropLanes.size() : numBreakRows (song);
    const int n = b.len;
    auto isFill = [&] (int bar) { return bar % 4 == 3 || bar == n - 1; };
    auto roleOf = [&] (int l) { return drop ? song.dropLanes[(size_t) l].role : breakRowRole (song, l); };
    auto frozen = [&] (int l) { const int key = laneKey (song, b, l); return b.muted.count (key) || b.locked.count (key) || b.userPat.count (key); };
    std::vector<Note> add, del;
    // the kick's beats (what everything locks to)
    std::set<long> kickAt;
    for (auto& x : v)
    {
        const Role r = roleOf (x.lane);
        if (isKickRole (r) || r == Role::KickThin || r == Role::KickTop || (! drop && (x.lane == BK_Kick || x.lane == BK_KickThin || x.lane == BK_KickTop)))
            kickAt.insert (std::lround (x.beat * 8.0));
    }
    for (int lane = 0; lane < nLanes; ++lane)
    {
        const Role r = roleOf (lane);
        if (! repairableRole (r) || frozen (lane) || isBassRole (r) || isKickRole (r) || r == Role::KickThin || r == Role::KickTop) continue;
        std::vector<Note> ln;
        for (auto& x : v) if (x.lane == lane) ln.push_back (x);
        if (ln.empty()) continue;
        // an open hat sitting on the kick moves to the off-beat
        if (r == Role::OpenHat && ! kickAt.empty())
        {
            int on = 0;
            for (auto& x : ln) on += kickAt.count (std::lround (x.beat * 8.0)) > 0;
            if (on * 10 >= (int) ln.size() * 7)
            {
                for (auto& x : ln) { del.push_back (x); Note y = x; y.beat += 0.5; if (y.beat < n * 4.0 - 1e-6) add.push_back (y); }
                continue;
            }
        }
        // bar by bar on the 16th grid (a hit off the grid snaps to the nearest 16th)
        std::vector<std::map<int, Note>> bars ((size_t) n);
        for (auto& x : ln)
        {
            const int bar = std::clamp ((int) std::floor (x.beat / 4.0 + 1.0 / 32.0), 0, n - 1);
            const int st = std::clamp ((int) std::lround ((x.beat - bar * 4.0) * 4.0), 0, 15);
            const double snapped = bar * 4.0 + st * 0.25;
            if (std::abs (snapped - x.beat) > 0.02 && ! isFill (bar)) { del.push_back (x); Note y = x; y.beat = snapped; if (! bars[(size_t) bar].count (st)) add.push_back (y); }
            bars[(size_t) bar].emplace (st, x);
        }
        for (int sec = 0; sec * 8 < n; ++sec)
        {
            std::vector<int> voters;
            for (int bar = sec * 8; bar < std::min (n, sec * 8 + 8); ++bar) if (! isFill (bar) && ! bars[(size_t) bar].empty()) voters.push_back (bar);
            if (voters.size() < 3) continue;
            std::array<int, 16> cnt {};
            std::array<Note, 16> ref {};
            for (int bar : voters) for (auto& kv : bars[(size_t) bar]) { ++cnt[(size_t) kv.first]; ref[(size_t) kv.first] = kv.second; }
            for (int bar : voters)
            {
                for (int st = 0; st < 16; ++st)
                {
                    const bool want = cnt[(size_t) st] * 2 > (int) voters.size();
                    const bool has = bars[(size_t) bar].count (st) > 0;
                    if (want && ! has) { Note y = ref[(size_t) st]; y.beat = bar * 4.0 + st * 0.25; y.lane = lane; add.push_back (y); }
                    else if (! want && has) del.push_back (bars[(size_t) bar].at (st));
                }
            }
        }
    }
    // across lanes: the open hat's step keeps no closed hat; percussion off the kick's click; no kick under a stab
    auto present = [&] (Role want, double beat)
    {
        for (auto& x : v)
            if (roleOf (x.lane) == want && std::abs (x.beat - beat) < 0.02
                && ! std::any_of (del.begin(), del.end(), [&] (const Note& d) { return d.lane == x.lane && std::abs (d.beat - x.beat) < 1e-3; })) return true;
        for (auto& x : add) if (roleOf (x.lane) == want && std::abs (x.beat - beat) < 0.02) return true;
        return false;
    };
    std::vector<Note> all = v;
    for (auto& x : add) all.push_back (x);
    for (auto& x : all)
    {
        if (frozen (x.lane)) continue;
        if (std::any_of (del.begin(), del.end(), [&] (const Note& d) { return d.lane == x.lane && std::abs (d.beat - x.beat) < 1e-3; })) continue;
        const Role r = roleOf (x.lane);
        bool kill = false;
        const int sbar = (int) std::floor ((b.start * 4.0 + x.beat + 0.01) / 4.0);
        const bool stackedHere = drop ? b.geti ("ohStack") == 1
                                      : (sbar >= 0 && sbar < (int) song.learned.size() && song.learned[(size_t) sbar].stacked);
        if ((r == Role::ClosedHat || (! drop && x.lane == BK_CHat)) && present (Role::OpenHat, x.beat) && ! stackedHere) kill = true;
        const bool perc = r == Role::Ride || r == Role::Shaker || r == Role::Tambourine || r == Role::Cowbell || r == Role::MetalHit || r == Role::Rim || r == Role::Conga;
        if (perc && kickAt.count (std::lround (x.beat * 8.0))) kill = true;
        if (! drop && (x.lane == BK_Kick || x.lane == BK_KickThin) && present (Role::HardcoreStab, x.beat)) kill = true;
        if (! kill) continue;
        const auto it = std::find_if (add.begin(), add.end(), [&] (const Note& a) { return a.lane == x.lane && std::abs (a.beat - x.beat) < 1e-3; });
        if (it != add.end()) add.erase (it); else del.push_back (x);
    }
    // a hit both added and taken out cancels
    for (auto it = add.begin(); it != add.end();)
    {
        auto d = std::find_if (del.begin(), del.end(), [&] (const Note& x) { return x.lane == it->lane && std::abs (x.beat - it->beat) < 1e-3; });
        if (d != del.end()) { del.erase (d); it = add.erase (it); } else ++it;
    }
    b.lockAdd = add; b.lockDel = del; b.lockOn = true;
    return (int) (add.size() + del.size());
}

void undoGrooveLock (Song& song, int index)
{
    if (index < 0 || index >= (int) song.boxes.size()) return;
    Box& b = song.boxes[(size_t) index];
    b.lockAdd.clear(); b.lockDel.clear(); b.lockOn = false;
}

// a lane that heard something in this learned breakdown, but not confidently (it stays out; a faint dot says so)
bool laneHeardUnsure (const Song& song, int index, int lane)
{
    if (song.scratch() || song.unsureBars.empty() || index < 0 || index >= (int) song.boxes.size()) return false;
    const Box& b = song.boxes[(size_t) index];
    if (! isBreak (b.type)) return false;
    const int bit = lane == BK_Clap ? 1 : lane == BK_Snare ? 2 : lane == BK_Toms ? 4 : 0;
    if (bit == 0) return false;
    const int part = lane == BK_Clap ? Song::HitClap : lane == BK_Snare ? Song::HitSnare : Song::HitTom;
    for (auto& h : song.learnedHits) if (h.part == part && h.beat >= b.start * 4.0 - 1e-3 && h.beat < (b.start + b.len) * 4.0 - 1e-3) return false;   // heard for sure
    for (int x = b.start; x < b.start + b.len && x < (int) song.unsureBars.size(); ++x) if ((song.unsureBars[(size_t) x] - '0') & bit) return true;
    return false;
}

void undoRepair (Song& song, int index)
{
    if (index < 0 || index >= (int) song.boxes.size()) return;
    Box& b = song.boxes[(size_t) index];
    b.repAdd.clear(); b.repDel.clear(); b.repMode = 0;
}

const LaneSet* laneSetFor (const Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return nullptr;
    const Box& b = song.boxes[(size_t) boxIndex];
    auto it = b.laneSets.find (laneKey (song, b, lane));
    return it == b.laneSets.end() ? nullptr : &it->second;
}

LaneSet& editLaneSet (Song& song, int boxIndex, int lane)
{
    Box& b = song.boxes[(size_t) boxIndex];
    return b.laneSets[laneKey (song, b, lane)];
}

void resetLaneSet (Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return;
    Box& b = song.boxes[(size_t) boxIndex];
    b.laneSets.erase (laneKey (song, b, lane));
}

void tidyLaneSets (Box& b)
{
    for (auto it = b.laneSets.begin(); it != b.laneSets.end();)
        it = it->second.isDefault() && it->second.hist.empty() ? b.laneSets.erase (it) : std::next (it);
}

int applyLaneSetEverywhere (Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return 0;
    const Box& src = song.boxes[(size_t) boxIndex];
    const bool drop = isDropType (src.type);
    const int key = laneKey (song, src, lane);
    LaneSet from;
    if (auto it = src.laneSets.find (key); it != src.laneSets.end()) from = it->second;
    int n = 0;
    for (int i = 0; i < (int) song.boxes.size(); ++i)
    {
        if (i == boxIndex) continue;
        Box& b = song.boxes[(size_t) i];
        if (drop ? ! isDropType (b.type) : ! isBreak (b.type)) continue;
        LaneSet& to = b.laneSets[key];
        to.energy = from.energy; to.variation = from.variation; to.density = from.density;
        to.level = from.level; to.pitch = from.pitch;
        to.entry = std::min (from.entry, b.len);
        tidyLaneSets (b);
        ++n;
    }
    return n;
}

std::vector<Note> wholeSongDrops (const Song& song, const GenOptions& opt)
{
    std::vector<Note> all;
    for (size_t i = 0; i < song.boxes.size(); ++i)
        if (isDropType (song.boxes[i].type))
            for (Note n : generateBox (song, (int) i, opt))
            {
                n.beat += song.boxes[i].start * 4.0;
                all.push_back (n);
            }
    return all;
}

std::vector<Note> wholeSongBreaks (const Song& song, const GenOptions& opt)
{
    std::vector<Note> all;
    for (size_t i = 0; i < song.boxes.size(); ++i)
        if (isBreak (song.boxes[i].type))
            for (Note n : generateBox (song, (int) i, opt))
            {
                n.beat += song.boxes[i].start * 4.0;
                all.push_back (n);
            }
    return all;
}

void lockLane (Song& song, int boxIndex, int lane, const GenOptions& opt)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return;
    std::vector<Note> cur;
    for (auto& n : generateCore (song, boxIndex, opt))   // before level / pitch: those still apply on top of a locked lane
        if (n.lane == lane) cur.push_back (n);
    Box& b = song.boxes[(size_t) boxIndex];
    b.locked[laneKey (song, b, lane)] = cur;
}

void unlockLane (Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return;
    Box& b = song.boxes[(size_t) boxIndex];
    b.locked.erase (laneKey (song, b, lane));
}

bool isLaneLocked (const Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return false;
    const Box& b = song.boxes[(size_t) boxIndex];
    return b.locked.count (laneKey (song, b, lane)) > 0;
}

bool isLaneMuted (const Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return false;
    const Box& b = song.boxes[(size_t) boxIndex];
    return b.muted.count (laneKey (song, b, lane)) > 0;
}

std::vector<std::pair<int, int>> rollingSteps (int pattern)
{
    std::vector<std::pair<int, int>> s;
    switch (pattern)
    {
        case 1: for (int b = 0; b < 4; ++b) s.push_back ({ b * 4 + 3, 104 }); break;                                       // classic: just before each beat
        case 2: for (int b = 0; b < 4; ++b) { s.push_back ({ b * 4 + 2, 86 }); s.push_back ({ b * 4 + 3, 104 }); } break;   // gallop
        case 3: for (int b = 0; b < 4; ++b) s.push_back ({ b * 4 + 2, 100 }); break;                                       // off-beat
        default: for (int b = 0; b < 4; ++b) { s.push_back ({ b * 4 + 1, 72 }); s.push_back ({ b * 4 + 2, 86 }); s.push_back ({ b * 4 + 3, 100 }); } break;
    }
    return s;
}

Role breakKickRole (const Song& song, int boxIndex)
{
    for (int i = boxIndex + 1; i < (int) song.boxes.size(); ++i)
    {
        const Box& b = song.boxes[(size_t) i];
        if (! isDropType (b.type)) continue;
        if (b.type == BoxType::MixCheck) break;
        const int sel = b.geti ("kick");
        return sel == 1 ? Role::KickSecondary : sel == 2 ? Role::KickThird : Role::Kick;
    }
    return Role::Kick;
}

bool isLaneStandard (const Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size() || lane < 0 || lane >= (int) song.dropLanes.size()) return false;
    const Box& b = song.boxes[(size_t) boxIndex];
    if (b.type == BoxType::MixCheck && b.get ("variation") <= 0.0) return true;
    return isDropType (b.type) && b.standard.count (song.dropLanes[(size_t) lane].uid) > 0;
}

void setLaneStandard (Song& song, int boxIndex, int lane, bool on)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size() || lane < 0 || lane >= (int) song.dropLanes.size()) return;
    Box& b = song.boxes[(size_t) boxIndex];
    if (! isDropType (b.type)) return;
    const int uid = song.dropLanes[(size_t) lane].uid;
    if (on) { b.standard.insert (uid); b.locked.erase (uid); }
    else b.standard.erase (uid);
}

bool isLaneIncluded (const Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return false;
    const Box& b = song.boxes[(size_t) boxIndex];
    if (isBreak (b.type))
    {
        if (! isExtraBreakLane (song, lane)) return false;
        const int key = laneKey (song, b, lane);
        return defaultBreakIn (breakRowRole (song, lane), b.type) ? ! b.notIncluded.count (key) : b.include.count (key) > 0;
    }
    if (lane < 0 || lane >= (int) song.dropLanes.size()) return false;
    return isDropType (b.type) && b.include.count (song.dropLanes[(size_t) lane].uid) > 0;
}

void setLaneIncluded (Song& song, int boxIndex, int lane, bool on)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return;
    Box& b = song.boxes[(size_t) boxIndex];
    if (isBreak (b.type))
    {
        if (! isExtraBreakLane (song, lane)) return;
        const int key = laneKey (song, b, lane);
        if (defaultBreakIn (breakRowRole (song, lane), b.type)) { if (on) b.notIncluded.erase (key); else b.notIncluded.insert (key); }
        else { if (on) b.include.insert (key); else b.include.erase (key); }
        return;
    }
    if (lane < 0 || lane >= (int) song.dropLanes.size()) return;
    if (! isDropType (b.type) || b.type == BoxType::MixCheck) return;
    const int uid = song.dropLanes[(size_t) lane].uid;
    if (on) b.include.insert (uid);
    else b.include.erase (uid);
}

void setBreakLaneIncludedEverywhere (Song& song, int lane, bool on)
{
    for (int i = 0; i < (int) song.boxes.size(); ++i) if (isBreak (song.boxes[(size_t) i].type)) setLaneIncluded (song, i, lane, on);
}

void setLaneIncludedEverywhere (Song& song, int lane, bool on)
{
    for (int i = 0; i < (int) song.boxes.size(); ++i) setLaneIncluded (song, i, lane, on);
}

std::set<int> diceLaneChoice (const Song& song, const Box& b, double energy)
{
    std::set<int> out;
    if (b.type == BoxType::MixCheck || b.geti ("diceLanes") != 1) return out;
    std::vector<int> pool;
    for (size_t i = 0; i < song.dropLanes.size(); ++i)
    {
        const auto& l = song.dropLanes[i];
        if (l.enabled && isDiceOptional (l.role) && ! b.include.count (l.uid)) pool.push_back ((int) i);
    }
    if (pool.empty()) return out;
    // more lanes at higher energy: about a fifth of them at low energy, four fifths in the main drop
    const int n = std::clamp ((int) std::lround ((double) pool.size() * (0.2 + 0.6 * std::clamp (energy, 0.0, 1.0))), 1, (int) pool.size());
    Rng r (mix32 (b.seed, 0x6c616e65u));
    for (int i = (int) pool.size() - 1; i > 0; --i) std::swap (pool[(size_t) i], pool[(size_t) r.range (0, i)]);
    for (int i = 0; i < n; ++i) out.insert (pool[(size_t) i]);
    return out;
}

void setLaneStandardEverywhere (Song& song, int lane, bool on)
{
    for (int i = 0; i < (int) song.boxes.size(); ++i)
        if (isDropType (song.boxes[(size_t) i].type)) setLaneStandard (song, i, lane, on);
}

void setLaneMuted (Song& song, int boxIndex, int lane, bool muted)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return;
    Box& b = song.boxes[(size_t) boxIndex];
    const int key = laneKey (song, b, lane);
    if (muted) b.muted.insert (key);
    else b.muted.erase (key);
}
} // namespace bb
