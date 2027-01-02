// Engine tests for Breakdown Builder (no JUCE).
// g++ -O2 -std=c++17 -ISource -ITools Tools/EngineTest.cpp Source/Model.cpp Source/Analyzer.cpp Source/Generator.cpp Source/Synth.cpp Source/LaneCards.cpp -o EngineTest
// ./EngineTest [1 Restricted] [2 8-bar clip] [3 40-bar clip] [4 Bounce Back] [5 outro] [6 Tunnel Vision] [7 Crowd Operator]
//              [8 The Age Of Love clip] [9 Time for Acid] [10 No Signal clip]   (all optional; run from the project folder so Tools/answers is found)
#include "Analyzer.h"
#include "Generator.h"
#include "LaneCards.h"
#include "Synth.h"
#include "WavIO.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <array>
#include <cmath>

using namespace bb;
static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++fails; std::printf ("  FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static int countLane (const std::vector<Note>& v, int lane) { int c = 0; for (auto& n : v) c += n.lane == lane; return c; }

// renders a song's MIDI (drops + breakdowns) with the built-in sounds
static void renderSong (const Song& song, double sr, std::vector<float>& L, std::vector<float>& R)
{
    Sounds snd;
    snd.build (sr, song.bpm, 4.0);
    const double spb = 60.0 / song.bpm * sr;
    const int total = (int) (song.bars * 4 * spb) + (int) sr;
    L.assign ((size_t) total, 0.0f);
    R.assign ((size_t) total, 0.0f);
    auto place = [&] (SampleRef s, double beat, int vel, int note, int base)
    {
        if (! s) return;
        const int p = (int) std::lround (beat * spb);
        const double rate = std::pow (2.0, (note - base) / 12.0);
        const float g = (float) std::pow (vel / 127.0, 1.5) * 0.7f;
        for (int i = 0; ; ++i)
        {
            const double sp = i * rate;
            const int k = (int) sp;
            if (k + 1 >= s->size() || p + i >= total) break;
            L[(size_t) (p + i)] += s->l[(size_t) k] * g;
            R[(size_t) (p + i)] += s->r[(size_t) k] * g;
        }
    };
    for (auto& n : wholeSongDrops (song))
    {
        if (n.lane < 0 || n.lane >= (int) song.dropLanes.size()) { place (snd.get (Role::KickThin), n.beat, n.vel, 60, 60); continue; }   // the outro's Kick Thin
        place (snd.get (song.dropLanes[(size_t) n.lane].role), n.beat, n.vel, n.note, song.dropLanes[(size_t) n.lane].note);
    }
    for (auto& n : wholeSongBreaks (song))
    {
        const Role r = breakRowRole (song, n.lane);
        place ((r == Role::Riser || r == Role::Downlifter) ? snd.sweep (r, (int) (n.len * spb)) : snd.get (r), n.beat, n.vel, n.note, kBaseNote);
    }
    float pk = 1e-9f;
    for (size_t i = 0; i < L.size(); ++i) pk = std::max ({ pk, std::abs (L[i]), std::abs (R[i]) });
    for (size_t i = 0; i < L.size(); ++i) { L[i] *= 0.9f / pk; R[i] *= 0.9f / pk; }
}

int main (int argc, char** argv)
{
    // ================================================================ analyser on the real track (optional)
    if (argc > 1)
    {
        std::printf ("Analyser: %s\n", argv[1]);
        WavData w;
        CHECK (readWav (argv[1], w), "read track");
        auto a = analyseTrack (w.mono, w.sr);
        CHECK (a.ok && std::abs (a.bpm - 160.0) < 0.01, "tempo %.2f", a.bpm);
        std::string got;
        for (auto& b : a.boxes) got += std::string (typeId (b.type)) + ":" + std::to_string (b.start + 1) + "-" + std::to_string (b.start + b.len) + " ";
        const std::string want = "introhalf:1-8 drop:9-15 smallmini:16-16 drop:17-23 smallmini:24-24 full:25-40 drop:41-47 smallmini:48-48 drop:49-55 smallmini:56-56 full:57-96 "
                                 "drop:97-103 smallmini:104-104 drop:105-111 smallmini:112-112 drop:113-119 smallmini:120-120 drop:121-127 smallmini:128-128 drop:129-135 "
                                 "smallmini:136-136 drop:137-143 outro:144-148 ";
        CHECK (got == want, "timeline:\n    got  %s\n    want %s", got.c_str(), want.c_str());
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        const int f40 = song.boxAtBar (60);
        CHECK (f40 >= 0 && song.boxes[(size_t) f40].len == 40 && fullMode (song, f40) == "follow", "40-bar breakdown follows your kicks");
        CHECK (mainDropStart (song) == 96, "main drop starts at bar 97 (%d)", mainDropStart (song) + 1);
        const int d1 = song.boxAtBar (8), d2 = song.boxAtBar (40), dm = song.boxAtBar (100);
        CHECK (boxEnergy (song, d1) < boxEnergy (song, d2) && boxEnergy (song, d2) < boxEnergy (song, dm) && boxEnergy (song, dm) == 1.0, "energy builds to the main drop");
        {
            // follow mode writes your kick returns: full kicks on K bars, thin kicks on k bars (bars 89-94: K K K k k k)
            auto fn = generateBox (song, f40);
            const Box& fb40 = song.boxes[(size_t) f40];
            bool allK = true;
            for (int bar = fb40.start; bar < fb40.start + fb40.len; ++bar)
            {
                const char c = bar < (int) song.kickMap.size() ? song.kickMap[(size_t) bar] : '.';
                if (c != 'K' && c != 'k') continue;
                int full = 0, thin = 0;
                for (auto& n : fn)
                    if (fb40.start + (int) std::floor (n.beat / 4.0 + 0.01) == bar) { full += n.lane == BK_Kick; thin += n.lane == BK_KickThin; }
                int want2 = 0, want1 = 0;
                for (int j = 0; j < 4; ++j) { const char q = song.kickBeats[(size_t) (bar * 4 + j)]; want2 += q == '2'; want1 += q >= '1'; }
                if ((c == 'K' && full != want2) || (c == 'k' && thin != want1)) { allK = false; std::printf ("   bar %d (%c): kick %d thin %d (track %d/%d)\n", bar + 1, c, full, thin, want2, want1); }
            }
            CHECK (allK, "learned breakdown kicks match the track beat by beat (full on K bars, thin on k bars)");
        }
        CHECK (song.boxes.back().type == BoxType::MixCheck && song.boxes.back().start == 148 && song.boxes.back().len == 8 && song.bars == 156,
               "mix check: 8 bars past the end of the track (bars 149-156)");
        {
            // the learned outro is made now, in the style the track uses
            const Box& ob = song.boxes[song.boxes.size() - 2];
            const auto ov = generateBox (song, (int) song.boxes.size() - 2);
            CHECK (ob.type == BoxType::Outro && ! ov.empty() && ob.geti ("oStyle") >= 1, "learned outro: made, style %d (%d notes, bars %d-%d)", ob.geti ("oStyle"), (int) ov.size(), ob.start + 1, ob.start + ob.len);
        }
        {
            // round trip: play the learned song's kicks with the built-in sounds, analyse the render, compare beat by beat
            Sounds snd;
            snd.build (44100.0, song.bpm, 4.0);
            const double spb = 60.0 / song.bpm;
            std::vector<float> render ((size_t) (44100.0 * spb * 4.0 * (song.bars - 8)) + 44100, 0.0f);
            for (int i = 0; i < (int) song.boxes.size(); ++i)
            {
                const Box& bx = song.boxes[(size_t) i];
                if (bx.type == BoxType::MixCheck) continue;
                for (auto& n : generateBox (song, i))
                {
                    Role r = Role::Count;
                    if (isDropType (bx.type)) { if (n.lane >= 0 && n.lane < (int) song.dropLanes.size() && isKickRole (song.dropLanes[(size_t) n.lane].role)) r = Role::Kick; if (n.lane == kDropKickThin) r = Role::KickThin; }
                    else { if (n.lane == BK_Kick) r = Role::Kick; if (n.lane == BK_KickThin) r = Role::KickThin; }
                    if (r == Role::Count) continue;
                    auto smp = snd.get (r);
                    const long at = (long) ((bx.start * 4.0 + n.beat) * spb * 44100.0);
                    for (size_t k = 0; k < smp->l.size() && at + (long) k < (long) render.size(); ++k)
                        if (at + (long) k >= 0) render[(size_t) (at + (long) k)] += smp->l[k] * 0.6f * (float) n.vel / 127.0f;
                }
            }
            auto ra = analyseTrack (render, 44100.0, song.bpm);
            int same = 0, total = 0, sameB = 0, totalB = 0;
            for (size_t q = 0; q < ra.beatCodes.size() && q < a.beatCodes.size(); ++q)
            {
                const bool o2 = a.beatCodes[q] == 2, r2 = ra.beatCodes[q] == 2;
                ++total; same += o2 == r2;
                const int bar = (int) q / 4;
                const int bi = song.boxAtBar (bar);
                if (bi >= 0 && isBreak (song.boxes[(size_t) bi].type)) { ++totalB; sameB += o2 == r2; }
            }
            std::printf ("  round trip (kicks): %.1f%% of beats match the track, %.1f%% in the breakdowns\n", 100.0 * same / std::max (1, total), 100.0 * sameB / std::max (1, totalB));
            CHECK (total > 400 && same >= total * 0.95 && sameB >= totalB * 0.93, "round trip: the learned kicks played back match the track's kicks");
        }
        {
            // learned parts (Restricted): no clap, open hat only in the middle drops, screech tension in the small minis,
            // the fake drop at bars 33-38 (drop-out bar 36), no acid
            auto uidOf = [&] (Role r) { for (auto& l : song.dropLanes) if (l.role == r) return l.uid; return -1; };
            const Box& d9 = song.boxes[(size_t) song.boxAtBar (9)];
            const Box& d41 = song.boxes[(size_t) song.boxAtBar (41)];
            CHECK (d9.muted.count (uidOf (Role::Clap)) && d9.muted.count (uidOf (Role::Snare)), "learned: clap and snare muted (no clap on 2 and 4)");
            CHECK (d9.muted.count (uidOf (Role::OpenHat)) && d41.include.count (uidOf (Role::OpenHat)) && d41.laneSets.count (uidOf (Role::OpenHat))
                   && d41.laneSets.at (uidOf (Role::OpenHat)).rate == 2, "learned: open hat out in bars 9-15, IN on every off-beat in 41-47");
            int tens = 0, minis = 0;
            for (auto& bx : song.boxes) if (bx.type == BoxType::SmallMini) { ++minis; tens += bx.include.count (1000 + uidOf (Role::ScreechRiser)) ? 1 : 0; }
            CHECK (tens >= 4, "learned: screech tension in %d of %d small minis", tens, minis);
            const Box& f25 = song.boxes[(size_t) song.boxAtBar (25)];
            CHECK (f25.include.count (1000 + uidOf (Role::ScreechRiser)) && f25.geti ("srAt") - 1 + f25.start + 1 == 33, "learned: the fake drop window starts at bar 33 (srAt %d)", f25.geti ("srAt"));
            std::set<int> srBars;
            const int fi = song.boxAtBar (25);
            int srLane = -1;
            for (size_t li = 0; li < song.dropLanes.size(); ++li) if (song.dropLanes[li].role == Role::ScreechRiser) srLane = kNumBreakLanes + (int) li;
            for (auto& n : generateBox (song, fi)) if (n.lane == srLane) srBars.insert (f25.start + (int) (n.beat / 4.0) + 1);
            CHECK (! srBars.empty() && *srBars.begin() == 33 && *srBars.rbegin() == 38, "learned fake drop: Screech Riser on bars 33-38, like the track");
            bool acid = false;
            for (auto& bx : song.boxes) acid = acid || bx.include.count (uidOf (Role::Acid)) || bx.include.count (1000 + uidOf (Role::Acid));
            CHECK (! acid, "learned: no acid in Restricted");
            const Box& f57 = song.boxes[(size_t) song.boxAtBar (60)];
            CHECK (f57.include.count (1000 + uidOf (Role::ScreechRiser)) && f57.start + f57.geti ("srAt") == 89 && f57.geti ("srKicks") == 1 && f57.geti ("srDrop") == -1,
                   "learned: the second fake drop lines up with your kick returns at bar 89 (srAt bar %d), kicks kept, no drop-out", f57.start + f57.geti ("srAt"));
            CHECK (f25.geti ("srDrop") == 4, "learned: the first fake drop's drop-out is bar 36, where your kicks stop (srDrop %d)", f25.geti ("srDrop"));
        }
        {
            // the mix check writes every enabled drop lane, the kick too, in every bar where its groove plays
            const int mc = (int) song.boxes.size() - 1;
            const auto v = generateBox (song, mc);
            std::set<int> lanes;
            for (auto& n : v) lanes.insert (n.lane);
            int enabled = 0;
            for (auto& l : song.dropLanes) enabled += l.enabled && l.role != Role::VocalChop;   // Vocal Chop is an empty lane for now
            CHECK ((int) lanes.size() == enabled && countLane (v, 0) == 16, "mix check plays all %d lanes (%zu), Kick Primary in bars 1-2 and 7-8 (%d)", enabled, lanes.size(), countLane (v, 0));
            // the kicks take turns, 2 bars each, never two on the same bar
            int laneOf[4] = { -1, -1, -1, -1 };
            for (size_t i = 0; i < song.dropLanes.size(); ++i)
            {
                const Role r = song.dropLanes[i].role;
                if (r == Role::Kick) laneOf[0] = (int) i;
                if (r == Role::KickSecondary) laneOf[1] = (int) i;
                if (r == Role::KickThird) laneOf[2] = (int) i;
                if (r == Role::KickRolling) laneOf[3] = (int) i;
            }
            bool clash = false;
            for (int bar = 0; bar < 8; ++bar)
            {
                int on = 0;
                for (int k = 0; k < 3; ++k)
                {
                    bool any = false;
                    for (auto& n : v) any = any || (n.lane == laneOf[k] && (int) (n.beat / 4.0) == bar);
                    on += any;
                }
                clash = clash || on != 1;
            }
            CHECK (laneOf[1] == 1 && laneOf[2] == 2 && laneOf[3] == 3, "kick lanes sit together at the top (%d %d %d)", laneOf[1], laneOf[2], laneOf[3]);
            CHECK (! clash && countLane (v, laneOf[1]) == 8 && countLane (v, laneOf[2]) == 8 && countLane (v, laneOf[3]) == 2 * 4 * 3,
                   "mix check: the kicks take turns 2 bars each (%d %d %d)", countLane (v, laneOf[1]), countLane (v, laneOf[2]), countLane (v, laneOf[3]));
        }
        if (argc > 3)
        {
            WavData c8, c40;
            readWav (argv[2], c8);
            readWav (argv[3], c40);
            auto s8 = learnShape (c8.mono, c8.sr, 0.0, "8"), s40 = learnShape (c40.mono, c40.sr, 0.0, "40");
            CHECK (s8.bars.size() == 8 && s40.bars.size() == 40, "shape lengths %zu %zu", s8.bars.size(), s40.bars.size());
            CHECK (s40.bars.substr (8, 7).find ('K') != std::string::npos && s40.bars.substr (24, 6) == "RRRRRR" && s40.bars[31] == 's' && s40.bars.substr (38) == "PP",
                   "40-bar shape: %s", s40.bars.c_str());
            std::printf ("  shape 40: %s\n", s40.bars.c_str());
            // using the shape on a 32-bar full breakdown
            Song sc;
            sc.mode = Mode::Scratch;
            applyTemplate (sc, "Hard techno track");
            sc.shapes.push_back (s40);
            int fi = -1;
            for (size_t i = 0; i < sc.boxes.size(); ++i) if (sc.boxes[i].type == BoxType::Full) fi = (int) i;
            sc.boxes[(size_t) fi].set ("mode", 3);
            const std::string lay = fullLayout (sc, fi);
            CHECK (fullMode (sc, fi) == "shape" && lay.size() == 32 && lay.find ('R') != std::string::npos && lay.substr (30) == "PP", "shape stretched to 32 bars: %s", lay.c_str());
            std::printf ("  shape on 32 bars: %s\n", lay.c_str());
        }
    }

    // ================================================================ editing
    std::printf ("Editing\n");
    {
        Song s;
        s.mode = Mode::Scratch;
        applyTemplate (s, "Hard techno track");
        CHECK (s.bars == 16 + 15 + 1 + 16 + 4 + 16 + 32 + 15 + 1 + 16 + 16 + 8, "template length %d (with the 8-bar mix check)", s.bars);
        CHECK (s.boxes.back().type == BoxType::MixCheck, "templates end with a mix check");
        const int n0 = (int) s.boxes.size();
        const int ai = addBox (s, BoxType::Mini, 3);
        CHECK ((int) s.boxes.size() == n0 + 1 && s.boxes[(size_t) ai].type == BoxType::SmallMini && s.boxes.back().type == BoxType::MixCheck, "a 3-bar Mini becomes a Small Mini, added before the mix check");
        resizeBox (s, ai, 0, s.boxes[(size_t) ai].start + 10);
        CHECK (s.boxes[(size_t) ai].type == BoxType::Filler && s.boxes[(size_t) ai].len == 10, "stretching to 10 bars makes it a Filler");
        resizeBox (s, ai, 0, s.boxes[(size_t) ai].start + 20);
        CHECK (s.boxes[(size_t) ai].type == BoxType::Full, "and to 20 bars a Full");
        setType (s, ai, BoxType::Mini);
        resizeBox (s, ai, 0, s.boxes[(size_t) ai].start + 24);
        CHECK (s.boxes[(size_t) ai].type == BoxType::Mini && s.boxes[(size_t) ai].pinned, "a type picked by hand stays");
        const int before = s.bars;
        moveBox (s, (int) s.boxes.size() - 1, 0);
        CHECK (s.boxes.back().type == BoxType::MixCheck, "the mix check can't be moved from the end");
        moveBox (s, ai, 0);
        CHECK (s.boxes[0].type == BoxType::Mini && s.boxes[0].start == 0 && s.boxes[1].start == 24 && s.bars == before, "reorder keeps boxes back to back");
        duplicateBox (s, 1);
        CHECK (s.boxes[2].type == s.boxes[1].type && s.boxes[2].start == s.boxes[1].end(), "duplicate");
        removeBox (s, 2);
        CHECK (s.bars == before, "remove");
        // learned song: fixed length, shrink leaves a gap, grow eats the neighbour, merge, split
        Song l;
        l.mode = Mode::File;
        l.bars = 48;
        for (auto p : std::vector<std::pair<BoxType, int>> { { BoxType::Drop, 16 }, { BoxType::SmallMini, 1 }, { BoxType::Drop, 15 }, { BoxType::Full, 16 } })
        {
            Box b; b.uid = l.nextUid++; b.type = p.first; b.len = p.second; initSeed (b, (uint32_t) b.uid); l.boxes.push_back (b);
        }
        normalise (l);
        resizeBox (l, 0, 0, 8);
        CHECK (l.boxes.size() == 5 && l.boxes[1].type == BoxType::Empty && l.boxes[1].len == 8 && l.bars == 48, "shrink 16 -> 8 leaves an 8-bar gap");
        CHECK (fillEmpty (l, 1, BoxType::Drop) && l.boxes[1].type == BoxType::Drop && l.boxes[1].len == 8, "add a new box in the gap");
        resizeBox (l, 2, l.boxes[2].start, l.boxes[2].end() + 3);
        CHECK (l.boxes[2].len == 4 && l.boxes[3].len == 12 && l.bars == 48, "growing takes bars from the neighbour (%d %d)", l.boxes[2].len, l.boxes[3].len);
        CHECK (l.boxes[2].type == BoxType::Mini, "the small mini grew into a Mini");
        const int last = (int) l.boxes.size() - 1;
        CHECK (splitBox (l, last, l.boxes[(size_t) last].start + 8) && l.boxes.back().len == 8, "split");
        CHECK (mergeWithNext (l, last) && l.boxes.back().len == 16 && l.boxes.back().type == BoxType::Full, "merge");
        CHECK (mergeWithNext (l, (int) l.boxes.size() - 2) && l.boxes.back().type == BoxType::Full && l.boxes.back().len == 28, "merging a drop into a breakdown makes it part of the breakdown");
        int total = 0;
        for (auto& b : l.boxes) total += b.len;
        CHECK (total == 48, "learned song length stays fixed");
    }

    // ================================================================ generators: every type, many settings and seeds
    std::printf ("Generators\n");
    {
        Song s;
        s.mode = Mode::Scratch;
        applyTemplate (s, "Hard techno track");
        int bad = 0, gapBad = 0, empty = 0, total = 0;
        for (size_t i = 0; i < s.boxes.size(); ++i)
        {
            Box& b = s.boxes[i];
            for (int seed = 0; seed < 12; ++seed)
            {
                for (auto& p : paramsFor (b.type))
                {
                    if (p.type != ParamType::Choice || p.choices.empty()) continue;
                    const double old = b.get (p.key);
                    for (int c = 0; c < (int) p.choices.size(); ++c)
                    {
                        b.set (p.key, c);
                        auto v = generateBox (s, (int) i);
                        ++total;
                        if (v.empty() && b.type != BoxType::Outro) ++empty;
                        const double T = b.len * 4.0;
                        for (auto& n : v)
                        {
                            const bool crashDrop = isBreak (b.type) && n.lane == BK_Crash && std::abs (n.beat - T) < 1e-6;
                            if (n.beat < -1e-6 || (n.beat >= T && ! crashDrop) || n.vel < 1 || n.vel > 127 || n.note < 0 || n.note > 127 || ! std::isfinite (n.beat)) ++bad;
                        }
                        if (isBreak (b.type))
                        {
                            static const double g[5] = { 0, 0.25, 0.5, 1.0, 2.0 };
                            const double gap = std::max (g[std::clamp (b.geti ("gap"), 0, 4)], b.get ("pause") >= 20 ? 0.5 : 0.0);
                            for (auto& n : v)
                                if (n.beat >= T - gap + 0.02 && n.beat < T - 1e-6 && n.lane != BK_Riser && n.lane != BK_Down) ++gapBad;
                        }
                    }
                    b.set (p.key, old);
                }
                diceNew (b);
            }
        }
        CHECK (bad == 0, "%d notes outside their box or out of range", bad);
        CHECK (gapBad == 0, "%d notes inside the space before the drop", gapBad);
        CHECK (empty == 0, "%d settings combinations gave no notes", empty);
        std::printf ("  %d box/setting/seed combinations checked\n", total);

        // the Extreme ladder: more fake-drop bars and silence as it goes up
        int fi = -1;
        for (size_t i = 0; i < s.boxes.size(); ++i) if (s.boxes[i].type == BoxType::Full) fi = (int) i;
        Box& f = s.boxes[(size_t) fi];
        double prevKick = -1;
        for (int ex : { 0, 25, 50, 75, 100 })
        {
            f.set ("extreme", ex);
            double avg = 0, sil = 0;
            for (int d = 0; d < 20; ++d)
            {
                diceNew (f);
                const std::string lay = fullLayout (s, fi);
                for (char c : lay) { avg += (c == 'K' || c == 'k' || c == 'b'); sil += c == 's'; }
            }
            avg /= 20; sil /= 20;
            std::printf ("  extreme %3d: %.1f kick bars, %.1f silent bars on average\n", ex, avg, sil);
            CHECK (avg >= prevKick, "kick bars rise with Extreme (%.1f after %.1f)", avg, prevKick);
            if (ex == 0) CHECK (avg == 0 && sil == 0, "Extreme 0 is a simple breakdown");
            if (ex == 100) CHECK (avg >= 8 && sil >= 1, "Extreme 100 has fake drops and silent bars");
            prevKick = avg;
        }
        // dice: different patterns, back and forward return the same ones
        f.set ("extreme", 100);
        const auto a = generateBox (s, fi);
        diceNew (f);
        const auto bnotes = generateBox (s, fi);
        CHECK (a.size() != bnotes.size() || ! std::equal (a.begin(), a.end(), bnotes.begin(), [] (const Note& x, const Note& y) { return x.beat == y.beat && x.lane == y.lane; }), "dice changes the pattern");
        CHECK (diceBack (f), "back");
        const auto c = generateBox (s, fi);
        CHECK (c.size() == a.size() && std::equal (a.begin(), a.end(), c.begin(), [] (const Note& x, const Note& y) { return x.beat == y.beat && x.lane == y.lane && x.vel == y.vel; }), "back returns the earlier pattern exactly");
        CHECK (diceForward (f) && generateBox (s, fi).size() == bnotes.size(), "forward again");
        // lock keeps a lane while dice changes the rest
        lockLane (s, fi, BK_Snare);
        const int snareBefore = countLane (generateBox (s, fi), BK_Snare);
        for (int d = 0; d < 5; ++d) diceNew (f);
        CHECK (countLane (generateBox (s, fi), BK_Snare) == snareBefore && isLaneLocked (s, fi, BK_Snare), "locked lane survives the dice");
        unlockLane (s, fi, BK_Snare);
        setLaneMuted (s, fi, BK_Kick, true);
        CHECK (countLane (generateBox (s, fi), BK_Kick) == 0, "muted lane is empty");
        setLaneMuted (s, fi, BK_Kick, false);
        // reverse crash ends where the drop (gap) starts
        {
            GenOptions opt; opt.revCrashBeats = 6.0;
            for (auto& n : generateBox (s, fi, opt))
                if (n.lane == BK_RevCrash) CHECK (std::abs (n.beat + n.len - (f.len * 4.0 - 0.25)) < 1e-6, "reverse crash ends on the gap (%.3f)", n.beat + n.len);
        }
        // drops: layers build up, energy builds to the main drop, lanes and mutes
        const int main = s.boxAtBar (mainDropStart (s));
        int firstDrop = -1;
        for (size_t i = 0; i < s.boxes.size(); ++i) if (s.boxes[i].type == BoxType::Drop) { firstDrop = (int) i; break; }
        CHECK (boxEnergy (s, firstDrop) < boxEnergy (s, main) && boxEnergy (s, main) == 1.0, "first drop lighter than the main drop");
        int outro = (int) s.boxes.size() - 2;
        CHECK (s.boxes[(size_t) outro].type == BoxType::Outro && boxEnergy (s, outro) < boxEnergy (s, firstDrop), "outro lightest");
        auto lanesAt = [&] (int idx, int bar)
        {
            std::set<int> l;
            for (auto& n : generateBox (s, idx)) if ((int) (n.beat / 4.0) == bar) l.insert (n.lane);
            return (int) l.size();
        };
        CHECK (lanesAt (main, 13) > lanesAt (main, 1), "layers come in during the main drop (%d -> %d)", lanesAt (main, 1), lanesAt (main, 13));
        CHECK (lanesAt (main, 13) > lanesAt (firstDrop, 13), "the main drop is busier than the first drop");
        int kickLane = 0;
        CHECK (countLane (generateBox (s, main), kickLane) == s.boxes[(size_t) main].len * 4, "scratch drops have a four-on-the-floor kick");
        setLaneMuted (s, main, 1, true);
        CHECK (countLane (generateBox (s, main), 1) == 0, "per-section mute");
        setLaneMuted (s, main, 1, false);
        s.dropLanes[2].enabled = false;
        CHECK (countLane (wholeSongDrops (s), 2) == 0, "disabled lane leaves the whole-song MIDI");
        s.dropLanes[2].enabled = true;
        // whole song: drops only vs breakdowns only
        const auto wd = wholeSongDrops (s), wb = wholeSongBreaks (s);
        bool dropsOnly = true, breaksOnly = true;
        for (auto& n : wd) { const int bi = s.boxAtBar ((int) (n.beat / 4.0)); if (bi >= 0 && isBreak (s.boxes[(size_t) bi].type)) dropsOnly = false; }
        for (auto& n : wb) { const int bi = s.boxAtBar ((int) std::min (n.beat / 4.0, s.bars - 1.0)); if (bi >= 0 && isDropType (s.boxes[(size_t) bi].type) && std::fmod (n.beat, 4.0) > 0.01) breaksOnly = false; }
        CHECK (dropsOnly && ! wd.empty(), "whole-song clips contain only drops");
        CHECK (breaksOnly && ! wb.empty(), "breakdown MIDI stays inside the breakdowns");
        // ---- standard grooves and the STD switch
        {
            int clapLane = -1, hatLane = -1, rideLane = -1;
            for (int i = 0; i < (int) s.dropLanes.size(); ++i)
            {
                if (s.dropLanes[(size_t) i].role == Role::Clap) clapLane = i;
                if (s.dropLanes[(size_t) i].role == Role::ClosedHat) hatLane = i;
                if (s.dropLanes[(size_t) i].role == Role::Ride) rideLane = i;
            }
            auto onlyLane = [&] (int idx, int lane) { std::vector<Note> r; for (auto& n : generateBox (s, idx)) if (n.lane == lane) r.push_back (n); return r; };
            Box& md = s.boxes[(size_t) main];
            md.set ("humanize", 20);
            setLaneStandard (s, main, clapLane, true);
            const auto c1 = onlyLane (main, clapLane);
            bool std24 = ! c1.empty();
            for (auto& n : c1) std24 = std24 && (std::abs (std::fmod (n.beat, 4.0) - 1.0) < 0.02 || std::abs (std::fmod (n.beat, 4.0) - 3.0) < 0.02);
            CHECK (std24 && (int) c1.size() == md.len * 2, "STD clap: beats 2 and 4 in every bar (%zu notes)", c1.size());
            for (int d = 0; d < 6; ++d) diceNew (md);
            const auto c2 = onlyLane (main, clapLane);
            bool same = c1.size() == c2.size();
            for (size_t k = 0; same && k < c1.size(); ++k) same = c1[k].beat == c2[k].beat && c1[k].vel == c2[k].vel;
            CHECK (same, "the dice leaves a STD lane alone");
            setLaneStandard (s, main, rideLane, true);
            const auto rd = onlyLane (main, rideLane);
            bool late = ! rd.empty();
            for (auto& n : rd) late = late && n.beat >= 8 * 4.0 - 1e-6;   // the ride comes in at bar 9 of the drop (tier 2, every 4 bars)
            CHECK (late, "a STD lane still comes in at its point in the build-up");
            setLaneStandard (s, main, hatLane, true);
            int ohLane = -1;
            for (size_t i = 0; i < s.dropLanes.size(); ++i) if (s.dropLanes[i].role == Role::OpenHat) ohLane = (int) i;
            setLaneMuted (s, main, ohLane, true);   // the switch on its own first, without the open hat
            const int h16 = (int) onlyLane (main, hatLane).size();
            md.set ("hatStd", 1);
            const int h8 = (int) onlyLane (main, hatLane).size();
            CHECK (h16 == md.len * 16 && h8 == md.len * 4, "closed hat standard switch: 16ths %d, off-beat 8ths %d", h16, h8);
            {
                // with the open hat on every off-beat: the closed hat never lands on the "&" where the open hat plays
                setLaneMuted (s, main, ohLane, false);
                setLaneStandard (s, main, ohLane, true);
                const auto oh = onlyLane (main, ohLane);
                bool ohStd = ! oh.empty();
                for (auto& n : oh) ohStd = ohStd && std::abs (std::fmod (n.beat, 1.0) - 0.5) < 1e-6 && std::abs (n.len - 0.5) < 0.01 && std::abs (n.vel - 100) <= 4;
                {
                    const int hum = md.geti ("humanize");
                    md.set ("humanize", 0);
                    for (auto& n : onlyLane (main, ohLane)) ohStd = ohStd && n.vel == 100;
                    md.set ("humanize", hum);
                }
                CHECK (ohStd && (int) oh.size() % 4 == 0, "Open Hat standard: every off-beat, an 8th long, velocity 100 (%zu)", oh.size());
                std::set<long> ohSteps;
                for (auto& n : oh) ohSteps.insert (std::lround (n.beat * 4.0));
                auto clash = [&] { int c = 0; for (auto& n : onlyLane (main, hatLane)) c += ohSteps.count (std::lround (n.beat * 4.0)) ? 1 : 0; return c; };
                const int ohBars = (int) oh.size() / 4;
                const int moved8 = (int) onlyLane (main, hatLane).size();
                CHECK (clash() == 0 && moved8 == (md.len - ohBars) * 4 + ohBars * 8, "off-beat 8ths: the closed hat moves to the e and the a where the open hat plays (%d)", moved8);
                md.set ("hatStd", 0);
                const int skip16 = (int) onlyLane (main, hatLane).size();
                CHECK (clash() == 0 && skip16 == md.len * 16 - ohBars * 4, "16ths: the closed hat leaves out the & where the open hat plays (%d)", skip16);
                setLaneStandard (s, main, ohLane, false);
            }
            setLaneStandardEverywhere (s, clapLane, true);
            int stdBoxes = 0, dropBoxes = 0;
            for (int i = 0; i < (int) s.boxes.size(); ++i) if (isDropType (s.boxes[(size_t) i].type)) { ++dropBoxes; stdBoxes += isLaneStandard (s, i, clapLane); }
            CHECK (stdBoxes == dropBoxes, "standard in every drop (%d of %d)", stdBoxes, dropBoxes);
            setLaneStandardEverywhere (s, clapLane, false);
            setLaneStandard (s, main, hatLane, false);
            setLaneStandard (s, main, rideLane, false);
            md.set ("hatStd", 0);
            // mix check at variation 0: every lane on its standard groove; turning it up changes things
            const int mc = mixCheckIndex (s);
            CHECK (mc == (int) s.boxes.size() - 1, "mix check is the last box");
            const auto m0 = generateBox (s, mc);
            int claps = 0;
            for (auto& n : m0) if (n.lane == clapLane) claps += (std::abs (std::fmod (n.beat, 4.0) - 1.0) < 1e-6 || std::abs (std::fmod (n.beat, 4.0) - 3.0) < 1e-6);
            CHECK (claps == 16 && countLane (m0, clapLane) == 16, "mix check clap on 2 and 4 (%d)", claps);
            diceNew (s.boxes[(size_t) mc]);
            CHECK (generateBox (s, mc).size() == m0.size(), "variation 0 ignores the dice");
            s.boxes[(size_t) mc].set ("variation", 80);
            CHECK (generateBox (s, mc).size() != m0.size(), "variation up: the real drop patterns");
            s.boxes[(size_t) mc].set ("variation", 0);
            bool inSong = false;
            for (auto& n : wholeSongDrops (s)) inSong = inSong || n.beat >= s.boxes[(size_t) mc].start * 4.0;
            CHECK (inSong, "the mix check is part of the whole-song clips");
            Song del = s;
            const int b0 = del.bars;
            removeBox (del, mixCheckIndex (del));
            CHECK (mixCheckIndex (del) < 0 && del.bars == b0 - 8, "the mix check can be deleted");
            addMixCheck (del);
            CHECK (mixCheckIndex (del) == (int) del.boxes.size() - 1 && del.bars == b0, "and added back at the end");
            {
                // IN in the outro: the ticked lane stays to the last bar while the others strip out
                Song so = s;
                int oi = -1, ride = -1, hat = -1;
                for (int i = 0; i < (int) so.boxes.size(); ++i) if (so.boxes[(size_t) i].type == BoxType::Outro) oi = i;
                for (size_t i = 0; i < so.dropLanes.size(); ++i) { if (so.dropLanes[i].role == Role::Ride) ride = (int) i; if (so.dropLanes[i].role == Role::ClosedHat) hat = (int) i; }
                so.boxes[(size_t) oi].set ("outroStyle", 2);   // Strip-down
                setLaneIncluded (so, oi, ride, true);
                const auto v = generateBox (so, oi);
                const double lastBar = (so.boxes[(size_t) oi].len - 1) * 4.0;
                bool rideLast = false, hatLast = false;
                for (auto& n : v) { if (n.lane == ride && n.beat >= lastBar) rideLast = true; if (n.lane == hat && n.beat >= lastBar) hatLast = true; }
                CHECK (oi >= 0 && rideLast && ! hatLast, "outro: IN Ride plays in the last bar, unticked Closed Hat has stripped out");
            }
        }
        // learned mode: no kick lane in drops
        Song ls = s;
        ls.mode = Mode::File;
        {
            // kick selector per section, learned tracks too
            Box& mb = ls.boxes[(size_t) main];
            const int len = mb.len;
            auto cnt = [&] (Role r) { int li = -1; for (size_t i = 0; i < ls.dropLanes.size(); ++i) if (ls.dropLanes[i].role == r) li = (int) i; return countLane (generateBox (ls, main), li); };
            mb.set ("kick", 0);
            CHECK (cnt (Role::Kick) == len * 4 && cnt (Role::KickSecondary) == 0 && cnt (Role::KickThird) == 0 && cnt (Role::KickRolling) == 0,
                   "learned track, Kick = Primary: 4/4 on Kick Primary only (%d)", cnt (Role::Kick));
            mb.set ("kick", 1);
            CHECK (cnt (Role::Kick) == 0 && cnt (Role::KickSecondary) == len * 4 && cnt (Role::KickThird) == 0 && cnt (Role::KickRolling) == 0,
                   "Kick = Secondary: Kick Secondary 4/4, Primary silent");
            mb.set ("kick", 2);
            CHECK (cnt (Role::Kick) == 0 && cnt (Role::KickSecondary) == 0 && cnt (Role::KickThird) == len * 4 && cnt (Role::KickRolling) == len * 12,
                   "Kick = Rolling: Kick Third 4/4 + 16th rolling hits, Primary and Secondary silent (%d)", cnt (Role::KickRolling));
            mb.set ("rollPattern", 1);
            CHECK (cnt (Role::KickRolling) == len * 4, "Rolling Pattern Classic: one hit before each beat");
            mb.set ("rollPattern", 0);
            // a breakdown's kicks follow the next drop's kick
            int brk = -1;
            for (int i = main - 1; i >= 0; --i) if (! isDropType (ls.boxes[(size_t) i].type)) { brk = i; break; }
            CHECK (brk >= 0 && breakKickRole (ls, brk) == Role::KickThird, "breakdown kicks go on the next drop's kick (Third)");
            mb.set ("kick", 0);
            CHECK (breakKickRole (ls, brk) == Role::Kick, "and back on Kick Primary");
            // bass and mid bass: off-beats under the kick in every bar, whatever kick is chosen
            auto laneIdx = [&] (Role r) { for (size_t i = 0; i < ls.dropLanes.size(); ++i) if (ls.dropLanes[i].role == r) return (int) i; return -1; };
            for (int k = 0; k < 3; ++k)
            {
                mb.set ("kick", k);
                const auto v = generateBox (ls, main);
                bool offbeat = true;
                for (auto& n : v) if (n.lane == laneIdx (Role::Bass) || n.lane == laneIdx (Role::MidBass)) offbeat = offbeat && std::abs (std::fmod (n.beat, 1.0) - 0.5) < 1e-6;
                CHECK (countLane (v, laneIdx (Role::Bass)) == len * 4 && countLane (v, laneIdx (Role::MidBass)) == len * 4 && offbeat,
                       "kick choice %d: Bass and Mid Bass on every off-beat", k);
            }
            mb.set ("kick", 0);
            // IN: a lane the energy keeps out plays from bar 1
            const int cow = laneIdx (Role::Cowbell);
            mb.set ("energyAuto", 1);
            mb.set ("energy", 40);
            const int before = countLane (generateBox (ls, main), cow);
            setLaneIncluded (ls, main, cow, true);
            const auto vin = generateBox (ls, main);
            double firstCow = 1e9;
            for (auto& n : vin) if (n.lane == cow) firstCow = std::min (firstCow, n.beat);
            CHECK (before == 0 && countLane (vin, cow) > 0 && firstCow < 4.0, "IN: Cowbell at 40%% energy plays from bar 1 (%d notes, was %d)", countLane (vin, cow), before);
            setLaneMuted (ls, main, cow, true);
            CHECK (countLane (generateBox (ls, main), cow) == 0, "M overrides IN");
            setLaneMuted (ls, main, cow, false);
            setLaneIncluded (ls, main, cow, false);
            setLaneIncludedEverywhere (ls, cow, true);
            int boxesIn = 0, drops = 0;
            for (int i = 0; i < (int) ls.boxes.size(); ++i) if (ls.boxes[(size_t) i].type == BoxType::Drop) { ++drops; boxesIn += isLaneIncluded (ls, i, cow); }
            CHECK (boxesIn == drops && drops > 0, "Include in every drop");
            setLaneIncludedEverywhere (ls, cow, false);
            mb.set ("energyAuto", 0);
            // dice lanes: the line-up changes between rolls, the backbone stays
            mb.set ("diceLanes", 1);
            std::set<std::set<int>> lineups;
            bool backbone = true;
            for (int roll = 0; roll < 6; ++roll)
            {
                diceNew (mb);
                const auto v = generateBox (ls, main);
                std::set<int> lu;
                for (auto& n : v) if (isDiceOptional (ls.dropLanes[(size_t) n.lane].role)) lu.insert (n.lane);
                lineups.insert (lu);
                backbone = backbone && countLane (v, laneIdx (Role::ClosedHat)) > 0 && countLane (v, laneIdx (Role::Kick)) > 0 && countLane (v, laneIdx (Role::Bass)) > 0;
            }
            CHECK (lineups.size() >= 4 && backbone, "Dice lanes: %zu different line-ups in 6 rolls, kick/bass/closed hat always there", lineups.size());
            setLaneIncluded (ls, main, cow, true);
            bool cowAlways = true;
            for (int roll = 0; roll < 6; ++roll) { diceNew (mb); cowAlways = cowAlways && countLane (generateBox (ls, main), cow) > 0; }
            CHECK (cowAlways, "Dice lanes never drops an IN lane");
            setLaneIncluded (ls, main, cow, false);
            mb.set ("diceLanes", 0);
            {
                // the lane panel
                const int stab = laneIdx (Role::Stab), hat = laneIdx (Role::ClosedHat), clap = laneIdx (Role::Clap);
                auto laneNotes = [&] (int lane) { std::vector<Note> r; for (auto& n : generateBox (ls, main)) if (n.lane == lane) r.push_back (n); return r; };
                auto same = [] (const std::vector<Note>& a, const std::vector<Note>& b2)
                {
                    if (a.size() != b2.size()) return false;
                    for (size_t i = 0; i < a.size(); ++i) if (std::abs (a[i].beat - b2[i].beat) > 1e-9 || a[i].vel != b2[i].vel || a[i].note != b2[i].note) return false;
                    return true;
                };
                const auto hat0 = laneNotes (hat), clap0 = laneNotes (clap);
                // lane dice: the hat changes, the clap stays exactly
                auto& lh = editLaneSet (ls, main, hat);
                bool changedOnce = false;
                for (int k = 0; k < 4 && ! changedOnce; ++k) { laneDiceNew (lh, 3); changedOnce = ! same (laneNotes (hat), hat0); }
                CHECK (changedOnce && same (laneNotes (clap), clap0), "lane dice changes only that lane");
                const auto hatDiced = laneNotes (hat);
                while (laneDiceBack (lh)) {}
                CHECK (same (laneNotes (hat), hat0), "lane dice back to the box's own pattern");
                laneDiceForward (lh);
                CHECK (! lh.hist.empty() && lh.histPos == 1, "lane dice forward");
                resetLaneSet (ls, main, hat);
                // level and pitch
                auto& lc = editLaneSet (ls, main, clap);
                lc.level = 50; lc.pitch = -3;
                const auto clapLP = laneNotes (clap);
                bool lpOk = clapLP.size() == clap0.size();
                for (size_t i = 0; lpOk && i < clapLP.size(); ++i) lpOk = clapLP[i].note == clap0[i].note - 3 && std::abs (clapLP[i].vel - (int) std::lround (clap0[i].vel * 0.5)) <= 1;
                CHECK (lpOk, "Level 50%% and Pitch -3 on the clap");
                lockLane (ls, main, clap);
                lc.level = 100; lc.pitch = 0;
                CHECK (same (laneNotes (clap), clap0), "a locked lane still follows level and pitch (stored before them)");
                unlockLane (ls, main, clap);
                // density
                lc.density = 50;
                const int thin = (int) laneNotes (clap).size();
                lc.density = 150;
                const auto dense = laneNotes (clap);
                bool onGrid = true;
                for (auto& n : dense)
                {
                    bool orig = false;
                    for (auto& o0 : clap0) orig = orig || (std::abs (o0.beat - n.beat) < 1e-9 && o0.vel == n.vel);
                    if (! orig) onGrid = onGrid && std::abs (n.beat * 4.0 - std::round (n.beat * 4.0)) < 1e-6 && n.vel <= 58;
                }
                CHECK (thin == (int) clap0.size() - (int) std::lround (clap0.size() * 0.5) && (int) dense.size() > (int) clap0.size() && onGrid,
                       "Density 50%%: %d of %zu hits, 150%%: %zu on the 16ths", thin, clap0.size(), dense.size());
                resetLaneSet (ls, main, clap);
                // energy and comes in at
                mb.set ("energyAuto", 1); mb.set ("energy", 30);
                const int stabLow = (int) laneNotes (stab).size();
                auto& lst = editLaneSet (ls, main, stab);
                lst.energy = 100;
                const int stabOwn = (int) laneNotes (stab).size();
                CHECK (stabLow == 0 && stabOwn > 0 && same (laneNotes (clap), [&] { std::vector<Note> r; Song t = ls; resetLaneSet (t, main, stab); for (auto& n : generateBox (t, main)) if (n.lane == clap) r.push_back (n); return r; }()),
                       "lane Energy 100%% brings the stab in at box energy 30%% (%d notes), the others stay", stabOwn);
                lst.energy = -1;
                lst.entry = 3;
                const int cow = laneIdx (Role::Cowbell);
                auto& lcw = editLaneSet (ls, main, cow);
                lcw.entry = 3;
                double firstCow = 1e9;
                for (auto& n : laneNotes (cow)) firstCow = std::min (firstCow, n.beat);
                CHECK (firstCow >= 8.0 - 1e-6 && firstCow < 12.0, "Comes In At bar 3 (first hit at beat %.2f)", firstCow);
                // apply to every drop: settings copied, dice not
                lcw.level = 70;
                laneDiceNew (lcw, 9);
                const int n = applyLaneSetEverywhere (ls, main, cow);
                int copied = 0, diceCopied = 0;
                for (int i = 0; i < (int) ls.boxes.size(); ++i)
                    if (i != main && isDropType (ls.boxes[(size_t) i].type))
                        if (auto* x = laneSetFor (ls, i, cow)) { copied += x->level == 70 && x->entry == std::min (3, ls.boxes[(size_t) i].len); diceCopied += x->seed != 0; }
                CHECK (n > 5 && copied == n && diceCopied == 0, "ALL DROPS copies the settings to %d boxes, not the dice", n);
                for (int i = 0; i < (int) ls.boxes.size(); ++i) resetLaneSet (ls, i, cow);
                resetLaneSet (ls, main, stab);
                tidyLaneSets (mb);
                CHECK (mb.laneSets.empty(), "reset lanes leaves nothing behind");
                mb.set ("energyAuto", 0);
                // breakdown lanes: density, level, dice
                int brk2 = -1;
                for (int i = 0; i < (int) ls.boxes.size(); ++i) if (ls.boxes[(size_t) i].type == BoxType::Full) brk2 = i;
                auto bn = [&] (int lane) { std::vector<Note> r; for (auto& x : generateBox (ls, brk2)) if (x.lane == lane) r.push_back (x); return r; };
                const auto sn0 = bn (BK_Snare), cr0 = bn (BK_Crash);
                auto& lsn = editLaneSet (ls, brk2, BK_Snare);
                lsn.level = 60;
                bool lvOk = bn (BK_Snare).size() == sn0.size() && ! sn0.empty();
                CHECK (lvOk && bn (BK_Snare)[0].vel < sn0[0].vel && same (bn (BK_Crash), cr0), "breakdown lane: Level on the snare only");
                lsn.density = 60;
                CHECK ((int) bn (BK_Snare).size() < (int) sn0.size(), "breakdown lane: Density thins the snare roll");
                const int bApplied = applyLaneSetEverywhere (ls, brk2, BK_Snare);
                int breaks = 0;
                for (auto& bx : ls.boxes) breaks += isBreak (bx.type);
                CHECK (bApplied == breaks - 1, "ALL BREAKS reaches every other breakdown (%d)", bApplied);
                for (int i = 0; i < (int) ls.boxes.size(); ++i) resetLaneSet (ls, i, BK_Snare);
            }
            {
                // Hardcore Stabs in drops: sparse at low energy, more at high energy
                const int hc = laneIdx (Role::HardcoreStab);
                mb.set ("energyAuto", 1);
                setLaneIncluded (ls, main, hc, true);
                mb.set ("energy", 40);
                int low = 0, high = 0;
                for (int roll = 0; roll < 8; ++roll) { diceNew (mb); low += countLane (generateBox (ls, main), hc); }
                mb.set ("energy", 100);
                for (int roll = 0; roll < 8; ++roll) { diceNew (mb); high += countLane (generateBox (ls, main), hc); }
                CHECK (low > 0 && high > low, "Hardcore Stabs: sparse at 40%% energy (%d), busier at 100%% (%d)", low, high);
                setLaneIncluded (ls, main, hc, false);
                mb.set ("energyAuto", 0);
                // breakdowns list every lane; Hardcore Stabs are IN by default in minis
                const auto order = breakRowOrder (ls);
                int hcRow = -1, extras = 0;
                for (size_t i = 0; i < order.size(); ++i) { if (order[i] == kNumBreakLanes + hc) hcRow = (int) i; extras += order[i] >= kNumBreakLanes; }
                CHECK (order[0] == BK_Kick && order[1] == BK_KickThin && order[2] == BK_KickTop && hcRow == 3 && extras > 8, "breakdown rows: kick, kick thin, kick top, Hardcore Stabs, ... (%zu rows, %d extra)", order.size(), extras);
                int mini = -1, fullB = -1;
                for (int i = 0; i < (int) ls.boxes.size(); ++i)
                {
                    if (ls.boxes[(size_t) i].type == BoxType::SmallMini && mini < 0) mini = i;
                    if (ls.boxes[(size_t) i].type == BoxType::Full) fullB = i;
                }
                const int hcLane = kNumBreakLanes + hc;
                CHECK (isLaneIncluded (ls, mini, hcLane) && ! isLaneIncluded (ls, fullB, hcLane), "Hardcore Stabs IN by default in a small mini, not in a full breakdown");
                const auto mv = generateBox (ls, mini);
                CHECK (countLane (mv, hcLane) > 0, "small mini: Hardcore Stabs play (%d hits)", countLane (mv, hcLane));
                // stabs land where the breakdown hits
                std::set<long> engine;
                for (auto& n : mv) if (n.lane < kNumBreakLanes) engine.insert (std::lround (n.beat * 4.0));
                bool onAccent = true;
                for (auto& n : mv) if (n.lane == hcLane) onAccent = onAccent && (engine.count (std::lround (n.beat * 4.0)) || n.beat < 0.01);
                CHECK (onAccent, "small mini: the stabs land on the breakdown's hits");
                setLaneIncluded (ls, mini, hcLane, false);
                CHECK (countLane (generateBox (ls, mini), hcLane) == 0 && ! isLaneIncluded (ls, mini, hcLane), "unticking IN takes them out");
                setLaneIncluded (ls, mini, hcLane, true);
                // a full breakdown with Screech Stab and Ride ticked: they follow the shape, quiet in the gaps
                const int sc = kNumBreakLanes + laneIdx (Role::Stab), rd = kNumBreakLanes + laneIdx (Role::Ride), bs = kNumBreakLanes + laneIdx (Role::Bass);
                setLaneIncluded (ls, fullB, sc, true);
                setLaneIncluded (ls, fullB, rd, true);
                setLaneIncluded (ls, fullB, bs, true);
                const auto fv = generateBox (ls, fullB);
                std::vector<int> busyBar ((size_t) ls.boxes[(size_t) fullB].len, 0), rideBar ((size_t) ls.boxes[(size_t) fullB].len, 0);
                std::vector<double> kickBeats;
                int bassOk = 0, bassN = 0;
                for (auto& n : fv)
                {
                    const int bar = std::min ((int) (n.beat / 4.0), (int) busyBar.size() - 1);
                    if (n.lane < kNumBreakLanes && n.lane != BK_Riser && n.lane != BK_RevCrash && n.lane != BK_Down && n.lane != BK_Crash) busyBar[(size_t) bar]++;
                    if (n.lane == rd && std::fmod (n.beat, 4.0) >= 1.0) rideBar[(size_t) bar]++;   // a hit in a bar's first beat can carry over from the bar before
                    if (n.lane == BK_Kick || n.lane == BK_KickThin) kickBeats.push_back (n.beat);
                }
                for (auto& n : fv) if (n.lane == bs) { ++bassN; for (double k : kickBeats) if (std::abs (n.beat - k - 0.5) < 1e-6) { ++bassOk; break; } }
                bool rideFollows = true;
                for (size_t i = 0; i < busyBar.size(); ++i) if (busyBar[i] == 0 && rideBar[i] > 0) rideFollows = false;
                CHECK (countLane (fv, sc) > 0 && countLane (fv, rd) > 0 && rideFollows, "full breakdown: IN Screech Stab (%d) and Ride (%d) play, silent where the breakdown is silent (%d)", countLane (fv, sc), countLane (fv, rd), (int) rideFollows);
                CHECK (bassN > 0 && bassOk == bassN, "full breakdown: IN Bass on the off-beat after each breakdown kick (%d)", bassN);
                // comes in at bar 30 for the stab
                auto& lsc = editLaneSet (ls, fullB, sc);
                lsc.entry = 30;
                double first = 1e9;
                for (auto& n : generateBox (ls, fullB)) if (n.lane == sc) first = std::min (first, n.beat);
                CHECK (first >= 29 * 4.0 - 1e-6, "breakdown IN lane: Comes In At bar 30");
                resetLaneSet (ls, fullB, sc);
                // mute works on an extra lane
                setLaneMuted (ls, fullB, rd, true);
                CHECK (countLane (generateBox (ls, fullB), rd) == 0, "M mutes an IN lane in a breakdown");
                setLaneMuted (ls, fullB, rd, false);
                for (int l : { sc, rd, bs }) setLaneIncluded (ls, fullB, l, false);
            }
            {
                // song key: Bass G1, Mid Bass G2, Screech Stab G3 in G; Hardcore Stabs and the kicks stay; patterns stay in the scale
                Song k = ls;
                k.key = 7; k.scale = 0;
                applyKey (k);
                auto noteOf = [&] (Role r) { for (auto& l : k.dropLanes) if (l.role == r) return l.note; return -1; };
                CHECK (noteOf (Role::Bass) == 43 && noteOf (Role::MidBass) == 55 && noteOf (Role::Stab) == 67 && noteOf (Role::HardcoreStab) == 60 && noteOf (Role::Kick) == 60,
                       "key G: Bass G1 (43), Mid Bass G2 (55), Screech G3 (67), Hardcore Stabs and kick stay on C3");
                CHECK (snapToScale (12, 0) == 12 && snapToScale (7, 0) == 7 && snapToScale (4, 0) == 3 && snapToScale (-5, 0) == -5 && snapToScale (4, 1) == 4 && snapToScale (1, 0) == 0,
                       "scale snapping: octaves and fifths stay, a major third becomes minor in a minor key");
                const int sc = laneIdx (Role::Stab), bassL = laneIdx (Role::Bass);
                setLaneIncluded (k, main, sc, true);
                bool inScale = true;
                int stabNotes = 0;
                for (int roll = 0; roll < 6; ++roll)
                {
                    diceNew (k.boxes[(size_t) main]);
                    for (auto& n : generateBox (k, main))
                        if (n.lane == sc || n.lane == bassL)
                        {
                            const int iv = ((n.note - 7) % 12 + 12) % 12;
                            bool ok = false;
                            for (int st : scaleSteps (0)) ok = ok || st == iv;
                            inScale = inScale && ok;
                            stabNotes += n.lane == sc;
                        }
                }
                CHECK (inScale && stabNotes > 0, "key lanes stay in G minor through 6 rolls (%d stab notes)", stabNotes);
            }
            {
                // Rate on a lane: the grid in the bars it plays
                Song r = ls;
                Box& rb = r.boxes[(size_t) main];
                const int oh = laneIdx (Role::OpenHat), sh = laneIdx (Role::Shaker);
                setLaneIncluded (r, main, oh, true);
                auto barsOf = [&] (int lane) { std::set<int> bs; for (auto& n : generateBox (r, main)) if (n.lane == lane) bs.insert ((int) (n.beat / 4.0)); return (int) bs.size(); };
                const int ohBars = barsOf (oh);
                editLaneSet (r, main, oh).rate = 4;
                CHECK (countLane (generateBox (r, main), oh) == ohBars * 16 - 0 || countLane (generateBox (r, main), oh) == ohBars * 16, "Rate 1/16 on the open hat: 16 a bar (%d bars)", ohBars);
                editLaneSet (r, main, oh).rate = 2;
                bool off = true;
                for (auto& n : generateBox (r, main)) if (n.lane == oh) off = off && std::abs (std::fmod (n.beat, 1.0) - 0.5) < 1e-6 && std::abs (n.len - 0.5) < 0.01;
                CHECK (off && countLane (generateBox (r, main), oh) == ohBars * 4, "Rate 8ths off-beat: the &, an 8th long");
                editLaneSet (r, main, oh).rate = 5;
                editLaneSet (r, main, oh).density = 50;
                const int d32 = countLane (generateBox (r, main), oh);
                CHECK (d32 == ohBars * 32 - (int) std::lround (ohBars * 32 * 0.5), "Rate 1/32 with Density 50%%: half the 32nds (%d)", d32);
                resetLaneSet (r, main, oh);
                editLaneSet (r, main, sh).rate = 1;
                bool quarters = true;
                for (auto& n : generateBox (r, main)) if (n.lane == sh) quarters = quarters && std::abs (n.beat - std::round (n.beat)) < 1e-6;
                CHECK (quarters && countLane (generateBox (r, main), sh) > 0, "Rate 1/4 on the shaker: on the beat");
                (void) rb;
            }
            {
                // standard first: at Variation 0 every groove lane plays its standard groove; at the default 25% most bars do
                Song v0 = ls;
                Box& vb = v0.boxes[(size_t) main];
                vb.set ("variation", 0);
                vb.set ("humanize", 0);
                const int rim = laneIdx (Role::Rim), ride = laneIdx (Role::Ride);
                setLaneIncluded (v0, main, rim, true);
                setLaneIncluded (v0, main, ride, true);
                const auto v = generateBox (v0, main);
                bool rimOk = countLane (v, rim) > 0, rideOk = countLane (v, ride) > 0;
                for (auto& n : v)
                {
                    const double f = std::fmod (n.beat, 1.0);
                    if (n.lane == rim) rimOk = rimOk && std::abs (f - 0.5) > 1e-6;          // never on the &
                    if (n.lane == ride) rideOk = rideOk && std::abs (f) < 1e-6;             // on the beat
                }
                CHECK (rimOk && rideOk, "Variation 0: Rim off the &, Ride on the beat");
                CHECK (paramsFor (BoxType::Drop).size() > 0 && [&] { for (auto& p : paramsFor (BoxType::Drop)) if (p.key == "variation") return p.def == 25; return false; }(), "drops default to Variation 25%%");
            }
            {
                // Screech Riser in a breakdown: the fake drop (Pump..., Drop-out, Pump, Riser), Restricted style
                Song sr = ls;
                const int srD = laneIdx (Role::ScreechRiser), rmD = laneIdx (Role::Rumble);
                const int srL = kNumBreakLanes + srD, rmL = kNumBreakLanes + rmD;
                int fb = -1;
                for (int i = 0; i < (int) sr.boxes.size(); ++i) if (sr.boxes[(size_t) i].type == BoxType::Full) { fb = i; break; }
                Box& fx = sr.boxes[(size_t) fb];
                fx.set ("extreme", 0);   // no fake drop of its own: the lane makes the window
                CHECK (! isLaneIncluded (sr, fb, srL) && countLane (generateBox (sr, fb), srL) == 0, "Screech Riser is off until ticked IN");
                setLaneIncluded (sr, fb, srL, true);
                const auto v = generateBox (sr, fb);
                const int root = kBaseNote;
                std::map<int, std::vector<Note>> byBar;
                for (auto& n : v) if (n.lane == srL) byBar[(int) (n.beat / 4.0)].push_back (n);
                const int len = fx.len;
                bool window = byBar.size() == 6 && byBar.begin()->first == len - 8 && byBar.rbegin()->first == len - 3;
                CHECK (window, "6-bar window ending 2 bars before the drop (bars %d-%d of %d)", byBar.empty() ? -1 : byBar.begin()->first + 1, byBar.empty() ? -1 : byBar.rbegin()->first + 1, len);
                auto pitches = [&] (int bar) { std::set<int> p; for (auto& n : byBar[bar]) p.insert (n.note - root); return p; };
                const int w0 = len - 8;
                const std::set<int> pumpSet { 3 }, dropSet { 0, 1, 2 };
                CHECK (pitches (w0) == pumpSet && pitches (w0 + 3) == dropSet && pitches (w0 + 4) == pumpSet,
                       "Pump on the minor third, Drop-out slides 2 > 1 > 0 semitones, Pump again");
                const auto rp = pitches (w0 + 5);
                CHECK (rp.count (3) && *rp.rbegin() == 11 && rp.size() >= 6, "Riser climbs to a semitone under the octave");
                bool onlyScreech = true, kicksOut = true;
                int rumbleBars = 0;
                std::set<int> rmBars;
                for (auto& n : v)
                {
                    const int bar = (int) (n.beat / 4.0);
                    if (bar == w0 + 3 && n.lane != srL) onlyScreech = false;
                    if ((n.lane == BK_Kick || n.lane == BK_KickThin) && bar >= w0 && bar < w0 + 6) kicksOut = false;
                    if (n.lane == rmL) rmBars.insert (bar);
                }
                rumbleBars = (int) rmBars.size();
                CHECK (onlyScreech && kicksOut && rumbleBars == 5 && ! rmBars.count (w0 + 3), "Drop-out bar is screech only; no kicks in the fake drop; Rumble in the other 5 bars");
                int sweeps = 0;
                for (auto& n : v) if (n.lane == BK_Riser && ((std::abs (n.beat - (w0 - 2) * 4.0) < 1e-6) || std::abs (n.beat - (w0 + 6) * 4.0) < 1e-6)) ++sweeps;
                CHECK (sweeps == 2, "sweeps on the Riser lane in the 2 bars before and after (%d)", sweeps);
                fx.set ("srKicks", 1); fx.set ("srMute", 0); fx.set ("srSweeps", 0); fx.set ("srLen", 1);
                std::set<int> b4;
                for (auto& n : generateBox (sr, fb)) if (n.lane == srL) b4.insert ((int) (n.beat / 4.0));
                CHECK (b4.size() == 4 && *b4.rbegin() == len - 3, "Screech Riser Length 4 bars");
                fx.set ("srKicks", 0); fx.set ("srMute", 1); fx.set ("srSweeps", 1); fx.set ("srLen", 2);
                // follows the key without snapping: in G the pump is A# (G4 = 79 is the root in octave 4)
                sr.key = 7; applyKey (sr);
                int lanesNote = -1;
                for (auto& l : sr.dropLanes) if (l.role == Role::ScreechRiser) lanesNote = l.note;
                CHECK (lanesNote == 79, "Screech Riser root in G: G4 (%d)", lanesNote);
                // a breakdown with its own fake drop: the window lines up with it
                Song fk = ls;
                Box& fkb = fk.boxes[(size_t) fb];
                fkb.set ("extreme", 100);
                int runStart = -1, runLen = 0;
                {
                    std::vector<int> kpb ((size_t) fkb.len, 0);
                    for (auto& n : generateBox (fk, fb)) if (n.lane == BK_Kick || n.lane == BK_KickThin) kpb[(size_t) std::min ((int) (n.beat / 4.0), fkb.len - 1)]++;
                    int st = -1, lastK = -1;
                    for (int bar = 0; bar <= fkb.len; ++bar)
                    {
                        const bool k = bar < fkb.len && kpb[(size_t) bar] >= 3;
                        if (k) { if (st < 0) st = bar; lastK = bar; continue; }
                        if (st >= 0 && (bar - lastK > 1 || bar == fkb.len)) { if (lastK - st + 1 >= 3 && lastK <= fkb.len - 2) { runStart = st; runLen = std::min (8, lastK - st + 1); } st = -1; }
                    }
                }
                setLaneIncluded (fk, fb, srL, true);
                std::set<int> fkBars;
                for (auto& n : generateBox (fk, fb)) if (n.lane == srL) fkBars.insert ((int) (n.beat / 4.0));
                CHECK (runStart < 0 || ((int) fkBars.size() == runLen && *fkBars.begin() == runStart),
                       "lines up with the breakdown's own fake drop (bars %d +%d)", runStart + 1, runLen);
            }
            {
                // Screech Riser in a drop: tension at the end - Fall into a breakdown, Climb into a drop
                Song dt = ls;
                const int srD = laneIdx (Role::ScreechRiser);
                int beforeBreak = -1, beforeDrop = -1;
                for (int i = 0; i + 1 < (int) dt.boxes.size(); ++i)
                {
                    if (dt.boxes[(size_t) i].type != BoxType::Drop) continue;
                    const auto nx = dt.boxes[(size_t) i + 1].type;
                    if (isBreak (nx) && beforeBreak < 0) beforeBreak = i;
                    if (nx == BoxType::Drop && beforeDrop < 0) beforeDrop = i;
                }
                setLaneIncluded (dt, beforeBreak, srD, true);
                const Box& bb1 = dt.boxes[(size_t) beforeBreak];
                const int root = dt.dropLanes[(size_t) srD].note;
                std::set<int> bars, offs;
                for (auto& n : generateBox (dt, beforeBreak)) if (n.lane == srD) { bars.insert ((int) (n.beat / 4.0)); offs.insert (n.note - root); }
                CHECK (bars.size() == 1 && *bars.begin() == bb1.len - 1 && offs.count (-3) && *offs.rbegin() == 3, "drop into a breakdown: 1 bar of Fall at the end");
                dt.boxes[(size_t) beforeBreak].set ("srTension", 1);
                bars.clear();
                for (auto& n : generateBox (dt, beforeBreak)) if (n.lane == srD) bars.insert ((int) (n.beat / 4.0));
                CHECK (bars.size() == 2, "Screech Tension 2 bars: Pump then Fall");
                if (beforeDrop >= 0)
                {
                    setLaneIncluded (dt, beforeDrop, srD, true);
                    std::set<int> o2;
                    for (auto& n : generateBox (dt, beforeDrop)) if (n.lane == srD) o2.insert (n.note - root);
                    CHECK (! o2.empty() && *o2.rbegin() == 11, "drop into a drop: Climb");
                }
                int mx = mixCheckIndex (dt), rm = 0, srN = 0;
                for (auto& n : generateBox (dt, mx)) { rm += n.lane == laneIdx (Role::Rumble); srN += n.lane == srD; }
                CHECK (rm == 32 && srN > 0, "mix check: Rumble every beat (%d), Screech Riser pumping", rm);
                int dropRumble = 0;
                for (auto& n : generateBox (dt, beforeBreak)) dropRumble += n.lane == laneIdx (Role::Rumble);
                CHECK (dropRumble == bb1.len * 4, "drops: Rumble on every beat");
            }
            {
                // Acid lane: Loop, Phrase, Line, Climb, Call & Response
                Song ac = ls;
                const int aD = laneIdx (Role::Acid), stD = laneIdx (Role::Stab);
                int di = -1;
                for (int i = 0; i + 1 < (int) ac.boxes.size(); ++i) if (ac.boxes[(size_t) i].type == BoxType::Drop && ac.boxes[(size_t) i].len >= 7) { di = i; break; }
                Box& ab = ac.boxes[(size_t) di];
                CHECK (countLane (generateBox (ac, di), aD) == 0, "Acid is off until ticked IN");
                setLaneIncluded (ac, di, aD, true);
                ab.set ("acidClimb", 0);
                auto av = [&] { std::vector<Note> r; for (auto& n : generateBox (ac, di)) if (n.lane == aD) r.push_back (n); return r; };
                auto v1 = av ();
                CHECK (v1.size() == 1 && std::abs (v1[0].len - (ab.len * 4.0 - 0.05)) < 0.01 && v1[0].note == kBaseNote, "Loop: one long C3 note over the box");
                ab.set ("acidStyle", 1);
                auto v2 = av ();
                CHECK ((int) v2.size() == (ab.len + 3) / 4, "Phrase: a note every 4 bars (%zu)", v2.size());
                ab.set ("acidStyle", 2);
                auto v3 = av ();
                bool inKey = ! v3.empty();
                for (auto& n : v3)
                {
                    const int iv = ((n.note - ac.dropLanes[(size_t) aD].note) % 12 + 12) % 12;
                    bool ok = false;
                    for (int st : scaleSteps (ac.scale)) ok = ok || st == iv;
                    inKey = inKey && ok && std::abs (n.beat * 4.0 - std::round (n.beat * 4.0)) < 1e-6;
                }
                CHECK (inKey && (int) v3.size() > ab.len * 6, "Line: 16ths in the key (%zu notes)", v3.size());
                ab.set ("acidStyle", 0); ab.set ("acidClimb", 1);
                setLaneIncluded (ac, di, aD, true);
                auto v4 = av ();
                CHECK (v4.size() == 4 && v4.back().note == kBaseNote + 12, "Loop with Climb: the loop, then 3 bars stepping up to the octave");
                ab.set ("acidClimb", 0); ab.set ("acidCR", 1);
                std::set<int> acidB, stabB;
                for (auto& n : generateBox (ac, di)) { if (n.lane == aD) for (int q = (int) (n.beat / 4.0); q * 4.0 < n.beat + n.len - 1e-6; ++q) acidB.insert (q); if (n.lane == stD) stabB.insert ((int) (n.beat / 4.0)); }
                CHECK (acidB.count (0) && acidB.count (2) && ! acidB.count (3) && stabB.count (4), "Call & Response 4+4: acid bars 1-3, a gap, the screech answers from bar 5");
            }
            {
                // outro styles on a scratch song
                Song os;
                os.mode = Mode::Scratch;
                applyTemplate (os, "Hard techno track");
                int oi = -1;
                for (int i = 0; i < (int) os.boxes.size(); ++i) if (os.boxes[(size_t) i].type == BoxType::Outro) oi = i;
                Box& ob = os.boxes[(size_t) oi];
                auto lane = [&] (Role r) { for (size_t i = 0; i < os.dropLanes.size(); ++i) if (os.dropLanes[i].role == r) return (int) i; return -1; };
                auto lastBar = [&] (int ln) { int m = -1; for (auto& n : generateBox (os, oi)) if (n.lane == ln) m = std::max (m, (int) (n.beat / 4.0)); return m; };
                ob.set ("outroStyle", 1);
                int bassEnd = 0, bassStart = 0, thin = 0;
                for (auto& n : generateBox (os, oi))
                {
                    if (n.lane == lane (Role::Bass)) { if (n.beat < 4.0) bassStart = std::max (bassStart, n.vel); if ((int) (n.beat / 4.0) == ob.len - 2) bassEnd = std::max (bassEnd, n.vel); }
                    thin += n.lane == kDropKickThin;
                }
                CHECK (bassEnd < bassStart && thin > 0 && lastBar (lane (Role::ClosedHat)) == ob.len - 1, "Low-cut fade: the bass fades, the kick goes thin, the hats play to the end");
                ob.set ("outroStyle", 3);
                CHECK (lastBar (lane (Role::Kick)) < ob.len / 2 && lastBar (lane (Role::ClosedHat)) == ob.len - 1, "Kick out, hats ride: the kick stops halfway, the hats carry on");
                ob.set ("outroStyle", 4);
                CHECK (lastBar (lane (Role::Kick)) == ob.len - 1 && lastBar (lane (Role::Bass)) == ob.len - 1, "Hard stop: everything to the end");
            }
            {
                // clean MIDI: no two notes on one lane and pitch overlap or start within 1/48 beat, none shorter than a 64th unless the next hit is sooner
                bool clean = true;
                int checked = 0;
                Song all = ls;
                for (auto& bx : all.boxes) bx.set ("humanize", 100);
                for (int i = 0; i < (int) all.boxes.size(); ++i)
                {
                    auto v = generateBox (all, i);
                    std::sort (v.begin(), v.end(), [] (const Note& x, const Note& y) { return x.lane != y.lane ? x.lane < y.lane : x.note != y.note ? x.note < y.note : x.beat < y.beat; });
                    for (size_t k = 0; k + 1 < v.size(); ++k)
                        if (v[k].lane == v[k + 1].lane && v[k].note == v[k + 1].note)
                        {
                            ++checked;
                            const double gap = v[k + 1].beat - v[k].beat;
                            if (gap < 1.0 / 48.0 - 1e-9 || v[k].beat + v[k].len > v[k + 1].beat - 1.0 / 960.0 + 1e-9) clean = false;
                            if (v[k].len < std::min (1.0 / 16.0, gap - 2.0 / 960.0) - 1e-9) clean = false;
                        }
                }
                CHECK (clean && checked > 1000, "clean MIDI at full humanise: no overlaps, no near-duplicates, no tiny notes (%d note pairs)", checked);
            }
            // older saved lane lists get the new kick lanes
            std::vector<DropLane> old;
            for (auto& l : defaultDropLanes()) if ((! isKickRole (l.role) && ! isBassRole (l.role) && l.role != Role::HardcoreStab && l.role != Role::Rumble && l.role != Role::ScreechRiser) || l.role == Role::Kick) old.push_back (l);
            old[0].name = "Kick";
            ensureKickLanes (old);
            CHECK (old.size() == defaultDropLanes().size() && old[0].name == "Kick Primary" && old[1].role == Role::KickSecondary && old[3].role == Role::KickRolling
                   && old[4].role == Role::KickTop && old[5].role == Role::HardcoreStab && old[6].role == Role::Bass && old[7].role == Role::MidBass && old[6].note == 36 && old[7].note == 48,
                   "v1.2 lane lists get the kick, Hardcore Stabs and bass lanes");
            // a v1.3.0 list (kicks, no bass) gets the bass lanes right under the kicks
            std::vector<DropLane> v130;
            for (auto& l : defaultDropLanes()) if (! isBassRole (l.role) && l.role != Role::HardcoreStab && l.role != Role::Rumble && l.role != Role::ScreechRiser) v130.push_back (l);
            ensureKickLanes (v130);
            CHECK (v130.size() == defaultDropLanes().size() && v130[4].role == Role::KickTop && v130[5].role == Role::HardcoreStab && v130[6].role == Role::Bass && v130[7].role == Role::MidBass && v130[8].role == Role::BassPunchy && v130[9].role == Role::Rumble && v130[10].role == Role::ClosedHat,
                   "v1.3.0 lane lists get Hardcore Stabs, Bass and Mid Bass under the kicks");
            std::vector<DropLane> v131;
            for (auto& l : defaultDropLanes()) if (l.role != Role::HardcoreStab && l.role != Role::Rumble && l.role != Role::ScreechRiser) v131.push_back (l);
            ensureKickLanes (v131);
            CHECK (v131[4].role == Role::KickTop && v131[5].role == Role::HardcoreStab && v131[6].role == Role::Bass, "v1.3.1 lane lists get Hardcore Stabs between the kicks and the bass");
            {
                int stabAt = -1, srAt = -1;
                for (int i = 0; i < (int) v131.size(); ++i) { if (v131[(size_t) i].role == Role::Stab) stabAt = i; if (v131[(size_t) i].role == Role::ScreechRiser) srAt = i; }
                CHECK (v131.size() == defaultDropLanes().size() && srAt == stabAt + 1 && v131[(size_t) srAt].followsKey && v131[(size_t) srAt].keyOctave == 4,
                       "older lane lists get the Screech Riser (after Screech Stab, key octave 4) and the Rumble");
            }
        }
    }

    // ================================================================ sounds and round trip
    std::printf ("Sounds and round trip\n");
    {
        Sounds snd;
        snd.build (48000.0, 150.0, 4.0);
        for (int r = 0; r < (int) Role::Count; ++r)
        {
            auto x = snd.get ((Role) r);
            float pk = 0;
            bool fin = true;
            if (x) for (int i = 0; i < x->size(); ++i) { pk = std::max (pk, std::abs (x->l[(size_t) i])); fin = fin && std::isfinite (x->l[(size_t) i]); }
            CHECK (x && x->size() > 100 && pk > 0.1f && pk <= 1.0f && fin, "built-in %s", roleName ((Role) r));
        }
        CHECK (std::abs (snd.get (Role::RevCrash)->size() - 4 * 60.0 / 150.0 * 48000.0) < 2, "reverse crash is exactly 4 beats");
        Player pl;
        pl.trigger (snd.get (Role::OpenHat), 1.0, 1.0f, 0, 1, false);
        std::vector<float> l (512), r (512);
        pl.render (l.data(), r.data(), 512);
        pl.trigger (snd.get (Role::ClosedHat), 1.0, 1.0f, 0, 1, true);
        for (int k = 0; k < 4; ++k) pl.render (l.data(), r.data(), 512);
        CHECK (pl.activeVoices() == 1, "closed hat chokes the open hat (%d voices)", pl.activeVoices());
        for (int k = 0; k < 6; ++k) pl.render (l.data(), r.data(), 512);
        CHECK (pl.activeVoices() == 0, "voices end");

        // render a scratch song and learn it back
        Song s;
        s.mode = Mode::Scratch;
        s.bpm = 150.0;
        applyTemplate (s, "Short tool");
        std::vector<float> L, R;
        renderSong (s, 44100.0, L, R);
        writeWav ("/tmp/bb_roundtrip.wav", L, R, 44100);
        std::vector<float> mono (L.size());
        for (size_t i = 0; i < L.size(); ++i) mono[i] = 0.5f * (L[i] + R[i]);
        auto a = analyseTrack (mono, 44100.0);
        std::string got;
        for (auto& b : a.boxes) got += std::string (typeId (b.type)) + ":" + std::to_string (b.start + 1) + "-" + std::to_string (b.start + b.len) + " ";
        std::printf ("  scratch song: introfull:1-8 drop:9-40 filler:41-48 drop:49-80 outro:81-88\n  learned back: %s(%.2f BPM)\n", got.c_str(), a.bpm);
        CHECK (std::abs (a.bpm - 150.0) < 0.01, "tempo learned back %.2f", a.bpm);
        bool foundFiller = false;
        for (auto& b : a.boxes) if (isBreak (b.type) && b.start >= 38 && b.start <= 41 && b.start + b.len >= 46 && b.start + b.len <= 49) foundFiller = true;
        CHECK (foundFiller, "the filler breakdown is found where it was written");
    }

    if (argc > 4)
    {
        // Bounce Back - Acidus (MXGN): acid from bar 89 to about 152, then screech stabs
        WavData w;
        CHECK (readWav (argv[4], w), "read Bounce Back");
        auto a = analyseTrack (w.mono, w.sr);
        CHECK (a.acid.size() == 1 && std::abs (a.acid[0].first + 1 - 89) <= 3 && std::abs (a.acid[0].second + 1 - 152) <= 8,
               "Bounce Back: acid detected at bars %d-%d (it plays 89-152)", a.acid.empty() ? -1 : a.acid[0].first + 1, a.acid.empty() ? -1 : a.acid[0].second + 1);
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        int uAcid = -1, aL = -1;
        for (size_t i2 = 0; i2 < song.dropLanes.size(); ++i2) if (song.dropLanes[i2].role == Role::Acid) { uAcid = song.dropLanes[i2].uid; aL = (int) i2; }
        std::set<int> acidBars;
        for (int i2 = 0; i2 < (int) song.boxes.size(); ++i2)
        {
            const Box& bx = song.boxes[(size_t) i2];
            if (bx.type == BoxType::MixCheck) continue;
            const int lane = isDropType (bx.type) ? aL : kNumBreakLanes + aL;
            for (auto& n : generateBox (song, i2)) if (n.lane == lane) for (int q = (int) (n.beat / 4.0); q < (int) ((n.beat + n.len) / 4.0 - 1e-6) + 1; ++q) acidBars.insert (bx.start + q + 1);
        }
        CHECK (! acidBars.empty() && std::abs (*acidBars.begin() - 89) <= 3 && std::abs (*acidBars.rbegin() - 152) <= 8,
               "Bounce Back: the Acid lane plays bars %d-%d", acidBars.empty() ? -1 : *acidBars.begin(), acidBars.empty() ? -1 : *acidBars.rbegin());
        const Box& fl = song.boxes[(size_t) song.boxAtBar (150)];
        int stabL = -1;
        for (size_t i2 = 0; i2 < song.dropLanes.size(); ++i2) if (song.dropLanes[i2].role == Role::Stab) stabL = kNumBreakLanes + (int) i2;
        int scat = 0, lastBarHits = 0;
        for (auto& n : generateBox (song, song.boxAtBar (150))) if (n.lane == stabL) { ++scat; if ((int) (n.beat / 4.0) == fl.len - 1) ++lastBarHits; }
        {
            int fake = 0;
            for (int b2 = 88; b2 < 104; ++b2) fake += song.learned[(size_t) b2].vocal ? 1 : 0;
            CHECK (fake == 0, "Bounce Back: the acid and screech in 89-104 aren't taken for vocals (%d)", fake);
        }
        (void) scat; (void) lastBarHits;
        // ---- against the producer's own MIDI (Tools/answers): breakdown bars 37-40 and the screech riser 152-160
        {
            std::string dir = __FILE__;
            dir = dir.substr (0, dir.find_last_of ("/\\") + 1) + "answers/";
            auto key = [&] (const char* name)
            {
                std::vector<std::array<double, 4>> v;
                std::ifstream in (dir + "bounce_back_" + name + ".txt");
                std::string line;
                while (std::getline (in, line))
                {
                    if (line.empty() || line[0] == '#') continue;
                    std::istringstream ls (line);
                    double st2, ln, nt, vl;
                    if (ls >> st2 >> ln >> nt >> vl) v.push_back ({ st2, ln, nt, vl });
                }
                return v;
            };
            const int bi37 = song.boxAtBar (36);
            const Box& b37 = song.boxes[(size_t) bi37];
            const auto gen = generateBox (song, bi37);
            int stabRow = -1, srRow = -1, stabLane = -1;
            for (size_t i2 = 0; i2 < song.dropLanes.size(); ++i2)
            {
                if (song.dropLanes[i2].role == Role::HardcoreStab) stabRow = kNumBreakLanes + (int) i2;
                if (song.dropLanes[i2].role == Role::ScreechRiser) srRow = kNumBreakLanes + (int) i2;
                if (song.dropLanes[i2].role == Role::Stab) stabLane = kNumBreakLanes + (int) i2;
            }
            // hits the plugin writes on a lane in bars 37-40, matched to the key within a tolerance (beats)
            auto scoreIn = [&] (const std::vector<Note>& notes, const char* name, int lane, double tol, int& hit, int& total, int& extra)
            {
                const auto k = key (name);
                std::vector<double> mine;
                for (auto& n : notes) if (n.lane == lane) { const double at = n.beat + b37.start * 4.0; if (at >= 36 * 4 - 1e-6 && at < 40 * 4 - 1e-6) mine.push_back (at); }
                hit = 0; total = 0;
                std::vector<bool> used (mine.size(), false);
                for (auto& x : k)
                {
                    if (x[0] < 36 * 4 - 1e-6 || x[0] >= 40 * 4 - 1e-6) continue;
                    ++total;
                    for (size_t j = 0; j < mine.size(); ++j) if (! used[j] && std::abs (mine[j] - x[0]) <= tol + 1e-6) { used[j] = true; ++hit; break; }
                }
                extra = (int) std::count (used.begin(), used.end(), false);
            };
            auto score = [&] (const char* name, int lane, double tol, double minHit, int maxExtra)
            {
                const auto k = key (name);
                std::vector<double> mine;
                for (auto& n : gen) if (n.lane == lane) { const double at = n.beat + b37.start * 4.0; if (at >= 36 * 4 - 1e-6 && at < 40 * 4 - 1e-6) mine.push_back (at); }
                int hit = 0, total = 0;
                std::vector<bool> used (mine.size(), false);
                for (auto& x : k)
                {
                    if (x[0] < 36 * 4 - 1e-6 || x[0] >= 40 * 4 - 1e-6) continue;
                    ++total;
                    for (size_t j = 0; j < mine.size(); ++j) if (! used[j] && std::abs (mine[j] - x[0]) <= tol + 1e-6) { used[j] = true; ++hit; break; }
                }
                const int extra = (int) std::count (used.begin(), used.end(), false);
                std::printf ("  answer key %-9s %2d of %2d hits (%3.0f%%), %d extra\n", name, hit, total, total ? 100.0 * hit / total : 0.0, extra);
                CHECK (total > 0 && hit >= minHit * total && extra <= maxExtra, "Bounce Back bars 37-40, %s: %d of %d hits, %d extra", name, hit, total, extra);
            };
            score ("kickthin", BK_KickThin, 0.05, 0.85, 0);
            score ("toms", BK_Toms, 0.05, 0.95, 2);
            score ("clap", BK_Clap, 0.13, 0.70, 6);    // the key puts the clap a 32nd early; the track's clap starts with the beat
            score ("snare", BK_Snare, 0.05, 0.60, 4);
            score ("stabs", stabRow, 0.26, 0.65, 3);
            // no full kicks where the stabs are (bar 40 was read as kicks before)
            int fake = 0;
            for (auto& n : gen) if (n.lane == BK_Kick && n.beat + b37.start * 4.0 >= 39 * 4 - 1e-6 && n.beat + b37.start * 4.0 < 40 * 4 - 1e-6) ++fake;
            CHECK (fake == 0, "Bounce Back bar 40: hardcore stabs, not kicks (%d kicks)", fake);
            // REPAIR on the breakdown: the hit rates against the producer's MIDI before and after
            {
                struct L { const char* n; int lane; double tol; };
                const L ls[] = { { "kickthin", BK_KickThin, 0.05 }, { "toms", BK_Toms, 0.05 }, { "clap", BK_Clap, 0.13 }, { "snare", BK_Snare, 0.05 }, { "stabs", stabRow, 0.26 } };
                int hb = 0, eb = 0, ha = 0, ea = 0, tt = 0;
                const int changes = repairBox (song, bi37);
                const auto rep = generateBox (song, bi37);
                for (auto& l : ls)
                {
                    int h0, t0, e0, h1, t1, e1;
                    scoreIn (gen, l.n, l.lane, l.tol, h0, t0, e0);
                    scoreIn (rep, l.n, l.lane, l.tol, h1, t1, e1);
                    std::printf ("  REPAIR %-9s %2d -> %2d of %2d hits, extra %d -> %d\n", l.n, h0, h1, t0, e0, e1);
                    hb += h0; ha += h1; eb += e0; ea += e1; tt += t0;
                }
                CHECK (changes > 0 && song.boxes[(size_t) bi37].repMode == 1 && ha - ea >= hb - eb, "REPAIR on Bounce Back's breakdown: %d changes, hits %d -> %d of %d, extra %d -> %d", changes, hb, ha, tt, eb, ea);
                // what was added is on the box, and taking it back gives the box as it was
                const auto& rb = song.boxes[(size_t) bi37];
                int added = 0;
                for (auto& x : rb.repAdd) added += std::any_of (rep.begin(), rep.end(), [&] (const Note& y) { return y.lane == x.lane && std::abs (y.beat - x.beat) < 1e-3; });
                CHECK (added == (int) rb.repAdd.size(), "every hit REPAIR added plays (%d of %zu)", added, rb.repAdd.size());
                undoRepair (song, bi37);
                CHECK (generateBox (song, bi37).size() == gen.size() && song.boxes[(size_t) bi37].repMode == 0, "UNDO REPAIR gives the box back as it was");
                // straighten: every bar of a lane plays its main pattern (fills kept)
                const int sc = repairBox (song, bi37, true);
                CHECK (sc >= changes && song.boxes[(size_t) bi37].repMode == 2, "Straighten changes at least as much as Fill Gaps (%d vs %d)", sc, changes);
                undoRepair (song, bi37);
            }
            // the riser climbs over 38-41 and 49-55: the Riser lane follows it
            int r38 = 0;
            for (auto& n : gen) if (n.lane == BK_Riser && std::abs (n.beat + b37.start * 4.0 - 37 * 4) < 0.01 && n.len >= 15.0) ++r38;
            CHECK (r38 == 1, "Bounce Back: the riser plays from bar 38 to the end of bar 41");
            // the screech riser 153-160: the track's notes (exact pitches), in place of generated stabs
            const int fi = song.boxAtBar (150);
            const Box& fb = song.boxes[(size_t) fi];
            const auto fv = generateBox (song, fi);
            const auto sk = key ("screech");
            std::vector<std::array<double, 3>> mine;
            int stabsThere = 0;
            for (auto& n : fv)
            {
                const double at = n.beat + fb.start * 4.0;
                if (n.lane == srRow) mine.push_back ({ at, n.len, (double) (n.note - kBaseNote + song.dropLanes[(size_t) (srRow - kNumBreakLanes)].note) });
                if (n.lane == stabLane && at >= 152 * 4 - 1e-6) ++stabsThere;
            }
            auto sounding = [] (const auto& v, double t, bool four) { for (auto& x : v) if (t >= x[0] - 0.01 && t < x[0] + std::max (x[1], 0.25) - 0.01) return (int) (four ? x[2] : x[2]); return -1; };
            int both = 0, same = 0, keyOnly = 0;
            for (double t = 152 * 4; t < 160 * 4 - 1e-6; t += 0.25)
            {
                int kp = -1; for (auto& x : sk) if (t >= x[0] - 0.01 && t < x[0] + x[1] - 0.01) { kp = (int) x[2]; break; }
                const int mp = sounding (mine, t, false);
                if (kp >= 0 && mp >= 0) { ++both; same += kp == mp; } else if (kp >= 0) ++keyOnly;
            }
            std::printf ("  answer key screech   %d of %d 16ths found, %d at the right pitch (%.0f%%)\n", both, both + keyOnly, same, both ? 100.0 * same / both : 0.0);
            CHECK (both >= 0.85 * (both + keyOnly) && same >= 0.7 * both, "Bounce Back 153-160: the screech riser's notes (%d of %d found, %d right pitch)", both, both + keyOnly, same);
            CHECK (stabsThere == 0, "Bounce Back 153-160: no generated screech stabs on top of the screech riser (%d)", stabsThere);
        }
        (void) uAcid;
        {
            // the breakdown's kicks: one on the downbeat of every other bar, 89-103 (they were missing before v1.6.1)
            bool ok = true;
            std::string got;
            for (int bar = 89; bar <= 103; ++bar)
            {
                const int bi = song.boxAtBar (bar - 1);
                const Box& bx = song.boxes[(size_t) bi];
                int k1 = 0, other = 0;
                for (auto& n : generateBox (song, bi))
                    if (n.lane == BK_Kick && bx.start + (int) std::floor (n.beat / 4.0 + 0.01) == bar - 1) (std::abs (std::fmod (n.beat, 4.0)) < 0.05 ? k1 : other)++;
                const bool want = bar % 2 == 1;
                if ((want && k1 != 1) || (! want && k1 != 0) || other != 0) ok = false;
                got += want ? (k1 ? 'X' : '-') : (k1 ? '!' : '.');
            }
            CHECK (ok, "Bounce Back: a kick on the downbeat of every other bar, 89-103 (%s)", got.c_str());
        }
    }
    if (argc > 5)
    {
        // Tunnel Vision - Restricted (Nik Sitz) outro: a low-cut fade
        WavData w;
        CHECK (readWav (argv[5], w), "read Tunnel Vision");
        auto a = analyseTrack (w.mono, w.sr);
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        int oi = -1;
        for (int i2 = 0; i2 < (int) song.boxes.size(); ++i2) if (song.boxes[(size_t) i2].type == BoxType::Outro) oi = i2;
        CHECK (oi >= 0 && song.boxes[(size_t) oi].geti ("oStyle") == 1, "Tunnel Vision: outro learned as a low-cut fade (style %d, bars %d-%d)",
               oi >= 0 ? song.boxes[(size_t) oi].geti ("oStyle") : -1, oi >= 0 ? song.boxes[(size_t) oi].start + 1 : -1, oi >= 0 ? song.boxes[(size_t) oi].start + song.boxes[(size_t) oi].len : -1);
        int thin = 0;
        if (oi >= 0) for (auto& n : generateBox (song, oi)) thin += n.lane == kDropKickThin;
        CHECK (thin > 0, "Tunnel Vision: the kick goes thin as the low end fades (%d)", thin);
    }
    if (argc > 6)
    {
        // Tunnel Vision (full): the intro is vocals, then kicks + vocals (the quiet kick from bar 5, out at 12.5), vocals again, drop at 17
        WavData w;
        CHECK (readWav (argv[6], w), "read Tunnel Vision (full)");
        auto a = analyseTrack (w.mono, w.sr);
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        const Box& in = song.boxes[0];
        CHECK (in.start == 0 && in.len == 16 && song.boxes[1].type == BoxType::Drop && song.boxes[1].start == 16, "Tunnel Vision: intro bars 1-16, the drop at 17");
        std::string got, want;
        for (int bar = 0; bar < 16; ++bar)
        {
            int k[4] = { 0, 0, 0, 0 };
            for (auto& n : generateBox (song, 0))
                if ((n.lane == BK_Kick || n.lane == BK_KickThin) && (int) std::floor (n.beat / 4.0 + 0.01) == bar)
                    k[std::clamp ((int) std::lround (std::fmod (n.beat, 4.0)), 0, 3)] = n.lane == BK_Kick ? 2 : 1;
            for (int j = 0; j < 4; ++j) { got += (char) ('0' + k[j]); const char c = song.kickBeats[(size_t) (bar * 4 + j)]; want += song.kickMap[(size_t) bar] == 'k' ? (c >= '1' ? '1' : '0') : (c == '2' ? '2' : '0'); }
            got += ' '; want += ' ';
        }
        CHECK (got == want, "Tunnel Vision intro kicks as the track:\n    got  %s\n    want %s", got.c_str(), want.c_str());
        int vocalBars = 0;
        for (int bar = 0; bar < 16; ++bar) vocalBars += song.learned[(size_t) bar].vocal ? 1 : 0;
        int vL = -1;
        for (size_t i2 = 0; i2 < song.dropLanes.size(); ++i2) if (song.dropLanes[i2].role == Role::Vocal) vL = kNumBreakLanes + (int) i2;
        int vNotes = 0;
        for (auto& n : generateBox (song, 0)) vNotes += n.lane == vL;
        CHECK (vocalBars >= 14 && vNotes > 0, "Tunnel Vision: vocals through the intro (%d of 16 bars), the Vocal lane plays them", vocalBars);
        int dropVocal = 0;
        for (int bar = 16; bar < 50; ++bar) dropVocal += song.learned[(size_t) bar].vocal ? 1 : 0;
        CHECK (dropVocal <= 3, "Tunnel Vision: hardly any vocals found in the drops (%d of 34 bars)", dropVocal);
    }
    if (argc > 7)
    {
        // Crowd Operator (the AIFF, one bar later than the WAV): vocals in the intro, the pause at 32-33, the space before the drop at 40-41
        WavData w;
        CHECK (readWav (argv[7], w), "read Crowd Operator (AIFF)");
        auto a = analyseTrack (w.mono, w.sr);
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        auto v = [&] (int bar) { return song.learned[(size_t) bar - 1].vocal; };
        int intro = 0;
        for (int b2 = 2; b2 <= 9; ++b2) intro += v (b2);
        CHECK (intro >= 7 && v (32) && v (33) && v (40) && v (41), "Crowd Operator: vocals in the intro (%d of 8), at 32-33 and 40-41", intro);
        int dropVocal = 0, n = 0;
        for (int b2 = 42; b2 <= 56; ++b2) { dropVocal += v (b2); ++n; }
        CHECK (dropVocal <= 2, "Crowd Operator: no vocals found in the drop at 42-56 (%d)", dropVocal);
    }
    if (argc > 10)
    {
        // No Signal (Pat Öwnboss), 4 bars: the producer's answer key - Closed Hat on 1 and the &, an Open Hat stacked on the &.
        // Same band, same step: the & hat is 7 dB louder and rings on 30-50 ms after the attack, so both play there.
        WavData w;
        CHECK (readWav (argv[10], w), "read No Signal");
        auto a = analyseTrack (w.mono, w.sr);
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        int stackedBars = 0;
        for (auto& L : song.learned) stackedBars += L.stacked && L.openStep == 2;
        CHECK (std::abs (a.bpm - 127.0) < 1.0 && stackedBars >= 3, "No Signal: %.1f BPM, open hat stacked on the & in %d of %zu bars", a.bpm, stackedBars, song.learned.size());
        int oh = -1, ch = -1;
        for (size_t i = 0; i < song.dropLanes.size(); ++i) { if (song.dropLanes[i].role == Role::OpenHat) oh = (int) i; if (song.dropLanes[i].role == Role::ClosedHat) ch = (int) i; }
        const int bx = song.boxAtBar (1);
        auto hatCheck = [&] (const char* when)
        {
            int chBeat = 0, chAnd = 0, chElse = 0, ohAnd = 0, ohElse = 0;
            double vb = 0, va = 0;
            for (auto& n : generateBox (song, bx))
            {
                const double at = n.beat + song.boxes[(size_t) bx].start * 4.0;
                if (at < 0 || at >= 16.0) continue;
                const double f = at - std::floor (at + 1e-6);
                if (n.lane == ch) { if (f < 0.05) { ++chBeat; vb += n.vel; } else if (std::abs (f - 0.5) < 0.05) { ++chAnd; va += n.vel; } else ++chElse; }
                if (n.lane == oh) (std::abs (f - 0.5) < 0.05 ? ohAnd : ohElse)++;
            }
            CHECK (chBeat >= 14 && chAnd >= 14 && chElse == 0 && ohAnd >= 14 && ohElse == 0 && vb / std::max (1, chBeat) > va / std::max (1, chAnd),
                   "No Signal %s: Closed Hat on 1 (%d) and the & (%d), Open Hat on the & too (%d); the beat's closed hat louder (%.0f / %.0f)",
                   when, chBeat, chAnd, ohAnd, vb / std::max (1, chBeat), va / std::max (1, chAnd));
        };
        hatCheck ("as learned");
        grooveLockBox (song, bx);
        hatCheck ("with GROOVE LOCK");
    }
    if (argc > 9)
    {
        // Time for Acid (KI/KI): a noise swell before the first kick, the first sound half a beat off the beat; the intro's groove
        WavData w;
        CHECK (readWav (argv[9], w), "read Time for Acid");
        auto a = analyseTrack (w.mono, w.sr);
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        CHECK (std::abs (a.bpm - 146.0) < 0.5 && std::abs (song.firstKickSec - 0.86) < 0.03 && std::abs (song.firstSoundSec - 0.65) < 0.05,
               "Time for Acid: 146 BPM, first sound %.2f s, first kick %.2f s", song.firstSoundSec, song.firstKickSec);
        const double off = std::abs ((song.firstSoundSec - song.fileLeadSec) * song.bpm / 60.0 - std::round ((song.firstSoundSec - song.fileLeadSec) * song.bpm / 60.0));
        CHECK (off > 0.4, "the first sound is half a beat off the beat (the auto-warp warning): %.2f", off);
        const int ib = song.boxAtBar (0);
        int nz = -1;
        for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].role == Role::Noise) nz = (int) i;
        const auto iv = generateBox (song, ib);
        double nFrom = 99, nTo = -1;
        for (auto& n : iv) if (n.lane == kNumBreakLanes + nz) { nFrom = std::min (nFrom, n.beat); nTo = std::max (nTo, n.beat + n.len); }
        CHECK (nFrom < 0.1 && std::abs (nTo - 2.0) < 0.1, "the noise swell is on the Noise lane, into the first kick (beats %.2f-%.2f)", nFrom, nTo);
        // the producer's answer key (his FIX clip, bar 6): Kick Thin on 1, Open Hat on the e, Closed Hat on the & and the a.
        // The open hat is choked by the closed hat a 16th later and is 11 dB quieter, so only its body gives it away.
        auto grooveCheck = [&] (const std::vector<Note>& lv, const char* when)
        {
            int kOn = 0, kOff = 0, ohE = 0, ohOther = 0, chAnd = 0, chA = 0, chElse = 0;
            for (auto& n : lv)
            {
                const double at = n.beat + song.boxes[(size_t) ib].start * 4.0;
                if (at < 4.0 || at >= 32.0) continue;   // bars 2-8
                const double f = at - std::floor (at + 1e-6);
                if (n.lane == BK_KickThin || n.lane == BK_Kick || n.lane == BK_KickTop) (f < 0.05 ? kOn : kOff)++;
                if (n.lane == BK_OHat) (std::abs (f - 0.25) < 0.05 ? ohE : ohOther)++;
                if (n.lane == BK_CHat) { if (std::abs (f - 0.5) < 0.05) ++chAnd; else if (std::abs (f - 0.75) < 0.05) ++chA; else ++chElse; }
            }
            CHECK (kOn >= 28 && kOff == 0, "Time for Acid intro %s: Kick Thin on 1 (%d, %d off it)", when, kOn, kOff);
            CHECK (ohE >= 28 && ohOther == 0, "Time for Acid intro %s: Open Hat on the e (%d, %d elsewhere)", when, ohE, ohOther);
            CHECK (chAnd >= 28 && chA >= 28 && chElse == 0, "Time for Acid intro %s: Closed Hat on the & (%d) and the a (%d), nowhere else (%d)", when, chAnd, chA, chElse);
        };
        grooveCheck (generateBox (song, ib), "as learned");
        grooveLockBox (song, ib);
        grooveCheck (generateBox (song, ib), "with GROOVE LOCK");
    }
    if (argc > 8)
    {
        // The Age Of Love (Charlotte de Witte & Enrico Sangiuliano remix), intro + first drop: top kicks (the drop kick's
        // click and body, no low end) on every beat in bars 1-15, layered over the sub in the drop
        WavData w;
        CHECK (readWav (argv[8], w), "read The Age Of Love");
        auto a = analyseTrack (w.mono, w.sr);
        Song song;
        song.mode = Mode::File;
        songFromAnalysis (song, a);
        int tops = 0, gaps = 0;
        for (int k = 0; k < 15 * 4; ++k) tops += k < (int) song.topBeats.size() && song.topBeats[(size_t) k] == '1';
        for (int b2 = 0; b2 < 15; ++b2) gaps += song.learned[(size_t) b2].gap;
        CHECK (tops >= 56 && song.kickTopLayer && gaps <= 1, "The Age Of Love: top kicks on %d of 60 beats in bars 1-15 (no pauses: %d), the drop kick layered (%d)", tops, gaps, (int) song.kickTopLayer);
        const int ib = song.boxAtBar (0);
        const auto iv = generateBox (song, ib);
        int top = 0, kicks = 0, claps = 0;
        for (auto& n : iv)
        {
            const double at = n.beat + song.boxes[(size_t) ib].start * 4.0;
            if (at >= 15 * 4 - 1e-6) continue;
            top += n.lane == BK_KickTop; kicks += n.lane == BK_Kick || n.lane == BK_KickThin; claps += n.lane == BK_Clap;
        }
        CHECK (isBreak (song.boxes[(size_t) ib].type) && top >= 56 && kicks == 0 && claps == 0, "The Age Of Love intro: %d top kicks, %d other kicks, %d claps (their click isn't a clap)", top, kicks, claps);
        const int db = song.boxAtBar (20);
        int kt = -1;
        for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].role == Role::KickTop) kt = (int) i;
        int dk = 0, dt = 0;
        for (auto& n : generateBox (song, db)) { dk += n.lane >= 0 && n.lane < (int) song.dropLanes.size() && isKickRole (song.dropLanes[(size_t) n.lane].role); dt += n.lane == kt; }
        CHECK (isDropType (song.boxes[(size_t) db].type) && song.boxes[(size_t) db].geti ("kickTop") == 1 && dk > 0 && dt == dk, "The Age Of Love drop: Kick Top layered on every kick (%d of %d)", dt, dk);
        // the bass: three layers from the producer's MIDI (Tools/answers), bars 1-22 (intro and the start of the drop)
        {
            std::string dir = __FILE__;
            dir = dir.substr (0, dir.find_last_of ("/\\") + 1) + "answers/";
            auto key = [&] (const char* name)
            {
                std::vector<std::array<double, 2>> v;
                std::ifstream in (dir + "age_of_love_bass_" + name + ".txt");
                std::string line;
                while (std::getline (in, line))
                {
                    if (line.empty() || line[0] == '#') continue;
                    std::istringstream ls (line);
                    double st2, ln, nt, vl;
                    if (ls >> st2 >> ln >> nt >> vl) v.push_back ({ st2, vl });
                }
                return v;
            };
            // the plugin's notes on a bass layer, song beats, in bars 1-22
            auto mine = [&] (Role r)
            {
                std::vector<std::array<double, 2>> v;
                int d = -1;
                for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].role == r) d = (int) i;
                for (int bi = 0; bi < (int) song.boxes.size(); ++bi)
                {
                    const Box& bx = song.boxes[(size_t) bi];
                    if (bx.start >= 22) break;
                    const int lane = isDropType (bx.type) ? d : kNumBreakLanes + d;
                    for (auto& n : generateBox (song, bi))
                        if (n.lane == lane) { const double at = n.beat + bx.start * 4.0; if (at < 22 * 4 - 1e-6) v.push_back ({ at, (double) n.vel }); }
                }
                return v;
            };
            const char* names[3] = { "full", "wide", "punchy" };
            const Role roles[3] = { Role::Bass, Role::MidBass, Role::BassPunchy };
            for (int k = 0; k < 3; ++k)
            {
                const auto kk = key (names[k]);
                const auto mm = mine (roles[k]);
                int hit = 0;
                std::vector<bool> used (mm.size(), false);
                for (auto& x : kk)
                    for (size_t j = 0; j < mm.size(); ++j) if (! used[j] && std::abs (mm[j][0] - x[0]) < 0.03) { used[j] = true; ++hit; break; }
                const int extra = (int) std::count (used.begin(), used.end(), false);
                std::printf ("  answer key bass %-7s %3d of %3d hits (%3.0f%%), %d extra\n", names[k], hit, (int) kk.size(), kk.empty() ? 0.0 : 100.0 * hit / kk.size(), extra);
                // Punchy's beat hits from bar 11 sit under the kick, where the mix can't show them: 70 % for it
                CHECK (! kk.empty() && hit >= (k == 2 ? 0.7 : 0.9) * kk.size() && extra <= 8, "The Age Of Love, Bass %s: %d of %zu hits, %d extra", names[k], hit, kk.size(), extra);
            }
            // Wide: the beat softer than the e, & and a
            const auto wm = mine (Role::MidBass);
            double vb = 0, vo = 0; int nb2 = 0, no = 0;
            for (auto& x : wm) { const bool beat = std::abs (x[0] - std::round (x[0])) < 0.01; if (beat) { vb += x[1]; ++nb2; } else { vo += x[1]; ++no; } }
            CHECK (nb2 > 0 && no > 0 && vb / nb2 < vo / no - 10, "Bass Wide: the beat softer (%.0f vs %.0f)", nb2 ? vb / nb2 : 0, no ? vo / no : 0);
            // in the track's key (F minor): every bass note on the key's root
            int d = -1;
            for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].role == Role::Bass) d = (int) i;
            bool onKey = true;
            for (auto& n : generateBox (song, db)) if (n.lane == d) onKey = onKey && (n.note % 12) == song.key;
            CHECK (onKey && song.key == 5, "the bass plays the track's key root (%s)", keyName (song.key, song.scale).c_str());
            const int ibx = song.boxAtBar (0);
            int inIntro = 0;
            for (auto& dl : song.dropLanes) if (isBassRole (dl.role)) inIntro += song.boxes[(size_t) ibx].include.count (1000 + dl.uid) > 0;
            CHECK (inIntro == 3, "the three bass layers are IN in the intro (bass heard there)");
        }
        // lane cards: stock devices with settings, and what was learned from this track
        {
            const std::string top = laneCard (song, db, kt);
            int bass = -1;
            for (size_t i = 0; i < song.dropLanes.size(); ++i) if (song.dropLanes[i].role == Role::Bass) bass = (int) i;
            const std::string bc = laneCard (song, db, bass), ic = laneCard (song, ib, BK_KickTop);
            CHECK (top.find ("EQ Eight") != std::string::npos && top.find ("130 Hz") != std::string::npos && top.find ("layered") != std::string::npos, "Kick Top card: EQ Eight high-pass at 130 Hz, learned: layered on the drop kicks");
            CHECK (bc.find ("sidechain from the kick") != std::string::npos && bc.find (keyName (song.key, song.scale)) != std::string::npos, "Bass card: sidechain from the kick, in the track's key (%s)", keyName (song.key, song.scale).c_str());
            CHECK (! song.filterOpens.empty() && song.filterOpens[0].first == 0 && song.filterOpens[0].second == 14 && ic.find ("open up at bar 15") != std::string::npos,
                   "The Age Of Love: the low-passed intro opens at bar 15 (on the card: Auto Filter)");
            int n = 0;
            for (int l = 0; l < (int) song.dropLanes.size(); ++l) n += ! laneCard (song, db, l).empty();
            for (int l = 0; l < numBreakRows (song); ++l) n += ! laneCard (song, ib, l).empty();
            CHECK (n == (int) song.dropLanes.size() + numBreakRows (song), "every lane has a card (%d)", n);
        }
        // confident or nothing: Restricted's 40-bar breakdown keeps no uncertain claps or toms (a faint dot says they were heard)
        {
            WavData w2;
            if (readWav (argv[1], w2))
            {
                auto a2 = analyseTrack (w2.mono, w2.sr);
                Song r;
                r.mode = Mode::File;
                songFromAnalysis (r, a2);
                const int fb = r.boxAtBar (60);
                int claps = 0, toms = 0;
                for (auto& h : r.learnedHits)
                    if (h.beat >= r.boxes[(size_t) fb].start * 4.0 && h.beat < (r.boxes[(size_t) fb].start + r.boxes[(size_t) fb].len) * 4.0) { claps += h.part == Song::HitClap; toms += h.part == Song::HitTom; }
                CHECK (claps == 0 && toms == 0 && laneHeardUnsure (r, fb, BK_Toms), "Restricted 57-96: no uncertain claps (%d) or toms (%d); the toms lane shows 'heard, not sure'", claps, toms);
            }
        }
        // the earlier tracks have no top kicks (their results stay as they were)
        for (int t : { 1, 6, 7 })
        {
            WavData w2;
            if (! readWav (argv[t], w2)) continue;
            auto a2 = analyseTrack (w2.mono, w2.sr);
            int n2 = 0;
            for (bool x : a2.topKick) n2 += x;
            CHECK (n2 == 0 && ! a2.kickTopLayer, "%s: no top kicks (%d)", t == 1 ? "Restricted" : t == 6 ? "Tunnel Vision" : "Crowd Operator", n2);
        }
    }
    {
        // Vocal Chop: right above Vocal, an empty lane for now (drops, breakdowns, mix check)
        Song s;
        s.mode = Mode::Scratch;
        applyTemplate (s, "Hard techno track");
        int vc = -1, vo = -1;
        for (size_t i = 0; i < s.dropLanes.size(); ++i) { if (s.dropLanes[i].role == Role::VocalChop) vc = (int) i; if (s.dropLanes[i].role == Role::Vocal) vo = (int) i; }
        CHECK (vc >= 0 && vo == vc + 1 && s.dropLanes[(size_t) vc].name == "Vocal Chop", "Vocal Chop sits right above Vocal (%d, %d)", vc, vo);
        int notes = 0;
        for (size_t i = 0; i < s.boxes.size(); ++i)
        {
            auto& b = s.boxes[i];
            b.include.insert (s.dropLanes[(size_t) vc].uid);
            b.include.insert (1000 + s.dropLanes[(size_t) vc].uid);
            for (auto& n : generateBox (s, (int) i)) notes += n.lane == vc || n.lane == kNumBreakLanes + vc;
        }
        CHECK (notes == 0 && isExtraBreakLane (s, kNumBreakLanes + vc), "Vocal Chop stays empty everywhere, even ticked IN (%d notes)", notes);
    }
    std::printf ("Velocity shapes, GROOVE LOCK, Noise\n");
    {
        Song s;
        s.mode = Mode::Scratch;
        applyTemplate (s, "Hard techno track");
        int di = -1;
        for (size_t i = 0; i < s.boxes.size(); ++i) if (s.boxes[i].type == BoxType::Drop && s.boxes[i].len >= 16) { di = (int) i; break; }
        int ch = -1, noise = -1;
        for (size_t i = 0; i < s.dropLanes.size(); ++i) { if (s.dropLanes[i].role == Role::ClosedHat) ch = (int) i; if (s.dropLanes[i].role == Role::Noise) noise = (int) i; }
        CHECK (noise == (int) s.dropLanes.size() - 1 && s.leadInBeats == 2.0 && s.tailBeats == 2.0, "Noise is the last lane; from scratch a 1/2-bar lead-in and tail");
        auto vels = [&] () { std::vector<std::pair<double, int>> v; for (auto& n : generateBox (s, di)) if (n.lane == ch) v.push_back ({ n.beat, n.vel }); std::sort (v.begin(), v.end()); return v; };
        const auto base = vels();
        auto& ls = editLaneSet (s, di, ch);
        ls.velShape = 1;
        auto flat = vels();
        bool allSame = ! flat.empty();
        for (auto& x : flat) allSame = allSame && x.second == flat.front().second;
        CHECK (allSame && flat.size() == base.size(), "Flat: every hit at one velocity (%d)", flat.empty() ? 0 : flat.front().second);
        ls.velShape = 2; ls.velRate = 2; ls.velDepth = 50; ls.velWave = 0; ls.velHum = 0; ls.velPhase = 0;
        auto wavy = vels();
        // sine over a bar: the start of each bar quietest, the middle loudest
        double lo = 0, hi = 0; int nl = 0, nh = 0;
        for (size_t i = 0; i < wavy.size() && i < base.size(); ++i)
        {
            const double ph = std::fmod (wavy[i].first + s.boxes[(size_t) di].start * 4.0, 4.0);
            const double ratio = (double) wavy[i].second / std::max (1, base[i].second);
            if (ph < 0.6) { lo += ratio; ++nl; } else if (ph > 1.6 && ph < 2.4) { hi += ratio; ++nh; }
        }
        CHECK (nl > 0 && nh > 0 && hi / nh > 0.9 && lo / nl < 0.7, "Wavy (1 bar, sine, 50 %%): %.2f at the bar's start, %.2f in its middle", nl ? lo / nl : 0, nh ? hi / nh : 0);
        ls.velShape = 3; ls.velDepth = 60;
        auto ramp = vels();
        double first = 0, last = 0; int nf = 0, nla = 0;
        for (size_t i = 0; i < ramp.size() && i < base.size(); ++i) { const double r = (double) ramp[i].second / std::max (1, base[i].second); if (ramp[i].first < 8) { first += r; ++nf; } else if (ramp[i].first >= s.boxes[(size_t) di].len * 4.0 - 8) { last += r; ++nla; } }
        CHECK (nf && nla && last / nla > first / nf + 0.3, "Ramp Up: %.2f at the start, %.2f at the end", nf ? first / nf : 0, nla ? last / nla : 0);
        ls.velShape = 6; ls.altSoft = 50; ls.altEvery = 0; ls.altSoftFirst = false;
        auto alt = vels();
        int ok = 0;
        for (size_t i = 0; i + 1 < alt.size() && i + 1 < base.size(); i += 2) ok += (double) alt[i + 1].second / std::max (1, base[i + 1].second) < 0.6 && (double) alt[i].second / std::max (1, base[i].second) > 0.9;
        CHECK (ok >= (int) alt.size() / 2 - 2, "Alternate every hit: loud, soft, loud, soft (%d of %zu pairs)", ok, alt.size() / 2);
        ls.velShape = 5; ls.accent = accentPresets()[2].second;   // Chiggity: the & loud, the e soft
        auto acc = vels();
        double e = 0, a = 0; int ne = 0, na = 0;
        for (size_t i = 0; i < acc.size() && i < base.size(); ++i)
        {
            const int st = (int) std::lround ((acc[i].first + s.boxes[(size_t) di].start * 4.0) * 4.0) % 4;
            const double r = (double) acc[i].second / std::max (1, base[i].second);
            if (st == 1) { e += r; ++ne; } else if (st == 2) { a += r; ++na; }
        }
        CHECK (ne && na && a / na > e / ne + 0.3, "Accent Pattern (Chiggity): the & %.2f, the e %.2f", na ? a / na : 0, ne ? e / ne : 0);
        ls.velShape = 0;
        CHECK (vels() == base, "Humanised (the default): the notes as generated");
        {
            // learned "open hat on the e, closed hat on the & and the a" in a drop
            Song s3 = s;
            s3.boxes[(size_t) di].set ("ohStep", 1);
            s3.boxes[(size_t) di].set ("hatStd", 2);
            int oh3 = -1;
            for (size_t i = 0; i < s3.dropLanes.size(); ++i) if (s3.dropLanes[i].role == Role::OpenHat) oh3 = (int) i;
            s3.boxes[(size_t) di].include.insert (s3.dropLanes[(size_t) oh3].uid);
            s3.boxes[(size_t) di].laneSets[s3.dropLanes[(size_t) oh3].uid].rate = 2;
            int ohE = 0, ohX = 0, chAnd = 0, chA = 0, chE = 0;
            for (auto& n : generateBox (s3, di))
            {
                const double f = n.beat - std::floor (n.beat + 1e-6);
                if (n.lane == oh3) (std::abs (f - 0.25) < 0.05 ? ohE : ohX)++;
                if (n.lane == ch) { chAnd += std::abs (f - 0.5) < 0.05; chA += std::abs (f - 0.75) < 0.05; chE += std::abs (f - 0.25) < 0.05; }
            }
            CHECK (ohE > 20 && ohX == 0 && chAnd > 20 && chA > 20 && chE == 0, "learned drop groove: open hat on the e (%d, %d elsewhere), closed hat on the & (%d) and the a (%d), none on the e (%d)", ohE, ohX, chAnd, chA, chE);
        }
        // GROOVE LOCK on a scratch drop: every lane one groove per 8-bar section, fills kept, undo
        const auto before = generateBox (s, di);
        const int c = grooveLockBox (s, di);
        const auto after = generateBox (s, di);
        bool oneGroove = true;
        for (int lane = 0; lane < (int) s.dropLanes.size(); ++lane)
        {
            const Role r = s.dropLanes[(size_t) lane].role;
            if (isKickRole (r) || isBassRole (r) || r == Role::Riser || r == Role::Crash || r == Role::Impact || r == Role::RevCrash || r == Role::Downlifter || r == Role::Noise || r == Role::Acid || r == Role::ScreechRiser) continue;
            for (int sec = 0; sec * 8 < s.boxes[(size_t) di].len; ++sec)
            {
                std::set<std::set<int>> pats;
                for (int bar = sec * 8; bar < std::min (s.boxes[(size_t) di].len, sec * 8 + 8); ++bar)
                {
                    if (bar % 4 == 3 || bar == s.boxes[(size_t) di].len - 1) continue;
                    std::set<int> st;
                    // binned like the generator does (a hit nudged a hair early still belongs to its step)
                    for (auto& n : after) if (n.lane == lane && n.beat >= bar * 4.0 - 0.125 && n.beat < bar * 4.0 + 4.0 - 0.125) st.insert ((int) std::lround ((n.beat - bar * 4.0) * 4.0));
                    if (! st.empty()) pats.insert (st);
                }
                oneGroove = oneGroove && pats.size() <= 1;
            }
        }
        int chOnOh = 0;
        int oh = -1;
        for (size_t i = 0; i < s.dropLanes.size(); ++i) if (s.dropLanes[i].role == Role::OpenHat) oh = (int) i;
        for (auto& n : after) if (n.lane == ch) for (auto& m : after) chOnOh += m.lane == oh && std::abs (m.beat - n.beat) < 0.02;
        CHECK (s.boxes[(size_t) di].lockOn && oneGroove && chOnOh == 0, "GROOVE LOCK on a drop: one groove per lane per 8-bar section, no closed hat on the open hat (%d changes)", c);
        undoGrooveLock (s, di);
        CHECK (generateBox (s, di).size() == before.size() && ! s.boxes[(size_t) di].lockOn, "UNDO LOCK");
        // REPAIR and GROOVE LOCK together: each keeps its own undo
        repairBox (s, di); grooveLockBox (s, di);
        undoGrooveLock (s, di);
        CHECK (s.boxes[(size_t) di].repMode == 1 && ! s.boxes[(size_t) di].lockOn, "REPAIR stays when GROOVE LOCK is undone");
        undoRepair (s, di);
    }
    std::printf ("REPAIR\n");
    {
        Song s;
        s.mode = Mode::Scratch;
        applyTemplate (s, "Hard techno track");
        int di = -1, fi = -1;
        for (size_t i = 0; i < s.boxes.size(); ++i)
        {
            if (di < 0 && s.boxes[i].type == BoxType::Drop && s.boxes[i].len >= 16) di = (int) i;
            if (fi < 0 && s.boxes[i].type == BoxType::Full) fi = (int) i;
        }
        for (int bi : { di, fi })
        {
            if (bi < 0) continue;
            const auto before = generateBox (s, bi);
            const int c = repairBox (s, bi);
            const auto after = generateBox (s, bi);
            const Box& b = s.boxes[(size_t) bi];
            // the phrase-end bars (every 4th, the last) keep their fills
            bool fillsKept = true;
            for (auto& x : b.repAdd) { const int bar = (int) std::floor (x.beat / 4.0 + 1.0 / 64.0); fillsKept = fillsKept && bar % 4 != 3 && bar != b.len - 1; }
            for (auto& x : b.repDel) { const int bar = (int) std::floor (x.beat / 4.0 + 1.0 / 64.0); fillsKept = fillsKept && bar % 4 != 3 && bar != b.len - 1; }
            CHECK ((b.repMode == 1 && (int) after.size() == (int) before.size() + (int) b.repAdd.size() - (int) b.repDel.size()) || c == 0, "%s: REPAIR adds %zu, takes out %zu", typeId (b.type), b.repAdd.size(), b.repDel.size());
            CHECK (fillsKept, "%s: REPAIR leaves the phrase-end fills alone", typeId (b.type));
            // a muted lane isn't touched, and repairs on it don't come back
            int ch = -1;
            for (size_t i = 0; i < s.dropLanes.size(); ++i) if (s.dropLanes[i].role == Role::ClosedHat) ch = (int) i;
            const int lane = isDropType (b.type) ? ch : BK_CHat;
            setLaneMuted (s, bi, lane, true);
            CHECK (countLane (generateBox (s, bi), lane) == 0, "%s: a muted lane stays silent after REPAIR", typeId (b.type));
            setLaneMuted (s, bi, lane, false);
            undoRepair (s, bi);
            CHECK (generateBox (s, bi).size() == before.size(), "%s: UNDO REPAIR", typeId (b.type));
        }
    }
    std::printf ("Your own patterns\n");
    {
        auto mk = [] (std::vector<std::tuple<double, int, int>> hits)
        {
            std::vector<Note> v;
            for (auto& h : hits) { Note n; n.beat = std::get<0> (h); n.note = std::get<1> (h); n.vel = std::get<2> (h); n.len = 0.25; v.push_back (n); }
            return v;
        };
        // open hats on the off-beats, all at 100: 1 bar, not humanised yet
        auto ohNotes = mk ({ { 0.5, 46, 100 }, { 1.5, 46, 100 }, { 2.5, 46, 100 }, { 3.5, 46, 100 } });
        auto oh = makeUserPattern ("my open hat", ohNotes, 4.0);
        CHECK (oh.bars == 1 && oh.notes.size() == 4 && oh.humanise == 1, "1-bar pattern, all at one velocity: humanise Velocity by default (%d bars, hum %d)", oh.bars, oh.humanise);
        auto varied = makeUserPattern ("v", mk ({ { 0, 36, 120 }, { 1, 36, 96 }, { 2, 36, 110 }, { 3, 36, 90 } }), 0);
        CHECK (varied.humanise == 0, "varied velocities: humanise Off by default");
        auto offGrid = makeUserPattern ("g", mk ({ { 0.03, 36, 100 }, { 1, 36, 100 } }), 0);
        CHECK (offGrid.humanise == 0, "notes off the grid: humanise Off by default");
        auto four = makeUserPattern ("4bar", mk ({ { 32.0, 40, 100 }, { 44.5, 43, 100 } }), 48.0);
        CHECK (four.bars == 4 && four.notes.front().beat < 1e-9 && std::abs (four.notes.back().beat - 12.5) < 1e-9, "a clip from later in the song starts at its first bar, 4 bars (%d)", four.bars);
        CHECK (makeUserPattern ("x", mk ({ { 0, 36, 100 }, { 5, 36, 100 } }), 0).bars == 2 && makeUserPattern ("x", mk ({ { 0, 36, 100 }, { 9, 36, 100 } }), 0).bars == 4, "6- and 10-beat patterns loop as 2 and 4 bars");

        Song s;
        s.mode = Mode::Scratch;
        applyTemplate (s, "Hard techno track");
        auto laneOfRole = [&] (Role r) { for (size_t i = 0; i < s.dropLanes.size(); ++i) if (s.dropLanes[i].role == r) return (int) i; return -1; };
        int di = -1;
        for (size_t i = 0; i < s.boxes.size(); ++i) if (s.boxes[i].type == BoxType::Drop && s.boxes[i].len >= 16) { di = (int) i; break; }
        const int ohL = laneOfRole (Role::OpenHat), snL = laneOfRole (Role::Snare), bassL = laneOfRole (Role::Bass), chL = laneOfRole (Role::ClosedHat);
        Box& d = s.boxes[(size_t) di];
        d.set ("humanize", 0);
        editLaneSet (s, di, ohL).entry = 9;   // the open hat comes in at bar 9
        const auto gen = generateBox (s, di);
        const int pi = addUserPattern (s, oh);
        CHECK (addUserPattern (s, oh) == pi && s.patterns.size() == 1, "the same pattern loaded twice is kept once");
        CHECK (setUserPattern (s, di, ohL, pi, 0) == 1 && userPatternFor (s, di, ohL) == pi, "pattern on the open hat in this box");
        const auto with = generateBox (s, di);
        std::set<int> genBars, patBars;
        for (auto& n : gen) if (n.lane == ohL) genBars.insert ((int) std::floor (n.beat / 4.0 + 0.01));
        bool exact = true;
        for (auto& n : with)
            if (n.lane == ohL)
            {
                patBars.insert ((int) std::floor (n.beat / 4.0 + 0.01));
                const double f = n.beat - std::floor (n.beat);
                exact = exact && std::abs (f - 0.5) < 1e-6 && n.vel == 100;
            }
        CHECK (! genBars.empty() && patBars == genBars && genBars.size() < (size_t) d.len, "your open hat plays in exactly the %zu bars the engine's did (of %d), not the others", genBars.size(), d.len);
        CHECK (exact, "humanise knob at 0: your pattern exactly as written");
        bool othersSame = true;
        { std::vector<Note> a, b2; for (auto& n : gen) if (n.lane != ohL && n.lane != chL) a.push_back (n); for (auto& n : with) if (n.lane != ohL && n.lane != chL) b2.push_back (n);
          othersSame = a.size() == b2.size(); }
        CHECK (othersSame, "the other lanes stay as they were");

        // fills stay: snare pattern in a drop with fills at full
        d.set ("fills", 100);
        const auto genF = generateBox (s, di);
        const int sp = addUserPattern (s, makeUserPattern ("snare", mk ({ { 1, 38, 100 }, { 3, 38, 100 } }), 4.0));
        setUserPattern (s, di, snL, sp, 0);
        d.include.insert (s.dropLanes[(size_t) snL].uid);
        const auto withF = generateBox (s, di);
        int fillNotes = 0, kept = 0;
        for (auto& n : genF)
        {
            if (n.lane != snL) continue;
            const int bar = (int) std::floor (n.beat / 4.0 + 0.01);
            const double inBar = n.beat - bar * 4.0;
            if (bar % 8 == 7 && inBar >= 2.0 - 1e-6 && std::abs (inBar - std::round (inBar)) > 1e-6)
            {
                ++fillNotes;
                for (auto& m : withF) if (m.lane == snL && std::abs (m.beat - n.beat) < 1e-6) { ++kept; break; }
            }
        }
        CHECK (fillNotes > 0 && kept == fillNotes, "the engine's snare fills stay (%d of %d fill hits kept)", kept, fillNotes);
        d.include.erase (s.dropLanes[(size_t) snL].uid);
        setUserPattern (s, di, snL, -1, 0);
        d.set ("fills", 50);

        // partly played bars: comes in during beat 3 of bar 2, stops after beat 2 of bar 5
        {
            std::vector<Note> v;
            for (double b = 4.0 + 2.25; b < 4.0 * 4 + 1.0; b += 0.5) { Note n; n.lane = ohL; n.beat = b; n.len = 0.25; n.vel = 90; n.note = 46; v.push_back (n); }
            auto out = applyUserPatternTo (v, s, di, ohL, pi);
            std::vector<double> at;
            for (auto& n : out) if (n.lane == ohL) at.push_back (n.beat);
            const std::vector<double> want { 6.5, 7.5, 8.5, 9.5, 10.5, 11.5, 12.5, 13.5, 14.5, 15.5, 16.5 };
            CHECK (at == want, "a bar it comes into halfway and a bar it leaves early play your pattern only there (%zu hits)", at.size());
        }
        // key lanes: written in C, played in the song's key
        {
            s.key = 7; applyKey (s);
            const int bp = addUserPattern (s, makeUserPattern ("bass", mk ({ { 0.5, 36, 100 }, { 1.5, 43, 100 }, { 2.5, 39, 100 } }), 4.0));
            std::vector<Note> v;
            for (int b = 0; b < 4; ++b) { Note n; n.lane = bassL; n.beat = b + 0.5; n.vel = 100; n.note = s.dropLanes[(size_t) bassL].note; v.push_back (n); }
            auto out = applyUserPatternTo (v, s, di, bassL, bp);
            const int root = s.dropLanes[(size_t) bassL].note;
            std::vector<int> notes;
            for (auto& n : out) if (n.lane == bassL) notes.push_back (n.note - root);
            CHECK (root % 12 == 7 && notes == std::vector<int> ({ 0, 7, 3 }), "bass pattern written in C plays from G, same intervals (root %d)", root);
        }
        // humanise: velocity follows the knob; timing only when asked
        {
            d.set ("humanize", 60);
            const int hp = addUserPattern (s, makeUserPattern ("hats16", [] { std::vector<Note> v; for (int i = 0; i < 16; ++i) { Note n; n.beat = i * 0.25; n.note = 42; n.vel = 100; n.len = 0.25; v.push_back (n); } return v; }(), 4.0));
            setUserPattern (s, di, chL, hp, 0);
            auto v1 = generateBox (s, di);
            double on = 0, off = 0; int non = 0, noff = 0; bool grid = true;
            for (auto& n : v1) if (n.lane == chL)
            {
                const double f = n.beat * 4.0;
                grid = grid && std::abs (f - std::round (f)) < 1e-6;
                if (std::abs (n.beat - std::round (n.beat)) < 1e-6) { on += n.vel; ++non; } else { off += n.vel; ++noff; }
            }
            CHECK (non > 0 && noff > 0 && on / non > off / noff + 10 && grid, "Velocity: accents on the beat (%.0f vs %.0f), timing on the grid", non ? on / non : 0, noff ? off / noff : 0);
            s.patterns[(size_t) hp].humanise = 2;
            auto v2 = generateBox (s, di);
            int offGridN = 0;
            for (auto& n : v2) if (n.lane == chL && std::abs (n.beat * 4.0 - std::round (n.beat * 4.0)) > 1e-4) ++offGridN;
            CHECK (offGridN > 0, "Velocity + Timing: small timing shifts (%d hits moved)", offGridN);
            s.patterns[(size_t) hp].humanise = 0;
            auto v3 = generateBox (s, di);
            bool asWritten = true;
            for (auto& n : v3) if (n.lane == chL) asWritten = asWritten && n.vel == 100;
            CHECK (asWritten, "Off: velocities as written even with the Humanise knob up");
            setUserPattern (s, di, chL, -1, 0);
            d.set ("humanize", 0);
        }
        // where it applies
        {
            int drops = 0, breaks = 0;
            for (auto& b : s.boxes) { drops += isDropType (b.type) && b.type != BoxType::MixCheck; breaks += isBreak (b.type); }
            const int n1 = setUserPattern (s, di, ohL, pi, 1);
            CHECK (n1 == drops, "All drops: every drop-type box but the mix check (%d of %d)", n1, drops);
            CHECK (setUserPattern (s, di, ohL, pi, 2) == 0, "the open hat isn't a breakdown IN lane: All breakdowns changes nothing");
            const int stL = laneOfRole (Role::Stab);
            const int n3 = setUserPattern (s, di, stL, pi, 3);
            CHECK (n3 == drops + breaks, "Screech Stab: drops and breakdowns (%d of %d)", n3, drops + breaks);
            int bi = -1;
            for (size_t i = 0; i < s.boxes.size(); ++i) if (isBreak (s.boxes[i].type)) { bi = (int) i; break; }
            CHECK (userPatternFor (s, bi, kNumBreakLanes + stL) >= 0 && ! userPatternAllowed (s, bi, BK_Snare) && userPatternAllowed (s, bi, kNumBreakLanes + stL), "breakdowns: IN lanes only, not the engine's own (Snare)");
            CHECK (setUserPattern (s, di, ohL, -1, 1) == drops, "back to generated in every drop");
            // a breakdown with the stab IN plays your pattern where the stab plays
            s.boxes[(size_t) bi].include.insert (1000 + s.dropLanes[(size_t) stL].uid);
            setUserPattern (s, bi, kNumBreakLanes + stL, pi, 0);
            auto bv = generateBox (s, bi);
            bool allOff = true; int cnt = 0;
            for (auto& n : bv) if (n.lane == kNumBreakLanes + stL) { ++cnt; const double f = n.beat - std::floor (n.beat); allOff = allOff && std::abs (f - 0.5) < 0.02; }
            CHECK (allOff, "breakdown IN lane plays your pattern (%d hits)", cnt);
        }
        // mutes and locks still win
        {
            setUserPattern (s, di, ohL, pi, 0);
            setLaneMuted (s, di, ohL, true);
            CHECK (countLane (generateBox (s, di), ohL) == 0, "M still mutes a lane with your pattern");
            setLaneMuted (s, di, ohL, false);
        }
    }
    {
        // key detection: synthetic hard techno loops in all 24 keys (kick, off-beat bass on the root, a chord stab)
        const double sr = 44100;
        int right = 0;
        for (int root = 0; root < 12; ++root)
            for (int sc = 0; sc < 2; ++sc)
            {
                std::vector<float> m ((size_t) (sr * 20));
                const double beat = 60.0 / 160, rootHz = 440 * std::pow (2.0, (root + 36 - 69) / 12.0);
                for (size_t i2 = 0; i2 < m.size(); ++i2)
                {
                    const double t = i2 / sr, bp = std::fmod (t, beat);
                    double y = 0.9 * std::sin (2 * M_PI * (50 + 120 * std::exp (-bp * 30)) * bp) * std::exp (-bp * 7);
                    const double op = std::fmod (t + beat * 0.5, beat);
                    if (op < 0.15) y += 0.5 * std::sin (2 * M_PI * rootHz * op) * std::min (1.0, op / 0.01);
                    const double bar = std::fmod (t, beat * 4);
                    if (bar > beat * 1.5 && bar < beat * 1.5 + 0.2)
                        for (int iv : { 0, sc ? 4 : 3, 7 }) y += 0.12 * std::sin (2 * M_PI * rootHz * 4 * std::pow (2.0, iv / 12.0) * (bar - beat * 1.5));
                    m[i2] = (float) (0.5 * y);
                }
                int k = -1, s2 = 0;
                detectKey (m, sr, { { 0.0, 20.0 } }, k, s2);
                right += k == root && s2 == sc;
            }
        CHECK (right == 24, "key detection: %d of 24 synthetic keys right", right);
    }
    std::printf ("%d checks, %s\n", checks, fails == 0 ? "ALL PASSED" : (std::to_string (fails) + " FAILED").c_str());
    return fails == 0 ? 0 : 1;
}
