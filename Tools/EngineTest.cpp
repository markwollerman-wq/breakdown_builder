// Engine tests for Breakdown Builder (no JUCE).
// g++ -O2 -std=c++17 -ISource -ITools Tools/EngineTest.cpp Source/Model.cpp Source/Analyzer.cpp Source/Generator.cpp Source/Synth.cpp -o EngineTest
// ./EngineTest [full_track.wav] [8bar_clip.wav] [40bar_clip.wav]   (the WAVs are optional)
#include "Analyzer.h"
#include "Generator.h"
#include "Synth.h"
#include "WavIO.h"
#include <cstdio>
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
    for (auto& n : wholeSongDrops (song)) place (snd.get (song.dropLanes[(size_t) n.lane].role), n.beat, n.vel, n.note, song.dropLanes[(size_t) n.lane].note);
    for (auto& n : wholeSongBreaks (song))
    {
        const Role r = breakLaneRole (n.lane);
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
        // follow mode never writes kicks over your own fake drops
        auto fn = generateBox (song, f40);
        bool kickOnReturn = false;
        for (auto& n : fn)
        {
            const int bar = song.boxes[(size_t) f40].start + (int) (n.beat / 4.0);
            if ((n.lane == BK_Kick || n.lane == BK_KickThin) && bar < (int) song.kickMap.size() && (song.kickMap[(size_t) bar] == 'K' || song.kickMap[(size_t) bar] == 'k')) kickOnReturn = true;
        }
        CHECK (! kickOnReturn, "follow mode leaves your kick returns alone");
        CHECK (song.boxes.back().type == BoxType::MixCheck && song.boxes.back().start == 148 && song.boxes.back().len == 8 && song.bars == 156,
               "mix check: 8 bars past the end of the track (bars 149-156)");
        CHECK (generateBox (song, (int) song.boxes.size() - 2).empty() && song.boxes[song.boxes.size() - 2].type == BoxType::Outro, "learned outro is ignored");
        {
            // the mix check writes every enabled drop lane, the kick too, in every bar where its groove plays
            const int mc = (int) song.boxes.size() - 1;
            const auto v = generateBox (song, mc);
            std::set<int> lanes;
            for (auto& n : v) lanes.insert (n.lane);
            int enabled = 0;
            for (auto& l : song.dropLanes) enabled += l.enabled;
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
            const int h16 = (int) onlyLane (main, hatLane).size();
            md.set ("hatStd", 1);
            const int h8 = (int) onlyLane (main, hatLane).size();
            CHECK (h16 == md.len * 16 && h8 == md.len * 4, "closed hat standard switch: 16ths %d, off-beat 8ths %d", h16, h8);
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
                CHECK (order[0] == BK_Kick && order[1] == BK_KickThin && hcRow == 2 && extras > 8, "breakdown rows: kick, kick thin, Hardcore Stabs, ... (%zu rows, %d extra)", order.size(), extras);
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
            for (auto& l : defaultDropLanes()) if ((! isKickRole (l.role) && ! isBassRole (l.role) && l.role != Role::HardcoreStab) || l.role == Role::Kick) old.push_back (l);
            old[0].name = "Kick";
            ensureKickLanes (old);
            CHECK (old.size() == defaultDropLanes().size() && old[0].name == "Kick Primary" && old[1].role == Role::KickSecondary && old[3].role == Role::KickRolling
                   && old[4].role == Role::HardcoreStab && old[5].role == Role::Bass && old[6].role == Role::MidBass && old[5].note == 36 && old[6].note == 48,
                   "v1.2 lane lists get the kick, Hardcore Stabs and bass lanes");
            // a v1.3.0 list (kicks, no bass) gets the bass lanes right under the kicks
            std::vector<DropLane> v130;
            for (auto& l : defaultDropLanes()) if (! isBassRole (l.role) && l.role != Role::HardcoreStab) v130.push_back (l);
            ensureKickLanes (v130);
            CHECK (v130.size() == defaultDropLanes().size() && v130[4].role == Role::HardcoreStab && v130[5].role == Role::Bass && v130[6].role == Role::MidBass && v130[7].role == Role::ClosedHat,
                   "v1.3.0 lane lists get Hardcore Stabs, Bass and Mid Bass under the kicks");
            std::vector<DropLane> v131;
            for (auto& l : defaultDropLanes()) if (l.role != Role::HardcoreStab) v131.push_back (l);
            ensureKickLanes (v131);
            CHECK (v131[4].role == Role::HardcoreStab && v131[5].role == Role::Bass, "v1.3.1 lane lists get Hardcore Stabs between the kicks and the bass");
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

    std::printf ("%d checks, %s\n", checks, fails == 0 ? "ALL PASSED" : (std::to_string (fails) + " FAILED").c_str());
    return fails == 0 ? 0 : 1;
}
