// BbTest: drives the real plugin processor + editor without a DAW.
// Usage: HOME=<scratch> BbTest <outFolder> <full_track.wav> [8bar_clip.wav] [40bar_clip.wav]
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static int fails = 0, checks = 0;
static void check (bool ok, const juce::String& what)
{
    ++checks;
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    if (! ok) ++fails;
}

struct FakeHost : juce::AudioPlayHead
{
    double bpm = 160.0, ppq = 0.0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setIsPlaying (playing);
        p.setPpqPosition (ppq);
        return p;
    }
};

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static void waitAnalysis (BbProcessor& p)
{
    for (int i = 0; i < 4000 && (p.isAnalysing() || p.isLiveLearning()); ++i) pump (20);
    pump (150);
}

static void snapshot (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
}

static std::unique_ptr<juce::MidiFile> readMidi (const juce::File& f)
{
    auto mf = std::make_unique<juce::MidiFile>();
    juce::FileInputStream in (f);
    if (! in.openedOk() || ! mf->readFrom (in)) return nullptr;
    return mf;
}

static int countNoteOns (const juce::MidiMessageSequence& s, double* first = nullptr)
{
    int n = 0;
    double f = 1e18;
    for (int i = 0; i < s.getNumEvents(); ++i)
        if (s.getEventPointer (i)->message.isNoteOn()) { ++n; f = juce::jmin (f, s.getEventPointer (i)->message.getTimeStamp()); }
    if (first) *first = f;
    return n;
}

static float peak (const juce::AudioBuffer<float>& b)
{
    float pk = 0;
    for (int c = 0; c < b.getNumChannels(); ++c) pk = juce::jmax (pk, b.getMagnitude (c, 0, b.getNumSamples()));
    return pk;
}

static juce::StringArray trackNames (const juce::MidiFile& mf)
{
    juce::StringArray n;
    for (int t = 1; t < mf.getNumTracks(); ++t)
    {
        juce::String name;
        for (int i = 0; i < mf.getTrack (t)->getNumEvents(); ++i)
            if (mf.getTrack (t)->getEventPointer (i)->message.isTrackNameEvent() || mf.getTrack (t)->getEventPointer (i)->message.isTextMetaEvent())
            { name = mf.getTrack (t)->getEventPointer (i)->message.getTextFromTextMetaEvent(); break; }
        n.add (name);
    }
    return n;
}

static juce::String timelineString (const bb::Song& s)
{
    juce::String t;
    for (auto& b : s.boxes) t << bb::typeId (b.type) << ":" << (b.start + 1) << "-" << b.end() << " ";
    return t;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::cout << "usage: BbTest out track.wav [clip8.wav clip40.wav]" << std::endl; return 2; }
    const juce::File outDir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    outDir.createDirectory();
    const juce::File trackFile (argv[2]);
    const double sr = 48000.0;
    FakeHost host;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, 512);
    juce::File (juce::File::getSpecialLocation (juce::File::userMusicDirectory)).createDirectory();

    BbProcessor p;
    p.setPlayConfigDetails (2, 2, sr, 512);
    p.prepareToPlay (sr, 512);
    p.setPlayHead (&host);
    buf.clear();
    p.processBlock (buf, midi);

    std::cout << "Learn from a file" << std::endl;
    check (BbProcessor::version() == "1.11.2", "version " + BbProcessor::version());
    check (p.getHostBpm() == 160.0 && p.isBpmFromHost(), "tempo read from Ableton");
    juce::String err;
    check (p.learnFromFile (trackFile, err), "start learning " + trackFile.getFileName() + " " + err);
    waitAnalysis (p);
    const juce::String want = "introhalf:1-8 drop:9-15 smallmini:16-16 drop:17-23 smallmini:24-24 full:25-40 drop:41-47 smallmini:48-48 drop:49-55 smallmini:56-56 full:57-96 "
                              "drop:97-103 smallmini:104-104 drop:105-111 smallmini:112-112 drop:113-119 smallmini:120-120 drop:121-127 smallmini:128-128 drop:129-135 "
                              "smallmini:136-136 drop:137-143 outro:144-148 mixcheck:149-156 ";
    check (timelineString (p.song) == want, "timeline: " + timelineString (p.song));
    check (std::abs (p.song.bpm - 160.0) < 0.01 && p.song.mode == bb::Mode::File && p.hasTrackAudio(), "160 BPM, file mode, track audio kept for previews");
    check (p.selectedIndex() >= 0 && p.song.boxes[(size_t) p.selectedIndex()].type == bb::BoxType::Full, "first full breakdown selected");
    check (p.getStatus().contains ("160 BPM") && p.getStatus().contains ("148 bars"), "status: " + p.getStatus());

    std::cout << "MIDI files" << std::endl;
    {
        const int full = p.selectedIndex();
        const auto notes = p.boxNotes (full);
        int snare = 0;
        for (auto& n : notes) snare += n.lane == bb::BK_Snare;
        auto f = p.laneMidiForDrag (bb::BK_Snare);
        auto mf = readMidi (f);
        double firstSnare = 0;
        check (mf != nullptr && mf->getNumTracks() == 1 && countNoteOns (*mf->getTrack (0), &firstSnare) == snare && snare > 0,
               "breakdown snare lane: " + juce::String (snare) + " notes in " + f.getFileName());
        double firstGen = 1e9;
        for (auto& n : notes) if (n.lane == bb::BK_Snare) firstGen = juce::jmin (firstGen, n.beat);
        check (std::abs (firstSnare - firstGen * 960.0) < 2, "a breakdown clip covers just the breakdown (it fills the gap in the drop clips)");
        check (p.getStatus().contains ("at bar 25") && p.getStatus().contains ("your Snare track"), "tells you where: " + p.getStatus());
        auto fa = p.allLanesMidiForDrag();
        auto ma = readMidi (fa);
        const auto breakNames = ma ? trackNames (*ma) : juce::StringArray();
        int expected = 0;
        for (auto& l : p.song.dropLanes) expected += l.enabled;
        expected += 4;   // kick thin, riser, reverse crash, downlifter: breakdown-only sounds
        check (ma != nullptr && breakNames.size() == expected, "all lanes of this breakdown: " + juce::String (breakNames.size()) + " tracks (" + breakNames.joinIntoString (", ") + ")");
        // the breakdown's kick and snare are on the Kick and Snare tracks
        int kickNotes = 0, snareNotes = 0, genKick = 0;
        for (auto& n : notes) genKick += n.lane == bb::BK_Kick;
        for (int t = 1; ma && t < ma->getNumTracks(); ++t)
        {
            const auto nm = breakNames[t - 1];
            if (nm == "Kick Primary") kickNotes = countNoteOns (*ma->getTrack (t));
            if (nm == "Snare") snareNotes = countNoteOns (*ma->getTrack (t));
        }
        check (kickNotes == genKick && snareNotes == snare, "breakdown kick on the Kick Primary track (the next drop uses Primary), snare on the Snare track");
        check (breakNames.size() > 4 && breakNames[0] == "Kick Primary" && breakNames[1] == "Kick Secondary" && breakNames[2] == "Kick Third" && breakNames[3] == "Rolling Kicks" && breakNames[4] == "Kick Thin" && breakNames[5] == "Kick Top" && breakNames[6] == "Hardcore Stabs" && breakNames[7] == "Bass Full" && breakNames[8] == "Bass Wide" && breakNames[9] == "Bass Punchy",
               "kick tracks first: " + breakNames.joinIntoString (", ").substring (0, 70));
        {
            // switch the next drop to Rolling: the breakdown's kicks move to the Kick Third track
            int nextDrop = -1;
            for (int i = full + 1; i < (int) p.song.boxes.size() && nextDrop < 0; ++i) if (p.song.boxes[(size_t) i].type == bb::BoxType::Drop) nextDrop = i;
            p.song.boxes[(size_t) nextDrop].set ("kick", 2);
            p.songChanged();
            auto mr = readMidi (p.allLanesMidiForDrag());
            int third = 0, prim = 0;
            for (int t = 1; mr && t < mr->getNumTracks(); ++t)
            {
                if (breakNames[t - 1] == "Kick Third") third = countNoteOns (*mr->getTrack (t));
                if (breakNames[t - 1] == "Kick Primary") prim = countNoteOns (*mr->getTrack (t));
            }
            check (genKick == 0 || (third == genKick && prim == 0), "next drop on Rolling: breakdown kicks move to Kick Third (" + juce::String (third) + ")");
            p.song.boxes[(size_t) nextDrop].set ("kick", 0);
            p.songChanged();
        }
        // every track has content, so Live can't skip any: empty lanes get a silent controller message
        int emptyTracks = 0, keepAlive = 0, stray = 0;
        for (int t = 1; ma && t < ma->getNumTracks(); ++t)
        {
            const auto& seq = *ma->getTrack (t);
            if (countNoteOns (seq) > 0) continue;
            ++emptyTracks;
            for (int i = 0; i < seq.getNumEvents(); ++i)
            {
                const auto& m = seq.getEventPointer (i)->message;
                if (m.isController() && m.getControllerNumber() == 20 && m.getControllerValue() == 0 && m.getTimeStamp() == 0.0) ++keepAlive;
                else if (! m.isMetaEvent()) ++stray;
            }
        }
        check (emptyTracks > 0 && keepAlive == emptyTracks && stray == 0, "every empty lane has a silent keep-alive (" + juce::String (keepAlive) + " of " + juce::String (emptyTracks) + ")");
        p.keepAliveMode = 1;
        auto ft = p.allLanesMidiForDrag();
        auto mt = readMidi (ft);
        int tiny = 0, emptyNow = 0;
        for (int t = 1; mt && t < mt->getNumTracks(); ++t)
        {
            const auto& seq = *mt->getTrack (t);
            bool realNote = false, tinyNote = false;
            for (int i = 0; i < seq.getNumEvents(); ++i)
            {
                const auto& m = seq.getEventPointer (i)->message;
                if (! m.isNoteOn()) continue;
                if (m.getNoteNumber() == 0 && m.getVelocity() == 1) tinyNote = true; else realNote = true;
            }
            if (! realNote) { ++emptyNow; tiny += tinyNote; }
        }
        check (tiny == emptyNow && tiny == emptyTracks, "tiny-note option: one near-silent note on each empty lane (" + juce::String (tiny) + ")");
        p.keepAliveMode = 0;
        // a drop: whole-song clip, drops only
        const int drop = p.song.boxAtBar (100);
        p.selectedUid = p.song.boxes[(size_t) drop].uid;
        p.songChanged();
        int hatLane = -1;
        for (int i = 0; i < (int) p.song.dropLanes.size(); ++i) if (p.song.dropLanes[(size_t) i].role == bb::Role::ClosedHat) hatLane = i;
        int hats = 0;
        double firstHat = 1e9;
        for (auto& n : bb::wholeSongDrops (p.song, p.genOptions())) if (n.lane == hatLane) { ++hats; firstHat = juce::jmin (firstHat, n.beat); }
        auto fd = p.laneMidiForDrag (hatLane);
        auto md = readMidi (fd);
        double firstTick = 0;
        check (md != nullptr && countNoteOns (*md->getTrack (0), &firstTick) == hats && hats > 0, "whole-song closed hat: " + juce::String (hats) + " notes");
        check (std::abs (firstTick - (firstHat + p.midiLeadBeats (true)) * 960.0) < 2 && firstHat >= 8 * 4, "first hat lands in the first drop (bar " + juce::String (firstHat / 4 + 1, 2) + ")");
        bool inBreak = false;
        for (int i = 0; md && i < md->getTrack (0)->getNumEvents(); ++i)
        {
            const auto& m = md->getTrack (0)->getEventPointer (i)->message;
            if (! m.isNoteOn()) continue;
            const int bar = (int) (m.getTimeStamp() / 960.0 / 4.0);
            const int bi = p.song.boxAtBar (bar);
            if (bi >= 0 && bb::isBreak (p.song.boxes[(size_t) bi].type)) inBreak = true;
        }
        check (! inBreak, "no notes inside breakdowns in the whole-song clip");
        auto fs = p.allLanesMidiForDrag();
        auto ms = readMidi (fs);
        check (ms != nullptr && trackNames (*ms) == breakNames, "whole-song drops: the same " + juce::String (ms ? ms->getNumTracks() - 1 : 0) + " tracks in the same order as a breakdown");
        {
            // This section: just the selected drop box, as a clip covering only its bars
            const auto& db = p.song.boxes[(size_t) drop];
            p.dragMode = 1;
            int boxHats = 0;
            double firstBoxHat = 1e9;
            for (auto& n : bb::generateBox (p.song, drop, p.genOptions())) if (n.lane == hatLane) { ++boxHats; firstBoxHat = juce::jmin (firstBoxHat, n.beat); }
            auto fsec = readMidi (p.laneMidiForDrag (hatLane));
            double firstSec = 0;
            check (fsec != nullptr && countNoteOns (*fsec->getTrack (0), &firstSec) == boxHats && boxHats > 0 && boxHats < hats && std::abs (firstSec - firstBoxHat * 960.0) < 2,
                   "This section: the closed hat of just this drop (" + juce::String (boxHats) + " notes), from the box's first bar");
            check (p.getStatus().contains ("at bar " + juce::String (p.song.songStartBar + db.start)), "and says where: " + p.getStatus());
            // same notes as that part of the whole-song clip
            std::multiset<long> whole, sec;
            for (auto& n : bb::wholeSongDrops (p.song, p.genOptions()))
                if (n.lane == hatLane && n.beat >= db.start * 4.0 - 1e-6 && n.beat < (db.start + db.len) * 4.0 - 1e-6) whole.insert (std::lround ((n.beat - db.start * 4.0) * 960.0) * 1000 + n.vel);
            for (auto& n : bb::generateBox (p.song, drop, p.genOptions())) if (n.lane == hatLane) sec.insert (std::lround (n.beat * 960.0) * 1000 + n.vel);
            check (whole == sec, "a section clip has the same notes as that part of the whole-song clip");
            auto msec = readMidi (p.allLanesMidiForDrag());
            bool inside = true;
            for (int t = 1; msec && t < msec->getNumTracks(); ++t)
                for (int i = 0; i < msec->getTrack (t)->getNumEvents(); ++i)
                {
                    const auto& m = msec->getTrack (t)->getEventPointer (i)->message;
                    if (m.isNoteOn() && m.getTimeStamp() >= db.len * 4 * 960.0) inside = false;
                }
            check (msec != nullptr && trackNames (*msec) == breakNames && inside, "This section, all lanes: the same tracks in the same order, only this box's bars");
            // the mix check too
            p.selectedUid = p.song.boxes[(size_t) bb::mixCheckIndex (p.song)].uid;
            auto mmc = readMidi (p.allLanesMidiForDrag());
            check (mmc != nullptr && trackNames (*mmc) == breakNames && p.getStatus().contains ("at bar " + juce::String (p.song.songStartBar + 148)), "This section works on the mix check: " + p.getStatus());
            p.selectedUid = db.uid;
            p.dragMode = 0;
        }
        bool kickOnlyInMixCheck = true, kickFound = false, mixNotes = false;
        for (int t = 1; ms && t < ms->getNumTracks(); ++t)
        {
            bool isKick = false;
            for (int i = 0; i < ms->getTrack (t)->getNumEvents(); ++i)
                if (ms->getTrack (t)->getEventPointer (i)->message.isTextMetaEvent() && ms->getTrack (t)->getEventPointer (i)->message.getTextFromTextMetaEvent().startsWith ("Kick")) isKick = true;
            for (int i = 0; i < ms->getTrack (t)->getNumEvents(); ++i)
            {
                const auto& m = ms->getTrack (t)->getEventPointer (i)->message;
                if (! m.isNoteOn()) continue;
                const bool inMix = m.getTimeStamp() >= 148 * 4 * 960.0 - 1;
                mixNotes = mixNotes || inMix;
                if (isKick) { kickFound = true; kickOnlyInMixCheck = kickOnlyInMixCheck && inMix; }
            }
        }
        check (kickFound && ! kickOnlyInMixCheck, "learned track: the kick lanes now play through the drops (Kick Primary by default)");
        check (mixNotes, "the mix check (bars 149-156) is in the whole-song clips");
        auto fb = p.allBreaksMidiForDrag();
        auto mb = readMidi (fb);
        check (mb != nullptr && trackNames (*mb) == breakNames, "all breakdowns: the same tracks in the same order too");
        short tpq = mb ? mb->getTimeFormat() : 0;
        check (tpq == 960, "960 ticks per beat");
    }

    std::cout << "Preview" << std::endl;
    {
        const int full = p.song.boxAtBar (60);
        p.selectedUid = p.song.boxes[(size_t) full].uid;
        p.songChanged();
        p.setBoxPreview (true);
        float pk = 0;
        for (int k = 0; k < 200; ++k) { buf.clear(); p.processBlock (buf, midi); pk = juce::jmax (pk, peak (buf)); }
        check (pk > 0.02f && p.previewBeat() > 0, "preview plays the box (peak " + juce::String (pk, 3) + ", beat " + juce::String (p.previewBeat(), 2) + ")");
        // track under: solo a lane with no notes, so only your track plays
        p.setSoloKey (BbProcessor::laneKeyBreak (bb::BK_Down) + 0);
        p.setSoloKey (-1);
        p.setSoloKey (999999);
        p.setTrackUnder (true);
        pk = 0;
        for (int k = 0; k < 50; ++k) { buf.clear(); p.processBlock (buf, midi); pk = juce::jmax (pk, peak (buf)); }
        check (pk > 0.05f, "your track plays underneath (" + juce::String (pk, 3) + ")");
        p.setTrackUnder (false);
        p.setSoloKey (999999);
        p.setBoxPreview (false);
        for (int k = 0; k < 400; ++k) { buf.clear(); p.processBlock (buf, midi); }
        buf.clear();
        p.processBlock (buf, midi);
        check (peak (buf) < 1e-6f, "silent when stopped");
        // loop wraps
        const int sm = p.song.boxAtBar (15);
        p.selectedUid = p.song.boxes[(size_t) sm].uid;
        p.songChanged();
        p.setLooping (true);
        p.setBoxPreview (true);
        double maxBeat = 0;
        for (int k = 0; k < 300; ++k) { buf.clear(); p.processBlock (buf, midi); maxBeat = juce::jmax (maxBeat, p.previewBeat()); }
        check (p.isBoxPreviewing() && maxBeat <= 4.0 + 1e-6 && p.previewBeat() < 4.0, "loop wraps a 1-bar small mini");
        p.setBoxPreview (false);
        // play with Ableton: the drop at bar 10 plays
        p.setSync (true);
        host.playing = true;
        host.ppq = 9 * 4.0;
        pk = 0;
        for (int k = 0; k < 40; ++k) { buf.clear(); p.processBlock (buf, midi); pk = juce::jmax (pk, peak (buf)); host.ppq += 512.0 / (60.0 / 160.0 * sr); }
        check (pk > 0.02f && std::abs (p.hostSongBeat() - host.ppq + 512.0 / (60.0 / 160.0 * sr)) < 0.01, "in time with Ableton (peak " + juce::String (pk, 3) + ")");
        host.playing = false;
        p.setSync (false);
        for (int k = 0; k < 400; ++k) { buf.clear(); p.processBlock (buf, midi); }
    }

    std::cout << "Samples, shapes and dice" << std::endl;
    {
        // a short sample for the snare lane
        auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bb_snare.wav");
        {
            juce::AudioBuffer<float> s (1, 9600);
            for (int i = 0; i < 9600; ++i) s.setSample (0, i, (float) std::sin (i * 0.05) * (float) std::exp (-i / 2000.0));
            wav.deleteFile();
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (wav.createOutputStream().release(), 44100.0, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (s, 0, 9600);
        }
        check (p.loadLaneSample (BbProcessor::breakKey (bb::BK_Snare), wav, err) && p.laneSampleName (BbProcessor::breakKey (bb::BK_Snare)) == "bb_snare", "load a sample onto the snare lane");
        if (argc > 4)
        {
            const int full = p.song.boxAtBar (30);
            p.selectedUid = p.song.boxes[(size_t) full].uid;
            check (p.learnShapeFromFile (juce::File (argv[4]), err) && p.song.shapes.size() == 1 && bb::fullMode (p.song, full) == "shape", "learn a shape from the 40-bar clip: " + p.getStatus());
        }
        const int full = p.selectedIndex();
        auto& b = p.song.boxes[(size_t) full];
        const auto before = p.boxNotes (full).size();
        bb::diceNew (b);
        bb::diceNew (b);
        bb::lockLane (p.song, full, bb::BK_Clap, p.genOptions());
        bb::setLaneMuted (p.song, full, bb::BK_Crash, true);
        b.set ("extreme", 87);
        p.song.dropLanes[2].name = "Open Hat Renamed";
        const int mainDrop = p.song.boxAtBar (100);
        bb::setLaneStandard (p.song, mainDrop, 4, true);
        bb::setLaneStandardEverywhere (p.song, 1, true);
        p.song.boxes[(size_t) mainDrop].set ("hatStd", 1);
        std::swap (p.song.dropLanes[3], p.song.dropLanes[4]);
        bb::setLaneIncluded (p.song, mainDrop, 12, true);
        p.song.boxes[(size_t) mainDrop].set ("diceLanes", 1);
        {
            auto& lset = bb::editLaneSet (p.song, mainDrop, 8);
            lset.level = 77; lset.pitch = -2; lset.density = 120; lset.entry = 2; lset.variation = 30;
            bb::laneDiceNew (lset, 11);
            bb::laneDiceNew (lset, 11);
            bb::laneDiceBack (lset);
            bb::editLaneSet (p.song, full, bb::BK_Snare).level = 64;
            bb::editLaneSet (p.song, mainDrop, 9).rate = 4;
            p.song.key = 7; p.song.scale = 2;
            bb::applyKey (p.song);
        }
        p.dragMode = 1;
        p.songChanged();
        check (p.boxNotes (full).size() > 0 && b.hist.size() == 3, "dice history " + juce::String ((int) b.hist.size()) + " (was " + juce::String ((int) before) + " notes)");
    }

    std::cout << "Your own patterns (MIDI file)" << std::endl;
    int patDrops = 0, ohLane = -1, repBox = -1;
    {
        // a 1-bar open hat clip the way Ableton writes it: one track, the clip's end as the end of the track
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (96);
        juce::MidiMessageSequence seq;
        for (int i = 0; i < 4; ++i)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, 46, (juce::uint8) 100), 48 + i * 96);
            seq.addEvent (juce::MidiMessage::noteOff (1, 46), 48 + i * 96 + 24);
        }
        seq.addEvent (juce::MidiMessage::endOfTrack(), 384);
        mf.addTrack (seq);
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bb_pat_test");
        dir.createDirectory();
        auto f = dir.getChildFile ("My Open Hat.mid");
        { f.deleteFile(); juce::FileOutputStream os (f); mf.writeTo (os); }
        auto lib = BbProcessor::patternFolder().getChildFile ("My Open Hat.mid");
        const bool hadLib = lib.existsAsFile();
        juce::String err;
        const int pi = p.loadPattern (f, err);
        check (pi >= 0 && p.song.patterns[(size_t) pi].bars == 1 && p.song.patterns[(size_t) pi].notes.size() == 4 && p.song.patterns[(size_t) pi].humanise == 1
               && p.song.patterns[(size_t) pi].name == "My Open Hat", "MIDI pattern read: 1 bar, 4 hits, humanise Velocity " + err);
        check (lib.existsAsFile(), "a copy went into Music/WOLLER/Breakdown Builder/Patterns");
        if (! hadLib) lib.deleteFile();
        juce::String err2;
        auto bad = dir.getChildFile ("empty.mid");
        { bad.deleteFile(); juce::MidiFile e; e.setTicksPerQuarterNote (96); juce::MidiMessageSequence q; q.addEvent (juce::MidiMessage::endOfTrack(), 384); e.addTrack (q); juce::FileOutputStream os (bad); e.writeTo (os); }
        check (p.loadPattern (bad, err2) < 0 && err2.contains ("no notes"), "a MIDI file with no notes is refused: " + err2);
        int di = -1;
        for (size_t i = 0; i < p.song.boxes.size(); ++i) if (p.song.boxes[i].type == bb::BoxType::Drop) { di = (int) i; break; }
        for (size_t i = 0; i < p.song.dropLanes.size(); ++i) if (p.song.dropLanes[i].role == bb::Role::OpenHat) ohLane = (int) i;
        patDrops = bb::setUserPattern (p.song, di, ohLane, pi, 1);
        // a breakdown repaired, to come back with the set
        for (size_t i = 0; i < p.song.boxes.size(); ++i) if (bb::isBreak (p.song.boxes[i].type) && p.song.boxes[i].len >= 8) { repBox = (int) i; break; }
        if (repBox >= 0) { bb::repairBox (p.song, repBox); bb::grooveLockBox (p.song, repBox); }
        {
            // a velocity shape on the open hat in the first drop
            auto& vl = bb::editLaneSet (p.song, di, ohLane);
            vl.velShape = 5; vl.accent = { 100, 40, 80, 40, 100, 40, 80, 40, 100, 40, 80, 40, 100, 40, 80, 40 }; vl.velHum = 3;
            p.song.alignToFile = true;
        }
        p.songChanged();
        check (patDrops > 0 && bb::userPatternFor (p.song, di, ohLane) == pi, "pattern on the open hat in every drop (" + juce::String (patDrops) + " boxes)");
        dir.deleteRecursively();
    }

    std::cout << "Ableton set save / reopen" << std::endl;
    {
        juce::MemoryBlock st;
        p.getStateInformation (st);
        std::cout << "  state size " << st.getSize() / 1024 << " KB" << std::endl;
        BbProcessor p2;
        p2.setPlayConfigDetails (2, 2, sr, 512);
        p2.prepareToPlay (sr, 512);
        p2.setStateInformation (st.getData(), (int) st.getSize());
        waitAnalysis (p2);
        check (timelineString (p2.song) == timelineString (p.song) && p2.selectedUid == p.selectedUid, "timeline and selection restored");
        {
            int n = 0;
            for (size_t i = 0; i < p2.song.boxes.size(); ++i) n += bb::userPatternFor (p2.song, (int) i, ohLane) >= 0 && bb::isDropType (p2.song.boxes[i].type);
            check (p2.song.patterns.size() == p.song.patterns.size() && ! p2.song.patterns.empty() && p2.song.patterns[0].notes.size() == p.song.patterns[0].notes.size()
                   && p2.song.patterns[0].humanise == p.song.patterns[0].humanise && n == patDrops, "your patterns and where they play are saved with the set");
        }
        {
            int di2 = -1;
            for (size_t i = 0; i < p2.song.boxes.size(); ++i) if (p2.song.boxes[i].type == bb::BoxType::Drop) { di2 = (int) i; break; }
            const auto& a = bb::editLaneSet (p.song, di2, ohLane);
            const auto& b = bb::editLaneSet (p2.song, di2, ohLane);
            check (b.velShape == 5 && b.accent == a.accent && b.velHum == 3, "the velocity shape (Accent Pattern) is saved with the set");
            check (repBox < 0 || (p2.song.boxes[(size_t) repBox].lockOn && p2.song.boxes[(size_t) repBox].lockAdd.size() == p.song.boxes[(size_t) repBox].lockAdd.size()
                                  && p2.song.boxes[(size_t) repBox].lockDel.size() == p.song.boxes[(size_t) repBox].lockDel.size() && p2.song.boxes[(size_t) repBox].repMode == 1),
                   "REPAIR and GROOVE LOCK are saved with the set");
            check (p2.song.alignToFile && std::abs (p2.song.fileLeadSec - p.song.fileLeadSec) < 1e-6 && std::abs (p2.song.firstKickSec - p.song.firstKickSec) < 1e-6
                   && std::abs (p2.song.leadInBeats - p.song.leadInBeats) < 1e-6, "where bar 1 sits in the file and the lining-up choice are saved with the set");
        }
        {
            bool same = p2.song.learned.size() == p.song.learned.size();
            for (size_t i = 0; same && i < p.song.learned.size(); ++i)
                same = p2.song.learned[i].stacked == p.song.learned[i].stacked && p2.song.learned[i].openStep == p.song.learned[i].openStep && p2.song.learned[i].open == p.song.learned[i].open;
            check (same, "the open hat's step and stacked open hats are saved with the set");
        }
        check (p2.song.learnedHits.size() == p.song.learnedHits.size() && ! p.song.learnedHits.empty(), "the transcribed hits are saved with the set (" + juce::String ((int) p.song.learnedHits.size()) + ")");
        {
            // a set from before v1.10: lanes named Bass and Mid Bass come back as Bass Full and Bass Wide
            juce::MemoryBlock mb;
            p.getStateInformation (mb);
            auto st = juce::ValueTree::readFromData (mb.getData(), mb.getSize());
            int renamed = 0;
            auto lanes = st.getChildWithName ("Lanes");
            for (auto e : lanes)
            {
                if (e.getProperty ("name").toString() == "Bass Full") { e.setProperty ("name", "Bass", nullptr); ++renamed; }
                if (e.getProperty ("name").toString() == "Bass Wide") { e.setProperty ("name", "Mid Bass", nullptr); ++renamed; }
            }
            juce::MemoryOutputStream mos;
            st.writeToStream (mos);
            const juce::MemoryBlock old = mos.getMemoryBlock();
            BbProcessor p3;
            p3.setStateInformation (old.getData(), (int) old.getSize());
            int full = 0, wide = 0;
            for (auto& l : p3.song.dropLanes) { full += l.name == "Bass Full"; wide += l.name == "Bass Wide"; }
            check (renamed == 2 && full == 1 && wide == 1, "a set from before v1.10: Bass and Mid Bass are renamed Bass Full and Bass Wide");
        }
        check (p2.song.bassBars == p.song.bassBars && ! p.song.bassBars.empty(), "the learned bass rhythm is saved with the set");
        check (p2.song.topBeats == p.song.topBeats && ! p.song.topBeats.empty() && p2.song.kickTopLayer == p.song.kickTopLayer && p2.song.filterOpens == p.song.filterOpens,
               "top kicks, the layered kick and filter openings are saved with the set");
        if (repBox >= 0)
            check (p2.song.boxes[(size_t) repBox].repMode == p.song.boxes[(size_t) repBox].repMode && p2.song.boxes[(size_t) repBox].repAdd.size() == p.song.boxes[(size_t) repBox].repAdd.size()
                   && p2.song.boxes[(size_t) repBox].repDel.size() == p.song.boxes[(size_t) repBox].repDel.size() && p2.boxNotes (repBox).size() == p.boxNotes (repBox).size(),
                   "a REPAIR is saved with the set (" + juce::String ((int) p.song.boxes[(size_t) repBox].repAdd.size()) + " added, " + juce::String ((int) p.song.boxes[(size_t) repBox].repDel.size()) + " taken out)");
        bool same = true;
        for (int i = 0; i < (int) p.song.boxes.size(); ++i)
        {
            const auto a = p.boxNotes (i), c = p2.boxNotes (i);
            if (a.size() != c.size()) { same = false; break; }
            for (size_t k = 0; k < a.size(); ++k)
                if (std::abs (a[k].beat - c[k].beat) > 1e-3 || a[k].lane != c[k].lane || a[k].vel != c[k].vel) { same = false; break; }
        }
        check (same, "every box gives the same notes after reopening (dice, locks, mutes, settings, lanes, shapes)");
        check (p2.laneSampleName (BbProcessor::breakKey (bb::BK_Snare)) == "bb_snare" && p2.song.dropLanes[2].name == "Open Hat Renamed", "samples and lane names restored");
        check (p2.song.boxes[(size_t) p2.song.boxAtBar (100)].standard == p.song.boxes[(size_t) p.song.boxAtBar (100)].standard
               && ! p2.song.boxes[(size_t) p2.song.boxAtBar (100)].standard.empty(), "STD lanes restored");
        check (p2.hasTrackAudio(), "track audio reloaded from its file for previews");
        check (p2.keepAliveMode == p.keepAliveMode, "empty-lane setting restored");
        check (p2.song.boxes[(size_t) p2.song.boxAtBar (100)].include == p.song.boxes[(size_t) p.song.boxAtBar (100)].include
               && ! p2.song.boxes[(size_t) p2.song.boxAtBar (100)].include.empty() && p2.song.boxes[(size_t) p2.song.boxAtBar (100)].geti ("diceLanes") == 1
               && p2.dragMode == 1, "IN lanes, Dice lanes and the drag switch restored");
        {
            const auto* a = bb::laneSetFor (p.song, p.song.boxAtBar (100), 8);
            const auto* c = bb::laneSetFor (p2.song, p2.song.boxAtBar (100), 8);
            const auto* bs = bb::laneSetFor (p2.song, p2.song.boxAtBar (30), bb::BK_Snare);
            check (a && c && c->level == 77 && c->pitch == -2 && c->density == 120 && c->entry == 2 && c->variation == 30 && c->seed == a->seed && c->hist == a->hist && c->histPos == 1
                   && bs && bs->level == 64, "lane panel settings and lane dice history restored (drop and breakdown)");
            const auto* rt = bb::laneSetFor (p2.song, p2.song.boxAtBar (100), 9);
            int bassNote = -1;
            for (auto& l : p2.song.dropLanes) if (l.role == bb::Role::Bass) bassNote = l.note;
            check (rt && rt->rate == 4 && p2.song.key == 7 && p2.song.scale == 2 && bassNote == 43, "key (G phrygian, Bass on G1) and lane Rate restored");
            bool lbSame = p2.song.learned.size() == p.song.learned.size() && ! p.song.learned.empty();
            for (size_t i = 0; lbSame && i < p.song.learned.size(); ++i)
            {
                const auto& x = p.song.learned[i]; const auto& y = p2.song.learned[i];
                lbSame = x.snare == y.snare && x.hat == y.hat && x.open == y.open && x.gap == y.gap && x.vocal == y.vocal;
            }
            check (lbSame && p2.song.kickBeats == p.song.kickBeats, "the learned transcription (kicks per beat, bars) is saved with the set");
        }
    }

    std::cout << "Learn live while Ableton plays" << std::endl;
    {
        BbProcessor pl;
        const double lsr = 44100.0;
        pl.setPlayConfigDetails (2, 2, lsr, 512);
        pl.prepareToPlay (lsr, 512);
        FakeHost h2;
        h2.bpm = 160.0;
        h2.ppq = -2.0;   // Ableton starts half a bar early: learning waits for the next bar line
        h2.playing = true;
        pl.setPlayHead (&h2);
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (trackFile));
        juce::AudioBuffer<float> all ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&all, 0, (int) rd->lengthInSamples, 0, true, true);
        pl.startLiveLearn();
        const double ppqPerSample = 160.0 / 60.0 / lsr;
        const int pre = (int) (2.0 / ppqPerSample);
        juce::AudioBuffer<float> blk (2, 512);
        for (int pos = -pre; pos < all.getNumSamples(); pos += 512)
        {
            blk.clear();
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                {
                    const int k = pos + i;
                    if (k >= 0 && k < all.getNumSamples()) blk.setSample (c, i, all.getSample (juce::jmin (c, all.getNumChannels() - 1), k));
                }
            h2.ppq = pos * ppqPerSample;
            pl.processBlock (blk, midi);
        }
        h2.playing = false;
        blk.clear();
        pl.processBlock (blk, midi);
        pump (300);
        waitAnalysis (pl);
        check (pl.song.mode == bb::Mode::Learn && timelineString (pl.song).startsWith ("introhalf:1-8 drop:9-15 smallmini:16-16 drop:17-23 smallmini:24-24 full:25-40")
               && timelineString (pl.song).contains ("full:57-96 drop:97-103"), "live learning gives the same timeline: " + timelineString (pl.song));
        check (pl.song.songStartBar == 1, "song bar 1 = Ableton bar " + juce::String (pl.song.songStartBar));
    }

    std::cout << "Start from scratch" << std::endl;
    {
        host.bpm = 150.0;
        buf.clear();
        p.processBlock (buf, midi);
        p.startScratch ("Hard techno track");
        check (p.song.scratch() && p.song.boxes.size() == 12 && std::abs (p.song.bpm - 150.0) < 1e-6 && ! p.hasTrackAudio(), "scratch template, tempo from Ableton");
        const int n0 = (int) p.song.boxes.size();
        bb::addBox (p.song, bb::BoxType::Filler, 8, 3);
        bb::resizeBox (p.song, 3, p.song.boxes[3].start, p.song.boxes[3].start + 14);
        p.songChanged();
        check ((int) p.song.boxes.size() == n0 + 1 && p.song.boxes[3].type == bb::BoxType::Full, "added a filler and stretched it into a full breakdown");
        const int drop = p.song.boxAtBar (p.song.boxes[4].start + 2);
        p.selectedUid = p.song.boxes[(size_t) drop].uid;
        p.dragMode = 0;
        p.songChanged();
        auto f = p.laneMidiForDrag (0);
        auto mf = readMidi (f);
        int kicks = 0;
        for (auto& n : bb::wholeSongDrops (p.song)) kicks += n.lane == 0;
        check (mf != nullptr && countNoteOns (*mf->getTrack (0)) == kicks && kicks > 100, "scratch: whole-song kick lane " + juce::String (kicks) + " notes");
        {
            // from scratch: a 1/2-bar lead-in (the Noise lane swells into bar 1) and a 1/2-bar tail
            double firstKick = 1e9;
            for (int i = 0; mf && i < mf->getTrack (0)->getNumEvents(); ++i) { const auto& m = mf->getTrack (0)->getEventPointer (i)->message; if (m.isNoteOn()) firstKick = juce::jmin (firstKick, m.getTimeStamp()); }
            auto fsm = readMidi (p.fullSongMidiForDrag());
            double nzFrom = 1e9, nzTo = -1, lastOther = 0;
            juce::String lastName;
            for (int t = 1; fsm && t < fsm->getNumTracks(); ++t)
            {
                juce::String nm;
                for (int i = 0; i < fsm->getTrack (t)->getNumEvents(); ++i) { const auto& m = fsm->getTrack (t)->getEventPointer (i)->message; if (m.isTrackNameEvent()) nm = m.getTextFromTextMetaEvent(); }
                lastName = nm;
                for (int i = 0; i < fsm->getTrack (t)->getNumEvents(); ++i)
                {
                    const auto& m = fsm->getTrack (t)->getEventPointer (i)->message;
                    if (nm == "Noise" && m.isNoteOn()) nzFrom = juce::jmin (nzFrom, m.getTimeStamp());
                    if (nm == "Noise" && m.isNoteOff()) nzTo = juce::jmax (nzTo, m.getTimeStamp());
                    if (nm != "Noise" && m.isNoteOn()) lastOther = juce::jmax (lastOther, m.getTimeStamp());
                }
            }
            check (std::abs (firstKick - 2 * 960.0) < 1 && lastName == "Noise" && nzFrom < 1 && nzTo > lastOther,
                   "scratch whole-song MIDI: the Noise swell from beat 0, bar 1's kick at beat 2, a tail after the last hit, Noise the bottom track (kick at " + juce::String (firstKick / 960.0) + ", noise " + juce::String (nzFrom / 960.0) + "-" + juce::String (nzTo / 960.0) + ", last hit " + juce::String (lastOther / 960.0) + ", bottom " + lastName + ")");
        }
        host.bpm = 140.0;
        buf.clear();
        p.processBlock (buf, midi);
        pump (200);
        check (std::abs (p.song.bpm - 140.0) < 1e-6, "scratch follows Ableton's tempo");
        check (p.song.boxes.back().type == bb::BoxType::MixCheck, "scratch template ends with the mix check");
    }

    std::cout << "Editor" << std::endl;
    {
        BbProcessor pv;
        pv.setPlayConfigDetails (2, 2, sr, 512);
        pv.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> e0 (pv.createEditor());
        e0->setVisible (true);
        pump (100);
        snapshot (*e0, outDir.getChildFile ("screenshot_start.png"));
        check (e0->getWidth() == 1220 && e0->getHeight() == 860, "editor size");
        e0.reset();

        pv.learnFromFile (trackFile, err);
        waitAnalysis (pv);
        if (argc > 4) { const int f2 = pv.song.boxAtBar (60); pv.selectedUid = pv.song.boxes[(size_t) f2].uid; }
        std::unique_ptr<juce::AudioProcessorEditor> ed (pv.createEditor());
        ed->setVisible (true);
        pump (200);
        auto* be = dynamic_cast<BbEditor*> (ed.get());
        const int full = pv.song.boxAtBar (60);
        be->select (pv.song.boxes[(size_t) full].uid);
        pv.setBoxPreview (true);
        for (int k = 0; k < 600; ++k) { buf.clear(); pv.processBlock (buf, midi); }
        pump (150);
        snapshot (*ed, outDir.getChildFile ("screenshot.png"));
        pv.setBoxPreview (false);
        be->select (pv.song.boxes[(size_t) pv.song.boxAtBar (100)].uid);
        pump (150);
        snapshot (*ed, outDir.getChildFile ("screenshot_drop.png"));
        {
            // your own open hat pattern in this drop: the USR marker on the lane
            bb::Song::UserPattern up;
            up.name = "My Open Hat"; up.bars = 1; up.humanise = 1;
            for (int i = 0; i < 4; ++i) { bb::Note n; n.beat = i + 0.5; n.note = 46; n.vel = 100; n.len = 0.25; up.notes.push_back (n); }
            int oh = -1;
            for (size_t i = 0; i < pv.song.dropLanes.size(); ++i) if (pv.song.dropLanes[i].role == bb::Role::OpenHat) oh = (int) i;
            const int md = pv.song.boxAtBar (100);
            bb::setUserPattern (pv.song, md, oh, bb::addUserPattern (pv.song, up), 0);
            be->edited();
            pump (150);
            snapshot (*ed, outDir.getChildFile ("screenshot_pattern.png"));
            bb::setUserPattern (pv.song, md, oh, -1, 0);
            be->edited();
        }
        {
            // REPAIR on the 40-bar breakdown: outlined = filled in, faint = taken out
            const int fb = pv.song.boxAtBar (60);
            be->select (pv.song.boxes[(size_t) fb].uid);
            bb::repairBox (pv.song, fb);
            be->edited();
            pump (150);
            snapshot (*ed, outDir.getChildFile ("screenshot_repair.png"));
            check (pv.song.boxes[(size_t) fb].repMode == 1, "REPAIR on the breakdown shown in the editor");
            bb::undoRepair (pv.song, fb);
            be->edited();
            // GROOVE LOCK on the same breakdown
            bb::grooveLockBox (pv.song, fb);
            be->edited();
            pump (150);
            snapshot (*ed, outDir.getChildFile ("screenshot_groovelock.png"));
            check (pv.song.boxes[(size_t) fb].lockOn, "GROOVE LOCK on the breakdown shown in the editor");
            bb::undoGrooveLock (pv.song, fb);
            be->edited();
        }
        be->select (pv.song.boxes[(size_t) pv.song.boxAtBar (15)].uid);
        pump (150);
        snapshot (*ed, outDir.getChildFile ("screenshot_smallmini.png"));
        {
            // the 16-bar breakdown with the Screech Riser ticked: its settings show, the fake drop lands on its tracks
            int fb = pv.song.boxAtBar (30);
            int srD = -1;
            for (int i = 0; i < (int) pv.song.dropLanes.size(); ++i) if (pv.song.dropLanes[(size_t) i].role == bb::Role::ScreechRiser) srD = i;
            bb::setLaneIncluded (pv.song, fb, bb::kNumBreakLanes + srD, true);
            be->select (pv.song.boxes[(size_t) fb].uid);
            be->selectLane (-1, false);
            pump (200);
            snapshot (*ed, outDir.getChildFile ("screenshot_screech_riser.png"));
            auto mm = readMidi (pv.allLanesMidiForDrag());
            int srNotes = 0, rmNotes = 0, tracks = mm ? mm->getNumTracks() - 1 : 0;
            juce::StringArray nms;
            for (int t = 1; mm && t < mm->getNumTracks(); ++t)
            {
                juce::String nm;
                for (int i = 0; i < mm->getTrack (t)->getNumEvents(); ++i)
                {
                    const auto& m = mm->getTrack (t)->getEventPointer (i)->message;
                    if (m.isTrackNameEvent()) nm = m.getTextFromTextMetaEvent();
                }
                nms.add (nm);
                if (nm == "Screech Riser") srNotes = countNoteOns (*mm->getTrack (t));
                if (nm == "Rumble") rmNotes = countNoteOns (*mm->getTrack (t));
            }
            std::cout << "  tracks: " << tracks << " " << nms.joinIntoString (", ") << std::endl;
            check (tracks == 35 && nms[tracks - 1] == "Noise" && nms.indexOf ("Bass Punchy") == nms.indexOf ("Bass Wide") + 1 && nms.indexOf ("Bass Wide") == nms.indexOf ("Bass Full") + 1 && nms.indexOf ("Kick Top") == nms.indexOf ("Kick Thin") + 1 && nms.indexOf ("Vocal Chop") == nms.indexOf ("Acid") + 1 && nms.indexOf ("Vocal") == nms.indexOf ("Vocal Chop") + 1 && nms.indexOf ("Screech Riser") == nms.indexOf ("Screech Stab") + 1 && nms.indexOf ("Rumble") == nms.indexOf ("Bass Punchy") + 1 && nms.indexOf ("Acid") == nms.indexOf ("Screech Riser") + 1,
                   "35 tracks, Noise at the bottom: Kick Top after Kick Thin, Bass Full / Wide / Punchy, Rumble after them, Screech Riser, Acid, Vocal Chop and Vocal after Screech Stab");
            // the full song in one file: every box, the same 30 tracks, as long as the song
            auto fs = readMidi (pv.fullSongMidiForDrag());
            double lastOn = 0;
            int fsNotes = 0;
            for (int t = 1; fs && t < fs->getNumTracks(); ++t)
                for (int i = 0; i < fs->getTrack (t)->getNumEvents(); ++i)
                {
                    const auto& m = fs->getTrack (t)->getEventPointer (i)->message;
                    if (m.isNoteOn()) { ++fsNotes; lastOn = juce::jmax (lastOn, m.getTimeStamp()); }
                }
            check (fs != nullptr && fs->getNumTracks() - 1 == 35 && lastOn > (pv.song.bars - 8) * 4 * 960.0 && fsNotes > 3000,
                   "DRAG FULL SONG: 35 tracks, " + juce::String (fsNotes) + " notes, up to the mix check");
            pv.dragMode = 2;
            int hatD = -1;
            for (int i = 0; i < (int) pv.song.dropLanes.size(); ++i) if (pv.song.dropLanes[(size_t) i].role == bb::Role::ClosedHat) hatD = i;
            be->select (pv.song.boxes[(size_t) pv.song.boxAtBar (10)].uid);
            pump (100);
            auto one = readMidi (pv.laneMidiForDrag (hatD));
            int hatNotes = 0;
            for (int t = 1; fs && t < fs->getNumTracks(); ++t)
            {
                juce::String nm;
                for (int i = 0; i < fs->getTrack (t)->getNumEvents(); ++i) if (fs->getTrack (t)->getEventPointer (i)->message.isTrackNameEvent()) nm = fs->getTrack (t)->getEventPointer (i)->message.getTextFromTextMetaEvent();
                if (nm == "Closed Hat") hatNotes = countNoteOns (*fs->getTrack (t));
            }
            check (one != nullptr && countNoteOns (*one->getTrack (0)) == hatNotes && hatNotes > 0, "Full song lane drag: the closed hat across everything (" + juce::String (hatNotes) + ")");
            pv.dragMode = 0;
            check (srNotes > 40 && rmNotes == 20, "breakdown drag: the fake drop on Screech Riser (" + juce::String (srNotes) + ") and Rumble (" + juce::String (rmNotes) + ")");
        }
        {
            // a mini breakdown with every lane listed and Hardcore Stabs IN by default
            int mini = -1;
            for (int i = 0; i < (int) pv.song.boxes.size(); ++i) if (pv.song.boxes[(size_t) i].type == bb::BoxType::SmallMini && pv.song.boxes[(size_t) i].start > 100) { mini = i; break; }
            int hc = -1;
            for (int i = 0; i < (int) pv.song.dropLanes.size(); ++i) if (pv.song.dropLanes[(size_t) i].role == bb::Role::HardcoreStab) hc = i;
            int sc = -1;
            for (int i = 0; i < (int) pv.song.dropLanes.size(); ++i) if (pv.song.dropLanes[(size_t) i].role == bb::Role::Stab) sc = i;
            bb::setLaneIncluded (pv.song, mini, bb::kNumBreakLanes + sc, true);
            be->select (pv.song.boxes[(size_t) mini].uid);
            be->selectLane (bb::kNumBreakLanes + sc, false);
            pump (150);
            snapshot (*ed, outDir.getChildFile ("screenshot_mini_lanes.png"));
            // dragging all lanes of the mini: the stabs land on the Hardcore Stabs and Screech Stab tracks
            auto mm = readMidi (pv.allLanesMidiForDrag());
            int hcNotes = 0, scNotes = 0;
            for (int t = 1; mm && t < mm->getNumTracks(); ++t)
            {
                juce::String nm;
                for (int i = 0; i < mm->getTrack (t)->getNumEvents(); ++i)
                {
                    const auto& m = mm->getTrack (t)->getEventPointer (i)->message;
                    if (m.isTrackNameEvent()) nm = m.getTextFromTextMetaEvent();
                }
                if (nm == "Hardcore Stabs") hcNotes = countNoteOns (*mm->getTrack (t));
                if (nm == "Screech Stab") scNotes = countNoteOns (*mm->getTrack (t));
            }
            check (hcNotes > 0 && scNotes > 0, "mini breakdown drag: Hardcore Stabs (" + juce::String (hcNotes) + ") and Screech Stab (" + juce::String (scNotes) + ") on their own tracks");
            auto ms = readMidi (pv.laneMidiForDrag (bb::kNumBreakLanes + hc));
            check (ms != nullptr && countNoteOns (*ms->getTrack (0)) == hcNotes, "single-lane drag of Hardcore Stabs from the mini");
            be->selectLane (-1, false);
        }
        be->showLaneManager (true);
        be->select (pv.song.boxes[(size_t) pv.song.boxAtBar (100)].uid);
        pump (150);
        snapshot (*ed, outDir.getChildFile ("screenshot_lanes.png"));
        be->showLaneManager (false);
        // the mix check, then a drop with STD lanes
        be->select (pv.song.boxes.back().uid);
        pump (150);
        snapshot (*ed, outDir.getChildFile ("screenshot_mixcheck.png"));
        const int md = pv.song.boxAtBar (100);
        for (int lane : { 1, 4, 5 }) bb::setLaneStandard (pv.song, md, lane, true);
        be->select (pv.song.boxes[(size_t) md].uid);
        pump (150);
        snapshot (*ed, outDir.getChildFile ("screenshot_std.png"));
        {
            // the lane panel: pick Screech Stab in the main drop, change it, screenshot
            int stab = -1;
            for (int i = 0; i < (int) pv.song.dropLanes.size(); ++i) if (pv.song.dropLanes[(size_t) i].role == bb::Role::Stab) stab = i;
            be->selectLane (stab, true);
            auto& ls = bb::editLaneSet (pv.song, md, stab);
            ls.energy = 90; ls.level = 80; ls.pitch = 3; ls.density = 130; ls.entry = 2;
            bb::laneDiceNew (ls, 5);
            be->edited();
            pump (150);
            snapshot (*ed, outDir.getChildFile ("screenshot_lane.png"));
            check (be->selLane == stab, "clicking a lane picks it for the lane panel");
            be->select (pv.song.boxes[(size_t) pv.song.boxAtBar (103)].uid);   // a small mini: a breakdown, so the drop lane lets go
            pump (100);
            check (be->selLane < 0, "switching to a breakdown lets go of a drop lane");
            be->select (pv.song.boxes[(size_t) full].uid);
            be->selectLane (bb::BK_Snare, false);
            pump (150);
            snapshot (*ed, outDir.getChildFile ("screenshot_lane_break.png"));
            be->selectLane (-1, false);
        }
        // delete key: removing the mix check shortens the song by 8 bars
        const int barsBefore = pv.song.bars;
        be->select (pv.song.boxes.back().uid);
        be->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        check (bb::mixCheckIndex (pv.song) < 0 && pv.song.bars == barsBefore - 8, "Delete key removes the selected box");
        be->select (pv.song.boxes[(size_t) md].uid);
        be->keyPressed (juce::KeyPress (juce::KeyPress::backspaceKey));
        check (pv.song.boxes[(size_t) md].type == bb::BoxType::Empty && pv.song.bars == barsBefore - 8, "on a learned track a deleted drop leaves an empty space");
        // scratch, with an extreme full breakdown
        pv.startScratch ("Hard techno track");
        int fi = -1;
        for (size_t i = 0; i < pv.song.boxes.size(); ++i) if (pv.song.boxes[i].type == bb::BoxType::Full) fi = (int) i;
        pv.song.boxes[(size_t) fi].set ("extreme", 100);
        be->select (pv.song.boxes[(size_t) fi].uid);
        pump (150);
        snapshot (*ed, outDir.getChildFile ("screenshot_scratch.png"));
        check (outDir.getChildFile ("screenshot.png").getSize() > 20000, "screenshots written");
    }

    std::cout << checks << " checks, " << (fails == 0 ? juce::String ("ALL PASSED") : juce::String (fails) + " FAILED") << std::endl;
    return fails == 0 ? 0 : 1;
}
